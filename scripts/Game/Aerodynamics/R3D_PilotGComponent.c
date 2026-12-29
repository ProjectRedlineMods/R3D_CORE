class R3D_PilotGComponentClass : R3D_AircraftFrameComponentClass
{
}

//! High g dims the sight of a player aboard, from the outer edges inwards, to a blackout (Arma Reforger). Worked out on
//! that player's own machine from the load factor the flight model already has there: nothing is sent. The numbers are in
//! R3D_PilotGModel, the look in R3D_PilotGView. ADM_AirplaneInput lets go of the stick
//! while IsBlackedOut(). Nothing happens to AI pilots.
class R3D_PilotGComponent : R3D_AircraftFrameComponent
{
	[Attribute("0", UIWidgets.EditBox, "g added to every limit by the aircraft: anti-G suit up to 1, trained straining 3 to 4; 0 a relaxed person sitting upright")]
	float m_fProtection;
	[Attribute("0", UIWidgets.EditBox, "g by which sight starts to fade sooner; the g that takes all of it stays the same", "0 inf")]
	float m_fEarlier;
	[Attribute("1", UIWidgets.EditBox, "Times as long until sight is gone and until the pilot passes out", "0.1 inf")]
	float m_fSlower;

	static const float SIGHT_TO_FLY = 0.5;	// sight that is back before the pilot takes the stick again
	static const float CHECK_TIME = 0.5;	// s between looks at who is aboard and whether it stands on its wheels

	protected ADM_FixedWingSimulation m_Sim;
	protected VehicleWheeledSimulation m_Wheels;
	protected ref R3D_PilotGModel m_Model;
	protected ref R3D_PilotGView m_View;
	protected IEntity m_Player;
	protected bool m_bAboard;
	protected bool m_bOnWheels;
	protected float m_fNextCheck;
	protected bool m_bBlackedOut;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!System.IsConsoleApp())
			SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME);
	}

	override void EOnInit(IEntity owner)
	{
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		m_Wheels = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fNextCheck -= timeSlice;
		if (m_fNextCheck <= 0)
		{
			m_fNextCheck = CHECK_TIME;
			LookAround(owner);
		}
		if (!m_Model)
			return;
		m_Model.Step(GetFeltG(), timeSlice);
		if (m_Model.IsPassedOut() || m_Model.GetSight() <= 0)
			m_bBlackedOut = true;
		else if (m_Model.GetSight() >= SIGHT_TO_FLY)
			m_bBlackedOut = false;
		if (!m_bAboard && m_Model.IsRested())
		{
			Stop();
			return;
		}
		if (!m_View)
			m_View = new R3D_PilotGView();
		m_View.Show(m_Model.GetSight(), m_Model.GetClear());
	}

	//! Starts for a player who gets in. One who leaves gets the sight back at the usual pace, one who dies at once.
	protected void LookAround(IEntity owner)
	{
		IEntity player = SCR_PlayerController.GetLocalControlledEntity();
		m_bAboard = player && CompartmentAccessComponent.GetVehicleIn(player) == owner;
		ChimeraCharacter character = ChimeraCharacter.Cast(player);
		bool alive = character && character.GetCharacterController() && !character.GetCharacterController().IsDead();
		if (m_Model && (player != m_Player || !alive))
			Stop();
		if (!m_Model && m_bAboard && alive && m_Sim)
		{
			m_Player = player;
			m_Model = new R3D_PilotGModel(m_fProtection, m_fEarlier, m_fSlower);
		}
		if (m_Model)
			m_bOnWheels = m_Wheels && m_Wheels.HasAnyGroundContact();
	}

	//! The player aboard here sees nothing or has passed out, and has not come round yet
	bool IsBlackedOut()
	{
		return m_bBlackedOut;
	}

	//! The flight model's load factor counts lift only: 0 for an aircraft standing on its wheels
	protected float GetFeltG()
	{
		if (!m_bAboard || m_bOnWheels || !m_Sim)
			return 1;
		return m_Sim.GetLoadFactor();
	}

	protected void Stop()
	{
		m_bBlackedOut = false;
		m_Model = null;
		m_View = null;
		m_Player = null;
	}

	override void OnDelete(IEntity owner)
	{
		Stop();
		super.OnDelete(owner);
	}

	//! For tests
	R3D_PilotGModel GetModel()
	{
		return m_Model;
	}
}
