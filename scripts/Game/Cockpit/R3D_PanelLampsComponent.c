//! One group of an aircraft's panel lamps: a slot holding a lamp model whose emissive is switched
[BaseContainerProps()]
class R3D_PanelLampGroup
{
	[Attribute("", UIWidgets.EditBox, "SlotManagerComponent slot holding the lamp model")]
	string m_sSlot;

	[Attribute("0", UIWidgets.ComboBox, "When the lamps are lit", enums: ParamEnumArray.FromEnum(R3D_ELampRule))]
	R3D_ELampRule m_eRule;

	[Attribute("1 1 1 1", UIWidgets.ColorPicker, "Emissive colour when lit")]
	ref Color m_Color;

	[Attribute("6", UIWidgets.EditBox, "Emissive multiplier when lit")]
	int m_iBrightness;

	[Attribute("", UIWidgets.EditBox, "SIGNAL rule: name of the signal")]
	string m_sSignal;

	[Attribute("0.5", UIWidgets.EditBox, "SIGNAL rule: lit from this value ...")]
	float m_fSignalMin;

	[Attribute("1", UIWidgets.EditBox, "SIGNAL rule: ... to this one")]
	float m_fSignalMax;

	[Attribute("0", UIWidgets.EditBox, "ENGINE_STOPPED rule: this engine only (m_EngIndex); 0: any")]
	int m_iEngine;

	[Attribute("", UIWidgets.EditBox, "Signal (0..1) that dims the lamps, e.g. PanelLighting, stepped by a R3D_MFDBrightnessAction. Empty: always at full brightness")]
	string m_sLevelSignal;

	ParametricMaterialInstanceComponent m_Material;
	IEntity m_Lamp;
	float m_fLevel = 1;	// level last set
	int m_iShown = -1;	// multiplier last set
}

enum R3D_ELampRule
{
	POWER,			//!< status lamps: lit while the aircraft has electrical power
	GEAR_DOWN,		//!< gear down and locked (with power)
	ENGINE_STOPPED,	//!< any engine below running RPM, e.g. low fuel or oil pressure (with power)
	DAMAGE,			//!< warnings: the aircraft is damaged (with power)
	SIGNAL,			//!< a signal of the aircraft is within m_fSignalMin and m_fSignalMax (with power)
	GEAR_NOT_DOWN,	//!< the gear is moving or up (with power)
	NO_POWER		//!< lit without electrical power
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Switches the panel lamps (emissive only, no lights)")]
class R3D_PanelLampsComponentClass : R3D_AircraftFrameComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! The panel lamps are glass domes on the instrument panels, one model per colour in a slot of the aircraft. A lamp is
//! lit by raising its material's emissive multiplier: it glows but casts no light. Each group follows a rule on the
//! aircraft's state (power, gear, engines, damage). Worked out on every machine that shows the aircraft, from
//! replicated state, only while a camera is near; nothing is replicated and a dedicated server skips it.
class R3D_PanelLampsComponent : R3D_AircraftFrameComponent
{
	[Attribute("100", UIWidgets.EditBox, "Lamps update while a camera is within this distance, m")]
	protected float m_fRange;

	[Attribute("60", UIWidgets.EditBox, "Engine RPM (%) below which an engine counts as stopped")]
	protected float m_fRunningRpm;

	[Attribute(desc: "Gear signals that must all read 0 for the gear to count as down and locked (1: up). Empty: GearMainL, GearMainR, GearNose, those the aircraft has")]
	protected ref array<string> m_aGearSignals;

	[Attribute(desc: "Lamp groups")]
	protected ref array<ref R3D_PanelLampGroup> m_aGroups;

	protected ref R3D_AircraftFlightData m_Data;
	protected SignalsManagerComponent m_Signals;
	protected SlotManagerComponent m_Slots;
	protected SCR_DamageManagerComponent m_Damage;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected ref array<int> m_aGear = {};
	protected bool m_bGearGuessed;	// the usual names: those the aircraft has count. Names from the prefab must all be there
	protected float m_fTimer;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		if (System.IsConsoleApp() || !m_aGroups)
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! A gear signal can be added after the aircraft is ready: looked for again until all are there
	protected void FindGear()
	{
		if (!m_aGearSignals || m_aGearSignals.IsEmpty())
		{
			m_aGearSignals = {"GearMainL", "GearMainR", "GearNose"};
			m_bGearGuessed = true;
		}
		if (m_aGear.Count() == m_aGearSignals.Count())
			return;
		m_aGear.Clear();
		foreach (string name : m_aGearSignals)
		{
			int signal = m_Signals.FindSignal(name);
			if (signal != -1)
				m_aGear.Insert(signal);
		}
	}

	//! Down and locked
	protected bool IsGearDown()
	{
		FindGear();
		if (!m_bGearGuessed && m_aGear.Count() < m_aGearSignals.Count())
			return false;
		foreach (int signal : m_aGear)
		{
			if (Math.AbsFloat(m_Signals.GetSignalValue(signal)) >= 0.02)
				return false;
		}
		return !m_aGear.IsEmpty();
	}

