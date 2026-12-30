[ComponentEditorProps(category: "R3D/Vehicles", description: "Holds one light type off unless every listed signal is at most a limit, e.g. landing lights on gear doors that only work with the gear down")]
class R3D_LightInterlockComponentClass : ScriptComponentClass
{
}

//! Authority-side interlock: while any signal is above m_fMaxValue the light type is forced off. If it was on, it
//! comes back on once every signal is within the limit again; a click of its switch meanwhile turns that round. Light state replicates
//! through the light manager, so only the server checks. The crew's choice replicates too: switches show it instead of the dark light.
class R3D_LightInterlockComponent : ScriptComponent
{
	[Attribute("9", UIWidgets.ComboBox, "Light type held off (9 = HiBeam, the landing lights)", enums: ParamEnumArray.FromEnum(ELightType))]
	protected ELightType m_eLightType;

	[Attribute("", desc: "Vehicle signals that must all be at most Max Value for the lights to work, e.g. GearMainL GearMainR")]
	protected ref array<string> m_aSignals;

	[Attribute("5", desc: "Highest signal value that still allows the lights, e.g. 5 deg of a gear that reads 0 down and 90 up")]
	protected float m_fMaxValue;

	[Attribute("", desc: "Vehicle signal of a crew switch (R3D_SignalToggleAction) that holds the lights off too while it is on; empty for none")]
	protected string m_sOffSignal;

	[Attribute("0.25", desc: "Seconds between checks")]
	protected float m_fCheckInterval;

	protected BaseLightManagerComponent m_Lights;
	protected SignalsManagerComponent m_Signals;
	protected ref array<int> m_aSignalIdx = {};

	[RplProp()]
	protected bool m_bWanted;	// the light comes back on when it is allowed again

	//------------------------------------------------------------------------------------------------
	//! Position of the switch of a light type: what the crew chose, also while an interlock keeps the light itself dark
	static bool IsSwitchedOn(IEntity vehicle, ELightType type)
	{
		if (!vehicle)
			return false;

		BaseLightManagerComponent lights = BaseLightManagerComponent.Cast(vehicle.FindComponent(BaseLightManagerComponent));
		if (lights && lights.GetLightsState(type))
			return true;

		R3D_LightInterlockComponent interlock = Find(vehicle, type);
		return interlock && interlock.m_bWanted;
	}

	//------------------------------------------------------------------------------------------------
	//! The interlock of a light type, null when the vehicle has none for it
	static R3D_LightInterlockComponent Find(IEntity vehicle, ELightType type)
	{
		if (!vehicle)
			return null;

		array<Managed> found = {};
		vehicle.FindComponents(R3D_LightInterlockComponent, found);
		foreach (Managed one : found)
		{
			R3D_LightInterlockComponent interlock = R3D_LightInterlockComponent.Cast(one);
			if (interlock && interlock.m_eLightType == type)
				return interlock;
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	//! True while the switch only sets what happens later: the light is held off, or about to come back
	bool IsHolding()
	{
		return m_bWanted || !IsAllowed();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a crew member used the switch while IsHolding. The light stays dark, only the choice changes.
	void PressSwitch()
	{
		if (!m_Lights)
			return;

		bool on = m_Lights.GetLightsState(m_eLightType);
		SetWanted(!on && !m_bWanted);
		if (on)
			m_Lights.SetLightsState(m_eLightType, false);
	}

	//------------------------------------------------------------------------------------------------
	protected void SetWanted(bool wanted)
	{
		if (m_bWanted == wanted)
			return;
		m_bWanted = wanted;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! True while the interlock lets the lights work
	bool IsAllowed()
	{
		if (!m_sOffSignal.IsEmpty() && R3D_SignalToggleAction.IsOn(R3D_CrewAccess.ControllerOf(GetOwner()), m_Signals, m_sOffSignal))
			return false;

		if (!m_Signals || !m_aSignals)
			return true;

		if (m_aSignalIdx.Count() != m_aSignals.Count())
		{
			m_aSignalIdx.Clear();
			foreach (string name : m_aSignals)
				m_aSignalIdx.Insert(m_Signals.FindSignal(name));
		}

		foreach (int idx : m_aSignalIdx)
		{
			if (idx >= 0 && m_Signals.GetSignalValue(idx) > m_fMaxValue)
				return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void Check()
	{
		if (!m_Lights)
			return;

		bool on = m_Lights.GetLightsState(m_eLightType);
		if (!IsAllowed())
		{
			if (on)
			{
				SetWanted(!m_bWanted);	// first the light that was on, then each time something switches it on
				m_Lights.SetLightsState(m_eLightType, false);
			}
			return;
		}

		if (m_bWanted)
		{
			SetWanted(false);
			m_Lights.SetLightsState(m_eLightType, !on);	// on already: switched on by something else since the last look
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Lights = BaseLightManagerComponent.Cast(owner.FindComponent(BaseLightManagerComponent));
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (m_Lights && Replication.IsServer())
			GetGame().GetCallqueue().CallLater(Check, Math.Max(m_fCheckInterval, 0.05) * 1000, true);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Check);
		super.OnDelete(owner);
	}
}

//! Light switches of a vehicle with an interlock name and set the crew's choice while the light is held off
modded class LightUserAction
{
	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		R3D_LightInterlockComponent interlock = R3D_LightInterlockComponent.Find(pOwnerEntity, m_eLightType);
		if (!interlock || !pUserEntity || !interlock.IsHolding())
		{
			super.PerformAction(pOwnerEntity, pUserEntity);
			return;
		}

		if (RplSession.Mode() != RplMode.Client)
			interlock.PressSwitch();
		PlaySound(pOwnerEntity, R3D_LightInterlockComponent.IsSwitchedOn(pOwnerEntity, m_eLightType));
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		if (!R3D_LightInterlockComponent.Find(GetOwner(), m_eLightType))
			return super.GetActionNameScript(outName);

		outName = "";
		UIInfo info = GetUIInfo();
		if (info)
			outName = info.GetName() + " ";
		if (R3D_LightInterlockComponent.IsSwitchedOn(GetOwner(), m_eLightType))
			outName += "#AR-UserAction_State_Off";
		else
			outName += "#AR-UserAction_State_On";
		return true;
	}
}
