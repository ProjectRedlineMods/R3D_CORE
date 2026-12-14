[BaseContainerProps(), BaseContainerCustomStringTitleField("Cockpit control variable")]
class R3D_CockpitControlVariable
{
	[Attribute("", UIWidgets.EditBox, "Float variable in the character anim graph (player_main.agr), -1..1, e.g. R3D_YokePitch")]
	string m_sVariable;

	[Attribute("", UIWidgets.EditBox, "Vehicle signal it follows, e.g. ElevatorDeflect")]
	string m_sSignal;

	[Attribute("25", UIWidgets.EditBox, "Signal value that maps to full travel (variable 1); negative when the signal runs the other way, e.g. -25 for ElevatorDeflect, which is negative when pulling")]
	float m_fFullSignal;

	[Attribute("1", UIWidgets.Slider, "Travel for negative signal values, as a share of full travel. Must match the vehicle graph (e.g. 0.35 when the yoke pushes forward less than it pulls)", "0 1 0.01")]
	float m_fNegativeScale;

	int m_iSignal = -1;
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Moves the seated crew's hands and feet with the cockpit controls")]
class R3D_CockpitControlsAnimComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Feeds the aircraft's control signals (surface deflections) into the anim graph variables of the characters
//! sitting in the listed compartments, so their hand and foot IK follows the yokes and rudder pedals that the
//! vehicle graph animates from the same signals.
//! The variables are R3D_ ones in player_main.agr, because the engine overwrites the helicopter
//! cyclic variables for whoever sits in the driver (pilot) seat.
//! Visual only: runs on every machine from the replicated signals and does nothing on a dedicated server.
class R3D_CockpitControlsAnimComponent : R3D_AircraftFrameComponent
{
	[Attribute("", UIWidgets.Object, "Character variables and the signals that drive them")]
	protected ref array<ref R3D_CockpitControlVariable> m_aVariables;

	[Attribute("", UIWidgets.EditBox, "CompartmentUniqueName of the seats whose occupants hold the controls, e.g. Pilot, Copilot")]
	protected ref array<string> m_aCompartments;

	protected SignalsManagerComponent m_Signals;
	protected ref array<BaseCompartmentSlot> m_aSeats = {};
	protected ref array<IEntity> m_aBoundCharacters = {};
	protected ref array<ref array<int>> m_aBoundIds = {};
	protected float m_fSeatRefresh;
	protected ref array<float> m_aValues = {};	// this frame's value of each of m_aVariables

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !m_aVariables || m_aVariables.IsEmpty() || !m_aCompartments || m_aCompartments.IsEmpty())
			return;

		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (!m_Signals)
			return;

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! Compartments can sit on the aircraft or on its slot children, which attach after OnPostInit
	protected void FindSeats(IEntity owner)
	{
		m_aSeats.Clear();
		array<IEntity> owners = {owner};
		IEntity child = owner.GetChildren();
		while (child)
		{
			owners.Insert(child);
			child = child.GetSibling();
		}

		array<BaseCompartmentSlot> list = {};
		foreach (IEntity o : owners)
		{
			BaseCompartmentManagerComponent cm = BaseCompartmentManagerComponent.Cast(o.FindComponent(BaseCompartmentManagerComponent));
			if (!cm)
				continue;
			list.Clear();
			cm.GetCompartments(list);
			foreach (BaseCompartmentSlot s : list)
			{
				if (m_aCompartments.Contains(s.GetCompartmentUniqueName()) && !m_aSeats.Contains(s))
					m_aSeats.Insert(s);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Variable ids of a character's anim graph, bound once per character
	protected array<int> GetIds(IEntity character, CharacterAnimationComponent anim)
	{
		int i = m_aBoundCharacters.Find(character);
		if (i >= 0)
			return m_aBoundIds[i];

		array<int> ids = {};
		foreach (R3D_CockpitControlVariable v : m_aVariables)
		{
			ids.Insert(anim.BindVariableFloat(v.m_sVariable));
		}
		m_aBoundCharacters.Insert(character);
		m_aBoundIds.Insert(ids);
		return ids;
	}

	//------------------------------------------------------------------------------------------------
	protected float ReadVariable(R3D_CockpitControlVariable v)
	{
		if (v.m_iSignal < 0)
			v.m_iSignal = m_Signals.FindSignal(v.m_sSignal);
		if (v.m_iSignal < 0 || v.m_fFullSignal == 0)
			return 0;

		float t = m_Signals.GetSignalValue(v.m_iSignal) / v.m_fFullSignal;
		return Math.Clamp(t, 0, 1) + v.m_fNegativeScale * Math.Clamp(t, -1, 0);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		m_fSeatRefresh -= timeSlice;
		if (m_aSeats.Count() < m_aCompartments.Count() && m_fSeatRefresh <= 0)
		{
			m_fSeatRefresh = 1;
			FindSeats(owner);
		}

		// forget characters that left their seat, so a re-seated or replaced character binds again
		for (int i = m_aBoundCharacters.Count() - 1; i >= 0; i--)
		{
			bool seated = false;
			foreach (BaseCompartmentSlot s : m_aSeats)
			{
				if (s.GetOccupant() == m_aBoundCharacters[i])
					seated = true;
			}
			if (!seated)
			{
				m_aBoundCharacters.Remove(i);
				m_aBoundIds.Remove(i);
			}
		}

		// the control values are read once, and only when a seat is occupied (nothing to do in an empty aircraft); the
		// buffer is kept between frames
		bool read = false;
		foreach (BaseCompartmentSlot seat : m_aSeats)
		{
			IEntity character = seat.GetOccupant();
			if (!character)
				continue;
			if (!read)
			{
				read = true;
				m_aValues.Clear();
				foreach (R3D_CockpitControlVariable v : m_aVariables)
				{
					m_aValues.Insert(ReadVariable(v));
				}
			}
			CharacterAnimationComponent anim = CharacterAnimationComponent.Cast(character.FindComponent(CharacterAnimationComponent));
			if (!anim)
				continue;

			array<int> ids = GetIds(character, anim);
			foreach (int k, int id : ids)
			{
				if (id >= 0)
					anim.SetVariableFloat(id, m_aValues[k]);
			}
		}
	}
}