	//! engine 0: any of them
	protected bool IsEngineStopped(int engine)
	{
		if (!m_Controller)
			return false;
		foreach (ADM_EngineComponent e : m_Controller.GetEngines())
		{
			if (engine > 0 && e.GetIndex() != engine)
				continue;
			bool ok;
			float rpm = m_Data.FieldValue("RPM" + e.GetIndex(), ok);
			if (!ok || rpm < m_fRunningRpm)
				return true;
		}
		return false;
	}

	//! Is this group lit? An aircraft with rules of its own overrides this.
	protected bool Rule(R3D_PanelLampGroup group, bool power)
	{
		if (group.m_eRule == R3D_ELampRule.NO_POWER)
			return !power && (!m_Damage || m_Damage.GetState() != EDamageState.DESTROYED);
		if (!power)
			return false;
		switch (group.m_eRule)
		{
			case R3D_ELampRule.POWER:
				return true;
			case R3D_ELampRule.GEAR_DOWN:
				return IsGearDown();
			case R3D_ELampRule.GEAR_NOT_DOWN:
				return !IsGearDown();
			case R3D_ELampRule.ENGINE_STOPPED:
				return IsEngineStopped(group.m_iEngine);
			case R3D_ELampRule.DAMAGE:
				return m_Damage && m_Damage.GetState() != EDamageState.UNDAMAGED;
			case R3D_ELampRule.SIGNAL:
				int signal = m_Signals.FindSignal(group.m_sSignal);
				float value;
				if (m_Controller && m_Controller.IsSignalSet(group.m_sSignal))
					value = m_Controller.GetSetSignal(group.m_sSignal, 0);
				else if (signal != -1)
					value = m_Signals.GetSignalValue(signal);
				else
					return false;
				return value >= group.m_fSignalMin && value <= group.m_fSignalMax;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTimer -= timeSlice;
		if (m_fTimer > 0)
			return;
		m_fTimer = 0.25;

		CameraManager cams = GetGame().GetCameraManager();
		if (!cams || !cams.CurrentCamera())
			return;
		if (vector.DistanceSq(cams.CurrentCamera().GetOrigin(), owner.GetOrigin()) > m_fRange * m_fRange)
			return;
		if (!m_Data)
		{
			m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
			m_Slots = SlotManagerComponent.Cast(owner.FindComponent(SlotManagerComponent));
			if (!m_Signals || !m_Slots)
				return;
			m_Data = new R3D_AircraftFlightData(owner);
			m_Damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
			m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		}

		bool power = m_Data.HasPower();
		foreach (R3D_PanelLampGroup group : m_aGroups)
		{
			// the slot's entity can arrive after init or be replaced
			EntitySlotInfo slot = m_Slots.GetSlotByName(group.m_sSlot);
			IEntity lamp;
			if (slot)
				lamp = slot.GetAttachedEntity();
			if (lamp != group.m_Lamp)
			{
				group.m_Lamp = lamp;
				group.m_Material = null;
				group.m_iShown = -1;
				group.m_fLevel = 1;
				if (lamp)
				{
					group.m_Material = ParametricMaterialInstanceComponent.Cast(lamp.FindComponent(ParametricMaterialInstanceComponent));
					if (group.m_Material && group.m_Color)
						group.m_Material.SetEmissiveColor(group.m_Color.PackToInt());
				}
			}
			if (!group.m_Material)
				continue;

			// dimmed through the colour: the multiplier only takes whole numbers
			if (!group.m_sLevelSignal.IsEmpty() && group.m_Color)
			{
				float level = R3D_MFDBrightnessAction.GetBrightness(m_Signals, group.m_sLevelSignal, m_Controller);
				if (level != group.m_fLevel)
				{
					group.m_fLevel = level;
					float dim = Math.Pow(level, 2.2);	// perceptual, as on the screens
					group.m_Material.SetEmissiveColor(Color(group.m_Color.R() * dim, group.m_Color.G() * dim, group.m_Color.B() * dim, group.m_Color.A()).PackToInt());
				}
			}

			int want = 0;
			if (Rule(group, power))
				want = group.m_iBrightness;
			if (want != group.m_iShown)
			{
				group.m_Material.SetEmissiveMultiplier(want);
				group.m_iShown = want;
				Print(string.Format("R3D panel lamps %1: %2 (rule %3, power %4)", group.m_sSlot, want, typename.EnumToString(R3D_ELampRule, group.m_eRule), power), LogLevel.VERBOSE);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! for tests: the multiplier last set on a group's lamps (-1: no lamp model found)
	int GetGroupBrightness(string slot)
	{
		if (!m_aGroups)
			return -1;
		foreach (R3D_PanelLampGroup group : m_aGroups)
		{
			if (group.m_sSlot == slot)
				return group.m_iShown;
		}
		return -1;
	}
}
