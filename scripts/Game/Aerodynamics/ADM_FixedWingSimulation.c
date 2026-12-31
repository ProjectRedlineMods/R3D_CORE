//! What the parts of one flight model step hand on to each other (ADM_FixedWingSimulation.Simulate)
class R3D_FlightStep
{
	bool m_bSimulates;
	bool m_bLight;
	ADM_AirplaneInput m_Input;
	int m_iSurfaceIndex;
	bool m_bShowDebug;
	bool m_bKeepForces;
	vector m_vAeroSum;
	vector m_vCom;
	vector m_vCoa;
	vector m_vBodyMat[4];
	vector m_vBodyCom;
	vector m_vCoaApply;
	vector m_vWind;
	vector m_vAbsoluteVelocity;
	vector m_vFlowVelocity;
	vector m_vFlowVelocityLocal;
	float m_fDensity;
	float m_fDynamicPressure;
	float m_fStallMargin;
	int m_iStallSection;
	bool m_bFlying;
	float m_fWingStallMargin;
	float m_fMarginLeft;		// the same for each half of the main wing
	float m_fMarginRight;
	float m_fMainArea;
	float m_fMachSqr;
	ref map<int, float> m_mSlipPressure;
	float m_fSwirl;
	float m_fGroundY;
}

[EntityEditorProps(category: "GameScripted/Physics", description: "Fixed Wing Simulation Component")]
class ADM_FixedWingSimulationClass: ScriptGameComponentClass
{
}

class ADM_FixedWingSimulation : ScriptGameComponent
{
	//------------------------------------------------------------------------------------------------
	[Attribute(defvalue: "", uiwidget: UIWidgets.Object, "Contains wing sections which form the entire wing", category: "Fixed Wing Simulation")]
	ref array<ref ADM_Wing> m_Wings;
	
	[Attribute(category: "Fixed Wing Simulation", desc: "Offset for aerodynamic center. For drag calculation.")]
	protected ref PointInfo m_pAerodynamicCenterOffset;
	
	[Attribute(params: "0 inf", category: "Fixed Wing Simulation")]
	protected float m_fFrontalDragArea;
	
	[Attribute(params: "0 inf", category: "Fixed Wing Simulation")]
	protected float m_fFrontalDragCoefficient;
	
	[Attribute(params: "0 inf", category: "Fixed Wing Simulation")]
	protected float m_fSideDragArea;
	
	[Attribute(params: "0 inf", category: "Fixed Wing Simulation")]
	protected float m_fSideDragCoefficient;
	
	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Fuselage drag when the air meets it from below or above (a high angle of attack, a hard pull): drag area x drag coefficient seen from below, m^2. 0: none (aircraft tuned without it)")]
	protected float m_fVerticalDrag;

	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Drag rise near the speed of sound: how much the frontal drag grows, as a share of itself, from m_fCriticalMach to Mach 1.05 (2: three times as much). 0: none (aircraft tuned without it)")]
	protected float m_fMachDragRise;

	[Attribute("0.7", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Mach number where the drag rise starts")]
	protected float m_fCriticalMach;

	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Turbulence: random gusts from the weather, times this (1: as the weather says, 0: none). Strength by the military flying-qualities turbulence model (Dryden, MIL-F-8785C / MIL-HDBK-1797): near the ground a tenth of the wind speed, growing with rain; higher up smooth (0.5 m/s) under overcast, moderate (about 3) in rain, severe (6) in a storm; with the height-dependent gust lengths, and a rolling gust across the span. Only on the machine that flies the aircraft (everyone else sees its movement as usual); acts on the wings and body, not on propeller thrust, and the server's g-limit check for a player-flown aircraft does not see it")]
	protected float m_fTurbulence;

	[Attribute("0", UIWidgets.CheckBox, category: "Fixed Wing Simulation", desc: "Air temperature: the air's density and speed of sound follow the day's temperature (warm afternoons thin the air: longer takeoffs, less engine power). From the game master's temperature override when it is on (its low at 05:00, its high at 15:00), otherwise 15 C +- 5 C over the day. Set on one aircraft it applies to all (one atmosphere). Off: the standard atmosphere")]
	protected bool m_bAirTemperature;

	[Attribute("0", UIWidgets.CheckBox, category: "Fixed Wing Simulation", desc: "Ground effect from the ground under each wing section (a banked wing near the ground, a wing over a slope or a drop), not only under the aircraft's centre. Looked up only within a wingspan of the ground")]
	protected bool m_bWingGround;
	protected int m_iWingGroundOf = -1;	// m_bWingGround: the wing m_fWingGroundH was looked up for this step
	protected float m_fWingGroundH;		// its centre's height over the ground, m

	[Attribute("0", UIWidgets.CheckBox, category: "Fixed Wing Simulation", desc: "Lift at high speed by the wing's aspect ratio (finite-wing compressibility, as in DATCOM: a short wing gains less than a long one), from Mach 0 on without a step, held at its Mach 0.75 value above; the gain fades out towards the wing's peak lift, which stays as it is. Off: the 2D Prandtl-Glauert factor from Mach 0.25, as before")]
	protected bool m_bMachLift;

	[Attribute(params: "0 1", defvalue: "1", category: "Fixed Wing Simulation")]
	protected float m_fWindStrength;
	
	[Attribute(uiwidget: UIWidgets.Object, category: "Fixed Wing Simulation")]
	protected ref array<ref ADM_LandingGear> m_Gear;
	
	[Attribute(category: "Fixed Wing Simulation")]
	protected string m_sHullHitzone;

	[Attribute(defvalue: "3", params: "0 15 0.5", uiwidget: UIWidgets.Slider, category: "Fixed Wing Simulation", desc: "Stall warning (vehicle signal StallWarning) when a wing section comes within this many degrees of its stall angle of attack")]
	protected float m_fStallWarnMargin;

	[Attribute("0", UIWidgets.CheckBox, category: "Fixed Wing Simulation", desc: "Place the aerodynamic forces on the physics body instead of the entity. At speed the body is a step ahead of the entity (measured 1.5 m at 100 m/s), so forces placed from the entity act that far aft of the centre of mass: a nose-down moment growing with speed that holds the nose on the runway. Off: as before (aircraft tuned around it)")]
	protected bool m_bForcesAtBody;
	
	[Attribute("0.6", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Propeller slipstream over the wing: the share of the fully grown slipstream's extra dynamic pressure (thrust / disc area) that the sections behind a propeller feel (ADM_WingSection m_iSlipstreamEngine). It fades in from 10 to 30 m/s (no lift standing still)")]
	protected float m_fSlipstreamFactor;

	[Attribute("0", UIWidgets.CheckBox, category: "Fixed Wing Simulation", desc: "The slipstream also turns the flow: the blown share of a section meets air sped up along the propeller axis, so it sees a smaller angle of attack (the wing behind a propeller at full power at low speed stalls later; the extra pressure is m_fSlipstreamFactor's). Off: pressure only (the old behaviour)")]
	protected bool m_bSlipstreamFlow;

	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Stall lag: past the stall angle the flow stays on the wing for this many chord lengths of travel (the lift held a moment), and once it has come away it takes twice as long to come back (the lift reduced until it has). About 4. 0: the lift curve as it is, at once")]
	protected float m_fStallLag;

	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Downwash: the main wing bends the air behind it down, so the tailplane meets it at a smaller angle, by 2 CL / (pi x aspect ratio) of the main wing (radians). 1: the textbook amount, 0: off (aircraft tuned without it). The tail then steadies the pitch less, as on a real aircraft: retrim the tail incidence")]
	protected float m_fDownwash;

	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Pitching moment of the main wing's own camber at zero lift, Cm0 about each section's aerodynamic centre (negative: nose down, typical -0.03 to -0.1). 0: none (aircraft tuned without it)")]
	protected float m_fWingPitchMoment;

	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Extra pitching moment coefficient of a fully lowered flap on its section (negative: nose down, typical -0.1 to -0.3), in proportion to the flap's deflection. 0: none")]
	protected float m_fFlapPitchMoment;

	// pitch stability state: the main wing's lift coefficient of the last step (for the downwash), where it sits
	protected float m_fMainWingCL;
	protected float m_fMainLiftSum;
	protected float m_fMainQSSum;
	protected float m_fMainAreaNow;
	protected float m_fMainWingZ = 1e9;
	protected float m_fMainWingAR;
	protected vector m_vPitchTorqueNow;	// the pitching moments and the propellers' torque applied this step so far (world, N m); read between steps by GetAeroMomentAbout

	[Attribute("0", UIWidgets.CheckBox, category: "Fixed Wing Simulation", desc: "Measure each wing section's angle of attack against its own surface (the flow across the section's normal), not against the aircraft's up axis. An upright section (a fin) then answers to sideslip, as a fin does; off, it takes the aircraft's pitch for its angle of attack, so a single fin pushes sideways whenever the nose is raised (two mirrored fins cancel). Level sections are unchanged apart from dihedral, which now adds its roll response to sideslip. Off: as before (aircraft tuned around it). Fins need a symmetric lift curve with this on")]
	protected bool m_bSectionAoA;
	
	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Drag that comes with lift (the wingtip vortices): CL^2 / (pi x aspect ratio x 0.8) is added to every level section's drag, times this. 1: the textbook amount; less where the wing's own drag curve already grows with lift; 0: only the drag curve (aircraft tuned without it)")]
	protected float m_fInducedDrag;

	[Attribute("0", UIWidgets.EditBox, category: "Fixed Wing Simulation", desc: "Ground effect: close to the ground or the water (within about a wingspan) the wing makes more lift and less induced drag, so the aircraft floats in the flare and lifts off a little earlier. 1: the textbook amount, 0: off (aircraft tuned without it)")]
	protected float m_fGroundEffect;

	[Attribute(uiwidget: UIWidgets.Object, category: "Fixed Wing Simulation", desc: "What damage to the hit zones does to the flying: drag and lost lift")]
	protected ref array<ref ADM_DamageEffect> m_aDamageEffects;

	//------------------------------------------------------------------------------------------------
	protected ADM_FixedWingSimulationSystem m_UpdateSystem = null;
	protected ADM_AirplaneControllerComponent m_AirplaneController = null;
	protected SignalsManagerComponent m_SignalsManager;
	protected RplComponent m_RplComponent;
	protected VehicleWheeledSimulation m_WheelSim;
	private SCR_VehicleDamageManagerComponent m_DamageManager = null;
	protected int m_iRPMSignal = -1;
	protected int m_iThrustLeverSignal = -1;	// throttle input -1..1 (reverse below 0) as 0..1
	protected float m_fShownThrust;				// the thrust input the signals show (smoothed where not simulated)
	protected int m_iStallMarginSignal = -1;	// degrees of angle of attack left before the nearest wing section stalls
	protected int m_iStallWarningSignal = -1;	// 1 while a wing section is within m_fStallWarnMargin of its stall
	protected float m_fStallMargin = 30;
	protected float m_fLoadFactor = 1;	// aerodynamic load factor of the last step, g (lift along the aircraft's up axis / weight)
	protected float m_fLoadMax = -1000;	// highest / lowest load factor of the steps since TakeLoadFactorRange
	protected float m_fLoadMin = 1000;
	// per wing (R3D_AircraftOverstressComponent m_bPerWing): side 0 the wing at -x, 1 at +x
	protected float m_fBendStep[2];		// root bending of the main wing's lift this step, N m
	protected float m_fBendAreaX;		// area x |x| of the main wing's level sections, for the 1 g bending
	protected float m_fBendArea;
	protected float m_fSideLoad[2];		// load factor each wing root carries, g (last step)
	protected float m_fSideMax[2] = {-1000, -1000};
	protected float m_fSideMin[2] = {1000, 1000};
	// ultimate loads (R3D_AircraftOverstressComponent): each wing's time past them, physics-step by physics-step
	protected float m_fUltPos = 1000;	// g (1000: none set)
	protected float m_fUltNeg = -1000;
	protected float m_fUltRun[2];		// s the wing has stayed past it, up to this step
	protected float m_fUltRunMax[2];	// longest run since the last TakeUltimateRun
	protected bool m_bUltStep[2];		// a step has run since then

	//! The wing loads past which the airframe is at its ultimate load, g (negative: the push side)
	void SetUltimateLoads(float positive, float negative)
	{
		m_fUltPos = positive;
		m_fUltNeg = negative;
	}

	//! Longest continuous time either side has stayed past its ultimate load in physics steps since the last call, s;
	//! false when no step ran (a light copy)
	bool TakeUltimateRun(int side, out float seconds)
	{
		if (!m_bUltStep[side])
			return false;
		seconds = m_fUltRunMax[side];
		m_fUltRunMax[side] = m_fUltRun[side];
		m_bUltStep[side] = false;
		return true;
	}
	protected R3D_AircraftOverstressComponent m_Frame;
	protected bool m_bFrameLooked;
	protected bool m_bPerWingOn;		// the frame component works per wing: the root bending is worked out
	protected int m_iStallSection = -1;		// wing * 100 + section nearest its stall
	protected float m_fWingStallMargin = 30;	// main wing, pitch-up side only
	protected float m_fRollStallCost;		// degrees less on one half of the wing than on the other
	protected bool m_bIsDestroyed = false;
	protected R3D_AircraftMassComponent m_Mass;
	protected vector m_vBalanceLastVel;	// ApplyLoadBalance: last step's velocity
	protected bool m_bBalanceVelKnown;
	protected float m_fBalanceLastAt;	// world time of that step, s
	protected vector m_vBalanceFelt;	// smoothed specific force, m/s^2 (parked: straight up, 1 g)
	protected ref array<float> m_aWingLift;	// share of each wing's lift left after damage (null: all of it)
	
	static const float SHARED_SURFACE_FADE = 0.1;	// s: a control surface not simulated here closes about two thirds of the gap to the shared angle

	protected vector m_vAerodynamicCenter = vector.Zero;
	protected vector m_vAerodynamicCenterOffset = vector.Zero;
	
	[RplProp()]
	ref array<float> m_fGearStates = {};
	
	[RplProp()]
	ref array<bool> m_bGearDeployed = {};

	//! Server: the gear was commanded up or down. Sends the new command (and where the gear is now) to every machine,
	//! which moves its gear itself from there. The gear's position is not sent as it moves: each copy arriving a moment
	//! late pulled the gear back on the machines that move it themselves, so it popped out and in.
	void SendGearCommand()
	{
		Replication.BumpMe();
	}
	
	//#ifdef WORKBENCH
	protected ref array<vector> m_vDebugForcePos = {};
	protected ref array<vector> m_vDebugForces = {};
	protected ref array<int> m_iDebugForceColor = {};
	protected static int s_iKeepForcesCli;	// -r3dKeepForces: 0 not looked up yet, 1 no, 2 yes
	protected bool m_bKeepForces;	// the lists above are only filled once a getter asked for them (from the next step on: the first answer is empty)
	//#endif
	
	//------------------------------------------------------------------------------------------------
	// Strength of the propellers' turning effects on this server, for every aircraft: 0 none at all, 1 as each aircraft
	// sets it. The server's value counts: it is sent to the machine that flies the aircraft.
	protected static float s_fPropTurnScale = 1;
	protected static ref array<ADM_FixedWingSimulation> s_aPropTurn = {};	// server: every aircraft, parked ones too (the system only knows those that move)
	[RplProp()]
	protected float m_fPropTurnScale = 1;

	//! Server: strength of the propellers' turning effects from now on, for the aircraft there are and those to come (0: off)
	static void SetPropTurnScale(float scale)
	{
		if (!Replication.IsServer())
			return;
		s_fPropTurnScale = Math.Max(scale, 0);
		foreach (ADM_FixedWingSimulation sim : s_aPropTurn)
		{
			if (sim)
				sim.TakePropTurnScale();
		}
	}

	//! Server: the setting for every aircraft. A client reads GetOwnPropTurnScale of an aircraft
	static float GetPropTurnScale()
	{
		return s_fPropTurnScale;
	}

	//! The strength this aircraft flies with, on every machine
	float GetOwnPropTurnScale()
	{
		return m_fPropTurnScale;
	}

	//! Server: this aircraft takes the server's setting
	protected void TakePropTurnScale()
	{
		if (!Replication.IsServer() || m_fPropTurnScale == s_fPropTurnScale)
			return;
		m_fPropTurnScale = s_fPropTurnScale;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	protected void ConnectToSystem()
	{
		if (!m_UpdateSystem) return;
		m_UpdateSystem.Register(this);
	}
	
	//------------------------------------------------------------------------------------------------
	protected void DisconnectFromSystem()
	{		
		if (!m_UpdateSystem) return;
		m_UpdateSystem.Unregister(this);
	}
	
	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		auto world = ChimeraWorld.CastFrom(owner.GetWorld());
		m_SignalsManager = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));	
		m_RplComponent = RplComponent.Cast(owner.FindComponent(RplComponent));
		if (Replication.IsServer())
			s_aPropTurn.Insert(this);
		TakePropTurnScale();
		// test hook: every aircraft with its forces on the physics body (to try an aircraft tuned without it)
		if (R3D_TestSwitch.IsOn("r3dForcesAtBody"))
			m_bForcesAtBody = true;
		m_DamageManager = SCR_VehicleDamageManagerComponent.Cast(owner.FindComponent(SCR_VehicleDamageManagerComponent));
		
		if (world) 
		{
			m_UpdateSystem = ADM_FixedWingSimulationSystem.Cast(world.FindSystem(ADM_FixedWingSimulationSystem));
		}
		
		if (m_pAerodynamicCenterOffset) 
		{
			m_pAerodynamicCenterOffset.Init(owner);
			m_vAerodynamicCenterOffset = m_pAerodynamicCenterOffset.GetModelTransformAxis(3);
		}
		
		if (m_SignalsManager) 
		{
			// local on every machine, each works them out itself: as networked signals they did not always reach clients,
			// and where they did a second writer there fought the server's copy (the thrust levers bounced)
			m_iRPMSignal = m_SignalsManager.AddOrFindSignal("RPM", 0);
			m_iThrustLeverSignal = m_SignalsManager.AddOrFindSignal("ThrustLever", 0.5);
			m_iStallMarginSignal = m_SignalsManager.AddOrFindSignal("StallMargin", 30);
			m_iStallWarningSignal = m_SignalsManager.AddOrFindSignal("StallWarning", 0);
		}
		
		if (m_DamageManager)
		{
			m_DamageManager.GetOnVehicleDestroyed().Insert(OnDestroyed);
		}
		
		// Surfaces that share one animation signal (a left and a right aileron, one of them inverted, drawn by one
		// signal): only the last writes it. Both writing it every frame put two values into one signal; on its own
		// machine the last write won, but a networked copy showed whichever changed last, flapping between the two.
		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		set<string> written = new set<string>();
		for (int s = surfaces.Count() - 1; s >= 0; s--)
		{
			surfaces[s].m_bWritesSignal = !written.Contains(surfaces[s].m_sSignal);
			written.Insert(surfaces[s].m_sSignal);
			surfaces[s].ResetZeroAngle();	// the trim it starts with
		}

		// a gear entry without its point is dropped (it would stop the whole aircraft's set-up here, and the frame code after)
		for (int g = m_Gear.Count() - 1; g >= 0; g--)
		{
			if (m_Gear[g] && m_Gear[g].m_vPosition)
				continue;
			Print("ADM_FixedWingSimulation: landing gear entry " + g + " has no m_vPosition point and is ignored: " + owner.GetPrefabData().GetPrefabName(), LogLevel.ERROR);
			m_Gear.RemoveOrdered(g);
		}
		foreach (ADM_LandingGear gear: m_Gear)
		{
			gear.m_vPosition.Init(owner);
			m_fGearStates.Insert(1);
			m_bGearDeployed.Insert(true);
		}
		
		if (owner.GetPhysics())
		{
			owner.GetPhysics().SetActive(true);
		}
		
		CalculatePanels();
		
		//#ifdef WORKBENCH
		ConnectToDiagSystem(owner);
		//#endif
		
		SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME | EntityEvent.PHYSICSACTIVE);
	}
	
	void OnDestroyed(int instigatorPlayerId)
	{
		// called for every vehicle destroyed anywhere in the world: a wreck has been through this already
		if (!m_bIsDestroyed && m_DamageManager && m_DamageManager.IsDestroyed())
		{
			m_bIsDestroyed = true;
			// the frame below stops, so the engine sound's "RPM" would freeze at its last value
			if (m_SignalsManager && m_iRPMSignal != -1)
				m_SignalsManager.SetSignalValue(m_iRPMSignal, 0);
			ADM_AirplaneControllerComponent controller = ADM_AirplaneControllerComponent.Cast(GetOwner().FindComponent(ADM_AirplaneControllerComponent));
			if (controller)
				controller.OnAircraftDestroyed();
			ClearEventMask(GetOwner(), EntityEvent.FRAME);
			DisconnectFromSystem();
			s_aPropTurn.RemoveItem(this);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	override void EOnInit(IEntity owner)
	{		
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		if (!m_AirplaneController)
		{
			Print("Error! ADM_FixedWingSimulation requires ADM_AirplaneControllerComponent!", LogLevel.ERROR);
			return;
		}
	}
	
	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		s_aPropTurn.RemoveItem(this);
		DisconnectFromSystem();
		if (m_DamageManager)
			m_DamageManager.GetOnVehicleDestroyed().Remove(OnDestroyed);
		
		//#ifdef WORKBENCH
		DisconnectFromDiagSystem(owner);
		//#endif
		
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnPhysicsActive(IEntity owner, bool activeState)
	{
		if (activeState)
			ConnectToSystem();
		else
			DisconnectFromSystem();
	}
	
	//------------------------------------------------------------------------------------------------
	//! Degrees of angle of attack left before the nearest lifting wing section stalls (30 on the ground or slow);
	//! negative once stalled. Machine simulating the aircraft; others read the StallMargin signal.
	float GetStallMargin()
	{
		return m_fStallMargin;
	}

	//! Degrees of angle of attack left before the main wing stalls nose up (the tailplane and the negative side left
	//! out): what stall protection eases the nose down for. Machine simulating the aircraft.
	float GetWingStallMargin()
	{
		return m_fWingStallMargin;
	}

	//! Of GetWingStallMargin: how many degrees the ailerons and the roll take from one half of the main wing, 0 with both halves alike.
	//! The margin plus this is that of the better half, about what the wing has left without them.
	float GetRollStallCost()
	{
		return m_fRollStallCost;
	}

	//------------------------------------------------------------------------------------------------
	//! Lift pressure of the main wing on one side (0: -x, 1: +x) in the last step, Pa: dynamic pressure times lift
	//! coefficient, the mean over its sections by area. Worked out on every machine, on onlookers' too (where
	//! GetLoadFactor stays 1), from the first call on: 0 until the next step.
	float GetWingLiftPressure(int side)
	{
		m_bKeepLiftPressure = true;
		if (m_bIsDestroyed || side < 0 || side > 1)
			return 0;
		return m_fLiftPressure[side];
	}
	protected bool m_bKeepLiftPressure;	// somebody reads it
	protected float m_fLiftPressure[2];	// Pa
	protected float m_fLiftPressureSum[2];	// this step's lift, N, and
	protected float m_fLiftPressureArea[2];	// the area it acts on, m2

	//! One main wing section's share of GetWingLiftPressure. surfaceCL: what its control surfaces add
	protected void NoteLiftPressure(ADM_WingSection s, float angleOfAttack, float surfaceCL, float q, float aspectRatio)
	{
		int side = s.m_vAerodynamicCenter[0] > 0;
		m_fLiftPressureSum[side] = m_fLiftPressureSum[side] + (surfaceCL + s.LiftWithLag(angleOfAttack, m_fStallLag)) * aspectRatio / (aspectRatio + 2) * q * s.m_fSurfaceArea;
		m_fLiftPressureArea[side] = m_fLiftPressureArea[side] + s.m_fSurfaceArea;
	}

	protected void EndLiftPressure()
	{
		for (int side = 0; side < 2; side++)
		{
			m_fLiftPressure[side] = 0;
			if (m_fLiftPressureArea[side] > 0)
				m_fLiftPressure[side] = m_fLiftPressureSum[side] / m_fLiftPressureArea[side];
			m_fLiftPressureSum[side] = 0;
			m_fLiftPressureArea[side] = 0;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! m_bSlipstreamFlow: the section's flow with the slipstream's axial speed-up blended in by the blown share. The
	//! slipstream's extra dynamic pressure p (already faded) speeds the axial flow from u to sqrt(u^2 + 2 p / rho).
	protected void BlowFlow(IEntity owner, float share, float p, float density, inout vector flow, inout vector flowLocal)
	{
		if (p <= 0 || density <= 0 || flowLocal[2] <= 0)
			return;
		// faded in over the first 10 m/s of axial flow, so the flow turns smoothly as it builds
		flowLocal[2] = flowLocal[2] + Math.Clamp(share, 0, 1) * Math.Clamp(flowLocal[2] / 10, 0, 1) * (Math.Sqrt(flowLocal[2] * flowLocal[2] + 2 * p / density) - flowLocal[2]);
		flow = owner.VectorToParent(flowLocal);
	}

	//------------------------------------------------------------------------------------------------
	//! Pitch stability, start of a step: last step's main wing lift coefficient, the main wing's place (once)
	protected void BeginPitchStep(float mainArea, bool forward)
	{
		m_fMainAreaNow = mainArea;
		// no flow over the main wing (or the air from behind): no downwash on the tail
		m_fMainWingCL = 0;
		if (m_fMainQSSum > 1 && forward)
			m_fMainWingCL = m_fMainLiftSum / m_fMainQSSum;
		m_fMainLiftSum = 0;
		m_fMainQSSum = 0;
		m_vPitchTorqueNow = vector.Zero;
		if (m_fMainWingZ < 1e8 || !m_Wings)
			return;
		// the main wing's place: its level sections' centres, by area; its aspect ratio: the largest wing's
		float z = 0;
		float area = 0;
		foreach (ADM_Wing w : m_Wings)
		{
			if (w.GetSurfaceArea() < 0.75 * mainArea)
				continue;
			if (w.GetSurfaceArea() >= mainArea)
				m_fMainWingAR = w.GetWholeAspectRatio();
			foreach (ADM_WingSection ws : w.m_Sections)
			{
				if (!IsLevel(ws))
					continue;
				z += ws.m_vAerodynamicCenter[2] * ws.m_fSurfaceArea;
				area += ws.m_fSurfaceArea;
			}
		}
		if (area > 0)
			m_fMainWingZ = z / area;
	}

	//! A level section (not a fin): its span within about 45 deg of horizontal, whatever its sweep
	protected bool IsLevel(ADM_WingSection s)
	{
		return Math.AbsFloat(s.m_vSpan.Normalized()[1]) < 0.7;
	}

	//! Main wing: a level section of a wing of at least 3/4 of the largest one's area
	protected bool IsMainLevel(int i, ADM_WingSection s)
	{
		return m_Wings[i].GetSurfaceArea() >= 0.75 * m_fMainAreaNow && IsLevel(s);
	}

	//! m_fDownwash: degrees off a tailplane section's angle of attack (a level section of a smaller wing behind the main wing)
	protected float DownwashDeg(int i, ADM_WingSection s)
	{
		if (m_Wings[i].GetSurfaceArea() >= 0.75 * m_fMainAreaNow || !IsLevel(s))
			return 0;
		if (s.m_vAerodynamicCenter[2] >= m_fMainWingZ || m_fMainWingAR <= 0)
			return 0;
		return m_fDownwash * 2 * m_fMainWingCL / (Math.PI * m_fMainWingAR) * Math.RAD2DEG;
	}

	//! A main wing section: its lift counted for the downwash, its pitching moment (camber and flap) applied as a pure torque
	protected void SectionPitch(IEntity owner, Physics physics, vector com, int i, ADM_WingSection s, float cl, float q, bool apply, float timeSlice)
	{
		if (!IsMainLevel(i, s))
			return;
		m_fMainLiftSum += cl * q * s.m_fSurfaceArea;
		m_fMainQSSum += q * s.m_fSurfaceArea;
		if (!apply || (m_fWingPitchMoment == 0 && m_fFlapPitchMoment == 0))
			return;
		float cm = m_fWingPitchMoment;
		if (m_fFlapPitchMoment != 0 && s.m_ControlSurfaces)
		{
			foreach (ADM_ControlSurface cs : s.m_ControlSurfaces)
			{
				if (ADM_ControlSurfaceFlap.Cast(cs) && cs.m_fMaxAngle > 0)
					cm += m_fFlapPitchMoment * Math.Clamp(cs.GetAngle() / cs.m_fMaxAngle, 0, 1);
			}
		}
		// nose-up moment cm q S c; a force pair 1 m apart along the body (up at the nose side)
		float moment = cm * q * s.m_fSurfaceArea * Math.AbsFloat(s.m_Chord);
		m_vPitchTorqueNow += owner.GetTransformAxis(2) * owner.GetTransformAxis(1) * moment;
		vector up = owner.GetTransformAxis(1) * (moment * timeSlice);
		physics.ApplyImpulseAt(com + owner.GetTransformAxis(2), up);
		physics.ApplyImpulseAt(com, -up);
	}

	//! Moment of all aerodynamic forces of the last step (wing sections, fuselage, gear; not thrust) about a world
	//! point, N m in world axes. For tests and diagnostics; machine simulating the aircraft.
	//! Diagnostics: the aero forces of the last simulated frame, in order (per wing section its lift then its drag, then the
	//! fuselage's long and side drag, then each lowered gear's drag), world space, N
	int GetDebugForceCount()
	{
		m_bKeepForces = true;
		return Math.Min(m_vDebugForces.Count(), m_vDebugForcePos.Count());
	}

	vector GetDebugForce(int i)
	{
		m_bKeepForces = true;
		if (!m_vDebugForces.IsIndexValid(i))
			return vector.Zero;
		return m_vDebugForces[i];
	}

	//! Diagnostics: where GetDebugForce(i) acts, world space
	vector GetDebugForcePos(int i)
	{
		m_bKeepForces = true;
		if (!m_vDebugForcePos.IsIndexValid(i))
			return vector.Zero;
		return m_vDebugForcePos[i];
	}

	vector GetAeroMomentAbout(vector point)
	{
		m_bKeepForces = true;
		vector sum;
		for (int i = 0; i < m_vDebugForces.Count() && i < m_vDebugForcePos.Count(); i++)
			sum += (m_vDebugForcePos[i] - point) * m_vDebugForces[i];
		// the wing's own pitching moments, from the same step as the forces (read between steps, both are the last
		// step's whole; the previous step's torque was used before, mixing two steps): a pure torque, the same about
		// any point
		return sum + m_vPitchTorqueNow;
	}

	//! Load factor of the last simulated step, g: the aerodynamic forces (wing sections, fuselage, gear; not thrust)
	//! along the aircraft's up axis over its weight. 1 in level flight, 0 on the ground at rest; negative pushing.
	//! Worked out on every machine from its own copy of the flight (smooth, unlike velocity differences).
	float GetLoadFactor()
	{
		return m_fLoadFactor;
	}

	//! Highest and lowest load factor of the physics steps since the last call (several steps can run in one frame),
	//! then starts again. False when no step ran since.
	void TakeLoadSteps(notnull array<float> into)
	{
		m_bKeepLoadSteps = true;
		into.Copy(m_aLoadSteps);
		m_aLoadSteps.Clear();
	}
	protected bool m_bKeepLoadSteps;	// somebody reads them
	protected ref array<float> m_aLoadSteps = {};
	static const int LOAD_STEP = 4;		// numbers per step
	static const int LOAD_STEPS_KEPT = 240;	// numbers: a very long frame's worth

	//! Wing index * 100 + section index nearest its stall, -1 for none
	int GetStallSection()
	{
		return m_iStallSection;
	}

	//! Stall warning margin, degrees
	float GetStallWarnMargin()
	{
		return m_fStallWarnMargin;
	}

	//------------------------------------------------------------------------------------------------
	//! Every control surface, wing by wing and section by section (a fixed order)
	void GetControlSurfaces(notnull array<ADM_ControlSurface> surfaces)
	{
		if (!m_Wings)
			return;
		foreach (ADM_Wing wing : m_Wings)
		{
			foreach (ADM_WingSection section : wing.m_Sections)
			{
				if (!section.m_ControlSurfaces)
					continue;
				foreach (ADM_ControlSurface surface : section.m_ControlSurfaces)
					surfaces.Insert(surface);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	void ResetTrim()
	{
		Wake();
		for (int i = 0; i < m_Wings.Count(); i++)
		{
			for (int j = 0; j < m_Wings[i].m_Sections.Count(); j++)
			{
				ADM_WingSection curSection = m_Wings[i].m_Sections[j];
				if (curSection.m_ControlSurfaces && curSection.m_ControlSurfaces.Count() > 0)
				{
					foreach(ADM_ControlSurface controlSurface: curSection.m_ControlSurfaces)
					{
						controlSurface.ResetZeroAngle();	
					}
				}
			}
		}
	}
	
	override event protected bool OnTicksOnRemoteProxy() { return true; };
	
	override event protected void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);

		bool isOwner = !m_RplComponent || m_RplComponent.IsOwner();
		HandOverGear(isOwner);
		if (!isOwner)
			UpdateShownGear(timeSlice);

		if (!owner.GetPhysics() || !m_AirplaneController || !m_AirplaneController.GetAirplaneInput())
			return;

		// a parked aircraft's physics sleeps and the simulation step does not run: the surfaces still follow the angles
		// the owner shares (a pilot working the controls on the ground)
		if (!isOwner && !owner.GetPhysics().IsActive())
			FollowSharedSurfaces(timeSlice);
		
		// only the machine that simulates it: a woken proxy body only fights the replicated movement
		bool gained = isOwner && m_iRestOwner == 0;	// it came (back) to this machine: what it knew of its rest is old
		m_iRestOwner = 0;
		if (isOwner)
			m_iRestOwner = 1;
		if (gained)
			Wake();
		if (isOwner)
			RestOrWake(owner, owner.GetPhysics(), timeSlice);
	}

	static const float REST_AFTER = 5;		// s of standing still
	static const float REST_SPEED = 0.05;	// m/s
	static const float REST_TURN = 0.01;	// rad/s
	protected float m_fStill;				// s it has stood still
	protected float m_fRestMass = -1;		// kg it went to sleep with
	protected vector m_vRestBalance;		// and where its load weighed
	protected bool m_bRestBrake;			// and its parking brake
	protected int m_iRestOwner = -1;		// 1 this machine simulates it, 0 another, -1 not looked at yet

	//! Something changed that a sleeping aircraft would not notice by itself (its trim, its load). Only does something on
	//! the machine that simulates it.
	void Wake()
	{
		if (!GetOwner() || (m_RplComponent && !m_RplComponent.IsOwner()))
			return;
		m_fStill = 0;
		m_fRestMass = -1;
		Physics physics = GetOwner().GetPhysics();
		if (physics && !physics.IsActive() && !GetOwner().GetParent())
			physics.SetActive(ActiveState.ACTIVE);
	}

	//! Its load, or the parking brake, is not as it was when it went to sleep
	protected bool RestChanged(Physics physics)
	{
		if (m_fRestMass < 0)
			return false;
		if (Math.AbsFloat(physics.GetMass() - m_fRestMass) > 5 || m_AirplaneController.GetAirplaneInput().IsParkingBrakeSet() != m_bRestBrake)
			return true;
		return m_Mass && vector.DistanceSq(m_Mass.GetBalanceOffset(), m_vRestBalance) > 0.0004;
	}

	//! An aircraft that stands on its wheels with nothing running sleeps: its physics is the dearest part of it, and the
	//! springs of its wheels never let the engine put it to sleep by itself. The controls, an engine, the gear or a
	//! different load wake it; a push or a hit does so by itself.
	protected void RestOrWake(IEntity owner, Physics physics, float timeSlice)
	{
		bool working = m_AirplaneController.GetAirplaneInput().HasAnyInput() || GearTravelling() || m_AirplaneController.IsAnyEngineOn();
		if (!physics.IsActive())
		{
			if (working || RestChanged(physics))
			{
				m_fStill = 0;
				m_fRestMass = -1;
				physics.SetActive(ActiveState.ACTIVE);
			}
			return;
		}
		m_fRestMass = -1;
		if (working || owner.GetParent() || physics.GetVelocity().LengthSq() > REST_SPEED * REST_SPEED || physics.GetAngularVelocity().LengthSq() > REST_TURN * REST_TURN)
		{
			m_fStill = 0;
			return;
		}
		m_fStill += timeSlice;
		if (m_fStill < REST_AFTER || !StandsOnWheels(owner))
			return;
		m_fStill = 0;
		m_fRestMass = physics.GetMass();
		m_bRestBrake = m_AirplaneController.GetAirplaneInput().IsParkingBrakeSet();
		if (!m_Mass)
			m_Mass = R3D_AircraftMassComponent.Cast(owner.FindComponent(R3D_AircraftMassComponent));
		if (m_Mass)
			m_vRestBalance = m_Mass.GetBalanceOffset();
		physics.SetActive(ActiveState.INACTIVE);
	}

	protected bool StandsOnWheels(IEntity owner)
	{
		VehicleWheeledSimulation wheels = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
		return wheels && wheels.HasAnyGroundContact();
	}
	
	protected IEntity m_LocalAboardCheckedFor;
	protected bool m_bLocalAboard;
	protected float m_fLocalAboardAt = -1;

	//! The full aerodynamics are needed on this machine although it does not simulate the aircraft: the authority (it
	//! deals the overstress damage from the load factor), a local player aboard (cockpit g and stall signals), and the
	//! plane debug view. The player check is refreshed twice a second.
	protected bool IsAeroNeededHere(IEntity owner)
	{
		if (!m_RplComponent || !m_RplComponent.IsProxy())
			return true;
		if (DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWPLANEDEBUG))
			return true;
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (me != m_LocalAboardCheckedFor || m_fLocalAboardAt < 0 || now - m_fLocalAboardAt > 0.5 || now < m_fLocalAboardAt)
		{
			m_LocalAboardCheckedFor = me;
			m_fLocalAboardAt = now;
			m_bLocalAboard = false;
			if (me)
			{
				SCR_CompartmentAccessComponent acc = SCR_CompartmentAccessComponent.Cast(me.FindComponent(SCR_CompartmentAccessComponent));
				if (acc && acc.GetVehicle() && acc.GetVehicle().GetRootParent() == owner.GetRootParent())
					m_bLocalAboard = true;
			}
		}
		return m_bLocalAboard;
	}

	//! A gear leg still on its way to the commanded position (a parked aircraft's physics is woken for it)
	protected bool GearTravelling()
	{
		int n = Math.Min(m_bGearDeployed.Count(), m_fGearStates.Count());
		for (int i = 0; i < n; i++)
		{
			if (m_bGearDeployed[i] && m_fGearStates[i] < 1)
				return true;
			if (!m_bGearDeployed[i] && m_fGearStates[i] > 0)
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! The gear shown on a machine that does not simulate the aircraft: its own copy runs to the replicated command
	//! (m_bGearDeployed) at the gear's own rate, every frame, so the animation is right even while the physics sleeps
	//! (the simulation step does not run then), and a machine that streams the aircraft in later starts at the
	//! commanded position instead of the transit value replicated with the last command.
	protected ref array<float> m_aShownGear = {};
	protected float ShownGear(int i)
	{
		if (i < m_aShownGear.Count())
			return m_aShownGear[i];
		return m_fGearStates[i];
	}

	protected void UpdateShownGear(float timeSlice)
	{
		if (!m_Gear || m_Gear.IsEmpty() || m_bGearDeployed.Count() < m_Gear.Count())
			return;
		bool first = m_aShownGear.IsEmpty();
		foreach (int i, ADM_LandingGear gear : m_Gear)
		{
			float target = 0;
			if (m_bGearDeployed[i])
				target = 1;
			if (first)
			{
				m_aShownGear.Insert(target);
			}
			else if (gear.m_fRotationRate > 0 && gear.m_fRotationAngle != 0)
			{
				float step = gear.m_fRotationRate / Math.AbsFloat(gear.m_fRotationAngle) * timeSlice;
				m_aShownGear[i] = Math.Clamp(target, m_aShownGear[i] - step, m_aShownGear[i] + step);
			}
			else
			{
				m_aShownGear[i] = target;
			}
			WriteGearSignal(gear, m_aShownGear[i]);
		}
	}

	//! When this machine starts or stops simulating the aircraft (ownership passes to or from a pilot's machine), the
	//! gear carries on from where it was shown, not from a stale copy (it went down and up again on the hand-over)
	protected int m_iWasOwner = -1;
	protected void HandOverGear(bool isOwner)
	{
		int now = 0;
		if (isOwner)
			now = 1;
		if (now == m_iWasOwner)
			return;
		bool first = m_iWasOwner < 0;
		m_iWasOwner = now;
		if (first || !m_Gear || !m_fGearStates)
			return;
		int n = Math.Min(m_Gear.Count(), m_fGearStates.Count());
		if (isOwner)
		{
			for (int i = 0; i < n && i < m_aShownGear.Count(); i++)
				m_fGearStates[i] = m_aShownGear[i];
		}
		else
		{
			m_aShownGear.Clear();
			for (int k = 0; k < n; k++)
				m_aShownGear.Insert(m_fGearStates[k]);
		}
	}

	//! Control surfaces on a machine that does not simulate the aircraft, while its physics sleeps: the shared angles,
	//! followed as the simulation step follows them (same order of surfaces), and their signals
	protected void FollowSharedSurfaces(float timeSlice)
	{
		ADM_AirplaneInput input = m_AirplaneController.GetAirplaneInput();
		int surfaceIndex = 0;
		foreach (ADM_Wing wing : m_Wings)
		{
			foreach (ADM_WingSection section : wing.m_Sections)
			{
				if (!section.m_ControlSurfaces)
					continue;
				foreach (ADM_ControlSurface controlSurface : section.m_ControlSurfaces)
				{
					float shared;
					if (input.GetSharedSurfaceAngle(surfaceIndex, shared))
						controlSurface.m_fCurAngle += (shared - controlSurface.m_fCurAngle) * (1 - 1 / (1 + timeSlice / SHARED_SURFACE_FADE));
					surfaceIndex++;
					if (m_SignalsManager && controlSurface.m_bWritesSignal)
					{
						if (controlSurface.m_iSignalIndex == -1)
							controlSurface.m_iSignalIndex = m_SignalsManager.AddOrFindSignal(controlSurface.m_sSignal);
						m_SignalsManager.SetSignalValue(controlSurface.m_iSignalIndex, controlSurface.GetAngle());
					}
				}
			}
		}
	}

	protected void WriteGearSignal(ADM_LandingGear gear, float state)
	{
		if (!m_SignalsManager)
			return;
		if (gear.m_iSignalIndex == -1)
			gear.m_iSignalIndex = m_SignalsManager.AddOrFindSignal(gear.m_sSignal);
		m_SignalsManager.SetSignalValue(gear.m_iSignalIndex, (1 - state) * gear.m_fRotationAngle);
	}

	//------------------------------------------------------------------------------------------------
	ref array<ref Shape> debugShapes = {};
	ref array<ref DebugTextWorldSpace> debugText = {};
	//! What the parts of one step hand on to each other
	protected ref R3D_FlightStep m_Step = new R3D_FlightStep();

	void Simulate(float timeSlice)
	{
		R3D_FlightStep f = m_Step;
		IEntity owner = GetOwner();
		if (!owner) return;

		Physics physics = owner.GetPhysics();
		m_fGustSigma = 0;	// set again below, by this step's gusts
		if (!physics || !m_AirplaneController || !m_AirplaneController.GetAirplaneInput() || !physics.IsActive())
			return;
		
		if (m_bIsDestroyed)
			return;

		// Only the machine that simulates the aircraft (its owner) pushes it and moves its controls. Elsewhere it is
		// drawn from that machine's updates (R3D_NwkPlaneMovementComponent): forces pushed here fought those updates and
		// shook it, and controls moved from this machine's own (empty) inputs went wherever those took them.
		// There the control surfaces follow the angles the owner shares (ADM_AirplaneInput), and the gear its replicated
		// deployed state. Every machine animates them itself from that, with signals of its own: networked signals
		// fought each machine's own values (the server's copy arriving a moment late kept pulling them back).
		f.m_bSimulates = !m_RplComponent || m_RplComponent.IsOwner();
		// Light copy: a machine that neither simulates the aircraft, nor is its authority (the server deals the overstress
		// damage from the load factor), nor has its own player aboard (the g and stall signals in the cockpit), nor shows
		// the debug forces. There only the surfaces, their signals and the stall margin are kept: no lift and drag curves.
		f.m_bLight = !f.m_bSimulates && !IsAeroNeededHere(owner);
		f.m_Input = m_AirplaneController.GetAirplaneInput();
		f.m_iSurfaceIndex = 0;

		//#ifdef WORKBENCH
		m_vDebugForcePos.Clear();
		m_vDebugForces.Clear();
		m_iDebugForceColor.Clear();
		debugShapes.Clear();
		debugText.Clear();
		//#endif
		f.m_bShowDebug = DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWPLANEDEBUG);
		// -r3dKeepForces: every aircraft it simulates (not remote proxies) fills the lists from its first step (a test reading one step's forces at once)
		if (s_iKeepForcesCli == 0)
		{
			s_iKeepForcesCli = 1;
			if (R3D_TestSwitch.IsOn("r3dKeepForces"))
				s_iKeepForcesCli = 2;
		}
		f.m_bKeepForces = m_bKeepForces || f.m_bShowDebug || s_iKeepForcesCli == 2;
		f.m_vAeroSum = vector.Zero;	// every aerodynamic force of this step (for the load factor)
		
		f.m_vCom = owner.CoordToParent(physics.GetCenterOfMass());
		f.m_vCoa = owner.CoordToParent(m_vAerodynamicCenter + m_vAerodynamicCenterOffset);
		// where the forces are applied: the same model points carried by the physics body's own transform
		// The body's direct world transform has its origin at the centre of mass, not the model origin (measured on the
		// checked in the game: direct world origin = CoordToParent(GetCenterOfMass())), so model points are taken relative to it first.
		// Without that every force moved with the centre of mass and the moment arms were the model origin's.
		f.m_vBodyCom = physics.GetCenterOfMass();
		f.m_vCoaApply = f.m_vCoa;
		if (m_bForcesAtBody)
		{
			physics.GetDirectWorldTransform(f.m_vBodyMat);
			f.m_vCoaApply = (m_vAerodynamicCenter + m_vAerodynamicCenterOffset - f.m_vBodyCom).Multiply4(f.m_vBodyMat);
		}
		
		f.m_vWind = GetWindVector();
		f.m_vAbsoluteVelocity = physics.GetVelocity();
		// turbulence: the gusts are air moving, the flow here is the aircraft's velocity plus this wind term (minus the air's)
		// (where the aircraft is not simulated, as on the server for a player-flown one, its load factor has no gusts in it)
		m_fGustRoll = 0;
		if (m_fTurbulence > 0 && f.m_bSimulates)
			f.m_vWind = f.m_vWind - Turbulence(owner, f.m_vAbsoluteVelocity + f.m_vWind, timeSlice);
		else if (m_fTurbulence > 0)
		{
			m_vGust = vector.Zero;	// starts calm when it simulates again
			m_fGustP = 0;
			m_fGustSigma = 0;
		}
		f.m_vFlowVelocity = f.m_vAbsoluteVelocity + f.m_vWind;
		f.m_vFlowVelocityLocal = owner.VectorToLocal(f.m_vFlowVelocity);
		
		float altitude = GetAltitude();
		f.m_fDensity = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.Density); // [kg/m^3]
		f.m_fDynamicPressure = 1/2 * f.m_fDensity * f.m_vFlowVelocity.LengthSq(); // [Pa]

		// stall margin: angle of attack left before the nearest lifting section (not a fin) stalls; above 20 m/s only
		f.m_fStallMargin = 30;
		f.m_iStallSection = -1;
		f.m_bFlying = f.m_vFlowVelocity.LengthSq() > 400;
		// the main wing's pitch-up stall only: wings of at least 3/4 of the largest wing's area, positive side. The
		// tailplane and a negative angle of attack (pushing over) are left out: easing the nose down does not help them.
		f.m_fWingStallMargin = 30;
		f.m_fMarginLeft = 30;
		f.m_fMarginRight = 30;
		f.m_fMainArea = 0;
		foreach (ADM_Wing w : m_Wings)
			f.m_fMainArea = Math.Max(f.m_fMainArea, w.GetSurfaceArea());
		BeginPitchStep(f.m_fMainArea, f.m_vFlowVelocityLocal[2] > 5);
		m_iWingGroundOf = -1;

		float speedOfSound = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.SpeedOfSound);
		f.m_fMachSqr = f.m_vFlowVelocity.LengthSq() / speedOfSound / speedOfSound;
		WorkOutSlipstream(owner, physics, f, timeSlice);
		PropellerTurn(owner, physics, f, timeSlice);
		// ground effect: the surface below, looked up once per step
		f.m_fGroundY = -10000;
		if (m_fGroundEffect > 0 && !f.m_bLight)
		{
			vector at = owner.GetOrigin();
			f.m_fGroundY = owner.GetWorld().GetSurfaceY(at[0], at[2]);
			if (owner.GetWorld().IsOcean())
				f.m_fGroundY = Math.Max(f.m_fGroundY, owner.GetWorld().GetOceanBaseHeight());
		}
		// lift lost to damage: also on the server for a player-flown aircraft, which works out the load factor there
		if (!f.m_bLight)
			UpdateWingLift();
		if (f.m_bSimulates && f.m_vAbsoluteVelocity.LengthSq() > 1)
			ApplyLoadAndDamage(owner, f.m_vFlowVelocity, f.m_fDynamicPressure, f.m_vCom, timeSlice);
		if (f.m_bSimulates)
			ApplyLoadBalance(owner, physics, f.m_vCom, timeSlice);
		for (int i = 0; i < m_Wings.Count(); i++)
		{
			float aspectRatio = m_Wings[i].GetAspectRatio();	
			for (int j = 0; j < m_Wings[i].m_Sections.Count(); j++)
			{
				ADM_WingSection curSection = m_Wings[i].m_Sections[j];
				
				SectionForces(owner, physics, f, i, j, curSection, aspectRatio, timeSlice);
			}
		}

		if (m_bKeepLiftPressure)
			EndLiftPressure();
		m_fStallMargin = f.m_fStallMargin;
		m_iStallSection = f.m_iStallSection;
		m_fWingStallMargin = f.m_fWingStallMargin;
		m_fRollStallCost = Math.AbsFloat(f.m_fMarginLeft - f.m_fMarginRight);
		if (m_SignalsManager && m_iStallMarginSignal != -1)
		{
			m_SignalsManager.SetSignalValue(m_iStallMarginSignal, Math.Clamp(f.m_fStallMargin, -30, 30));
			m_SignalsManager.SetSignalValue(m_iStallWarningSignal, f.m_bFlying && f.m_fStallMargin < m_fStallWarnMargin);
		}

		// Fuselage drag (not on a light copy: nothing there reads it)
		if (!f.m_bLight)
			FuselageDrag(owner, physics, f, timeSlice);

		GearStep(owner, physics, f, timeSlice);
		// load factor: every aerodynamic force of this step along the up axis, over the weight
		float weight = physics.GetMass() * 9.81;
		if (f.m_bLight)
			m_fLoadFactor = 1;
		else if (weight > 0)
		{
			m_fLoadFactor = vector.Dot(f.m_vAeroSum, owner.GetTransformAxis(1)) / weight;
			SideLoads(weight, timeSlice);
		}

		if (f.m_bSimulates)
		{
			foreach (ADM_EngineComponent engine : m_AirplaneController.GetEngines())
				engine.Simulate(owner, timeSlice);	// thrust only
		}
		
		ShowThrust(owner, physics, f, timeSlice);
	}

	//! How hard each propeller blows on the wing behind it
	protected void WorkOutSlipstream(IEntity owner, Physics physics, R3D_FlightStep f, float timeSlice)
	{
		// propeller slipstream: each engine's extra pressure, by engine index, faded in with the airspeed
		float slipFade = Math.Clamp((f.m_vFlowVelocity.Length() - 10) / 20, 0, 1) * m_fSlipstreamFactor;
		f.m_mSlipPressure = null;
		if (slipFade > 0 && m_AirplaneController)
		{
			foreach (ADM_EngineComponent slipEngine : m_AirplaneController.GetEngines())
			{
				float sp = slipEngine.GetSlipstreamPressure();
				if (sp > 0)
				{
					if (!f.m_mSlipPressure)
						f.m_mSlipPressure = new map<int, float>();
					f.m_mSlipPressure.Set(slipEngine.GetIndex(), sp * slipFade);
				}
			}
		}
	}

	//! The propellers' turning effects (engines with m_ePropRotation): all of them added up and applied as one torque, and
	//! the swirl for the fin
	protected void PropellerTurn(IEntity owner, Physics physics, R3D_FlightStep f, float timeSlice)
	{
		f.m_fSwirl = 0;
		if (f.m_bLight || !m_AirplaneController || m_fPropTurnScale <= 0)
			return;
		float rollRight, pitchUp, yawRight, swirl;
		int propellers;
		foreach (ADM_EngineComponent engine : m_AirplaneController.GetEngines())
		{
			if (!engine.HasPropTurn())
				continue;
			propellers++;	// (a stopped one counts for the mean swirl)
			float roll, pitch, yaw, oneSwirl;
			engine.GetPropTurn(f.m_vFlowVelocityLocal, f.m_fDensity, roll, pitch, yaw, oneSwirl);
			rollRight += roll * m_fPropTurnScale;
			pitchUp += pitch * m_fPropTurnScale;
			yawRight += yaw * m_fPropTurnScale;
			swirl += oneSwirl * m_fPropTurnScale;
		}
		if (propellers == 0)
			return;
		// faded in with the airspeed like the slipstream over the wing
		f.m_fSwirl = swirl / propellers * Math.Clamp((f.m_vFlowVelocity.Length() - 10) / 20, 0, 1);
		if (!f.m_bSimulates || (rollRight == 0 && pitchUp == 0 && yawRight == 0))
			return;
		// a pure torque: pushes 1 m from the centre of mass, and the same back at it
		vector right = owner.GetTransformAxis(0);
		vector up = owner.GetTransformAxis(1);
		vector forward = owner.GetTransformAxis(2);
		vector atNose = right * yawRight + up * pitchUp;
		vector atRight = up * -rollRight;
		m_vPitchTorqueNow += forward * atNose + right * atRight;
		physics.ApplyImpulseAt(f.m_vCom + forward, atNose * timeSlice);
		physics.ApplyImpulseAt(f.m_vCom + right, atRight * timeSlice);
		physics.ApplyImpulseAt(f.m_vCom, (atNose + atRight) * -timeSlice);
	}

	//! One wing section: its flow, angle of attack, lift and drag
	protected void SectionForces(IEntity owner, Physics physics, R3D_FlightStep f, int i, int j, ADM_WingSection curSection, float aspectRatio, float timeSlice)
	{
		float surfaceArea = curSection.m_fSurfaceArea;
		vector vSpan = owner.VectorToParent(curSection.m_vSpan);
		vector aerocenter = owner.CoordToParent(curSection.m_vAerodynamicCenter);
		// the airflow at the point the section's forces act on: the body's, when the forces are placed there
		vector flowAt = aerocenter;
		if (m_bForcesAtBody)
			flowAt = (curSection.m_vAerodynamicCenter - f.m_vBodyCom).Multiply4(f.m_vBodyMat);
		vector sectionFlowVelocity = physics.GetVelocityAt(flowAt) + f.m_vWind;
		// the rolling gust: air rising on one wing and sinking on the other
		if (m_fGustRoll != 0)
			sectionFlowVelocity = sectionFlowVelocity - owner.GetTransformAxis(1) * (m_fGustRoll * curSection.m_vAerodynamicCenter[0]);
		// the propellers' swirl: air moving sideways over the fin
		if (f.m_fSwirl != 0 && curSection.m_fSwirlShare != 0)
			sectionFlowVelocity = sectionFlowVelocity - owner.GetTransformAxis(0) * (f.m_fSwirl * curSection.m_fSwirlShare);
		vector sectionFlowVelocityLocal = owner.VectorToLocal(sectionFlowVelocity);
		float sectionDynamicPressure = 1/2 * f.m_fDensity * sectionFlowVelocity.LengthSq(); // [Pa]
		// the blown share of the span feels the slipstream's pressure too, and with m_bSlipstreamFlow its turn of the flow
		if (f.m_mSlipPressure && curSection.m_iSlipstreamEngine != 0 && curSection.m_fSlipstreamShare > 0)
		{
			sectionDynamicPressure += curSection.m_fSlipstreamShare * f.m_mSlipPressure.Get(curSection.m_iSlipstreamEngine);
			if (m_bSlipstreamFlow)
				BlowFlow(owner, curSection.m_fSlipstreamShare, f.m_mSlipPressure.Get(curSection.m_iSlipstreamEngine), f.m_fDensity, sectionFlowVelocity, sectionFlowVelocityLocal);
		}
				
		vector dragDir = sectionFlowVelocity.Normalized();
		vector liftDir = dragDir * vSpan;
				
		// the section's own angle of attack: the body's plus its incidence (twist)
		float angleOfAttack;
		if (m_bSectionAoA && curSection.m_bFlowNormal)
			angleOfAttack = Math.Atan2(-vector.Dot(sectionFlowVelocityLocal, curSection.m_vFlowNormal), sectionFlowVelocityLocal[2])*Math.RAD2DEG + curSection.GetIncidence();
		else
			angleOfAttack = Math.Atan2(-sectionFlowVelocityLocal[1], sectionFlowVelocityLocal[2])*Math.RAD2DEG + curSection.GetIncidence();
		if (m_fDownwash > 0)
			angleOfAttack -= DownwashDeg(i, curSection);

		float CL = 0;
		float CD = 0;
		MoveSurfaces(owner, physics, f, curSection, angleOfAttack, CL, CD, timeSlice);
		if (m_fStallLag > 0)
			curSection.UpdateSeparation(angleOfAttack, sectionFlowVelocity.Length(), timeSlice, m_fStallLag);
		NoteStall(owner, physics, f, i, j, curSection, angleOfAttack, timeSlice);
		if (m_bKeepLiftPressure && IsMainLevel(i, curSection))
			NoteLiftPressure(curSection, angleOfAttack, CL, sectionDynamicPressure, aspectRatio);
		if (f.m_bLight)
			return;

		//float dist = (angleOfAttack + 90) / 180;
		// the section's own lift and what its surfaces add (a flap's lift, per unit of section area) are both 2D
		// coefficients, so both take the finite-wing factor
		CL = (CL + curSection.LiftWithLag(angleOfAttack, m_fStallLag)) * (aspectRatio / (aspectRatio + 2));
		CD += LegacyCurve.Curve(ECurveType.CurveProperty2D, angleOfAttack, curSection.m_vDragCurve)[1];
				
		// Prandtl-Glauert compressibility factor (machSqr: once per step, above)
				
		// at mach 0.3 (sqrt = 0.0625) compressibility effects are greater than 5% error, in the transonic-supersonic M > 0.75 (sqrt = 0.5625) regime this correction is not valid
		// above mach 0.75 held at its 0.75 value: it used to switch off there, a 34% lift drop from one step to the next
		if (m_bMachLift)
			CL = MachLift(CL, m_Wings[i].GetWholeAspectRatio(), aspectRatio, f.m_fMachSqr, curSection);
		else if (f.m_fMachSqr > 0.0625)
			CL = CL / Math.Sqrt(1 - Math.Min(f.m_fMachSqr, 0.5625));

		// ground effect (level sections): the ground weakens the wingtip vortices. The share of the induced drag
		// left at height h with wingspan b is (16 h/b)^2 / (1 + (16 h/b)^2), and the wing lifts as one of that
		// much higher aspect ratio
		NearGround(owner, physics, f, i, curSection, aerocenter, CL, CD, timeSlice);
		if (m_aWingLift)
			CL *= m_aWingLift[i];
		if (m_bPerWingOn && !f.m_bLight && IsMainLevel(i, curSection))
			AddRootBend(curSection, sectionDynamicPressure * CL * surfaceArea * vector.Dot(liftDir, owner.GetTransformAxis(1)), surfaceArea);
		if ((m_fDownwash > 0 || m_fWingPitchMoment != 0 || m_fFlapPitchMoment != 0) && !f.m_bLight)
			SectionPitch(owner, physics, f.m_vCom, i, curSection, CL, sectionDynamicPressure, f.m_bSimulates && f.m_vAbsoluteVelocity.LengthSq() > 1, timeSlice);

		vector vLift = liftDir * sectionDynamicPressure * CL * surfaceArea; // [N]
		vector vDrag = -dragDir * (sectionDynamicPressure * CD * surfaceArea); // [N]
				
		if (f.m_bSimulates && f.m_vAbsoluteVelocity.LengthSq() > 1)
		{
			physics.ApplyImpulseAt(flowAt, (vLift + vDrag) * timeSlice);
		}
				
		//#ifdef WORKBENCH
		f.m_vAeroSum += vLift;
		f.m_vAeroSum += vDrag;
		if (f.m_bKeepForces)
		{
			KeepForce(aerocenter, vLift, Color.GREEN);
			KeepForce(aerocenter, vDrag, Color.RED);
		}
				
		ShowSection(owner, physics, f, aerocenter, vSpan, dragDir, liftDir, sectionFlowVelocity, timeSlice);
		//#endif
	}

	//! The section's control surfaces: moved here, or shown as the machine flying it has them; what they add to the lift and drag
	protected void MoveSurfaces(IEntity owner, Physics physics, R3D_FlightStep f, ADM_WingSection curSection, inout float angleOfAttack, inout float CL, inout float CD, float timeSlice)
	{
		if (curSection.m_ControlSurfaces && curSection.m_ControlSurfaces.Count() > 0)
		{
			foreach(ADM_ControlSurface controlSurface: curSection.m_ControlSurfaces)
			{
				float deflectionAngle = controlSurface.GetAngle();
				if (f.m_bSimulates)
				{
					float trimModifier = f.m_Input.GetTrimModifier();
					controlSurface.Update(timeSlice, f.m_Input.GetInput(controlSurface.m_Type), trimModifier > 0, m_AirplaneController.m_fTrimVelocityAdjustment);
				}
				else
				{
					float shared;
					if (f.m_Input.GetSharedSurfaceAngle(f.m_iSurfaceIndex, shared))
						controlSurface.m_fCurAngle += (shared - controlSurface.m_fCurAngle) * (1 - 1 / (1 + timeSlice / SHARED_SURFACE_FADE));
				}
				f.m_iSurfaceIndex++;

				// Control surfaces effect to wing section
				angleOfAttack += controlSurface.GetDeltaAoA(curSection, deflectionAngle, angleOfAttack);
				CL += controlSurface.GetDeltaCL(curSection, deflectionAngle, angleOfAttack);
				CD += controlSurface.GetDeltaCD(curSection, deflectionAngle, angleOfAttack);
						
				if (m_SignalsManager && controlSurface.m_bWritesSignal)
				{
					if (controlSurface.m_iSignalIndex == -1)
						controlSurface.m_iSignalIndex = m_SignalsManager.AddOrFindSignal(controlSurface.m_sSignal);
					m_SignalsManager.SetSignalValue(controlSurface.m_iSignalIndex, deflectionAngle);
				}
			}
		}
	}

	//! How far this section is from its stall
	protected void NoteStall(IEntity owner, Physics physics, R3D_FlightStep f, int i, int j, ADM_WingSection curSection, float angleOfAttack, float timeSlice)
	{
		if (f.m_bFlying && Math.AbsFloat(curSection.m_vSpan[1]) < 0.7 * curSection.m_vSpan.Length())
		{
			curSection.FindStallAngles();
			// still separated (stall lag): the warning stays on until the flow has come back
			float margin = Math.Min(curSection.m_fStallAoA - angleOfAttack, angleOfAttack - curSection.m_fStallAoANeg) - 10 * curSection.m_fSeparation;
			if (margin < f.m_fStallMargin)
			{
				f.m_fStallMargin = margin;
				f.m_iStallSection = i * 100 + j;
			}
			// 3/4, not 1/2: a transport's tailplane can be more than half of one wing half (42 and 76 m2)
		if (m_Wings[i].GetSurfaceArea() >= 0.75 * f.m_fMainArea)
			{
				// still separated on the pitch-up side (stall lag): no pulling again until the flow is back
				float wingMargin = curSection.m_fStallAoA - angleOfAttack;
				if (angleOfAttack > 0)
					wingMargin -= 10 * curSection.m_fSeparation;
				f.m_fWingStallMargin = Math.Min(f.m_fWingStallMargin, wingMargin);
				if (curSection.m_vAerodynamicCenter[0] < 0)
					f.m_fMarginLeft = Math.Min(f.m_fMarginLeft, wingMargin);
				else
					f.m_fMarginRight = Math.Min(f.m_fMarginRight, wingMargin);
			}
		}
	}

	//! Induced drag, and what the ground below takes off it and adds to the lift
	protected void NearGround(IEntity owner, Physics physics, R3D_FlightStep f, int i, ADM_WingSection curSection, vector aerocenter, inout float CL, inout float CD, float timeSlice)
	{
		if ((m_fGroundEffect > 0 || m_fInducedDrag > 0) && Math.AbsFloat(curSection.m_vSpan[1]) < 0.7 * curSection.m_vSpan.Length())
		{
			float ar = m_Wings[i].GetWholeAspectRatio();
			float induced = CL * CL / (Math.PI * ar * 0.8);
			float left = 1;
			float spanB = m_Wings[i].GetWingspan();
			float heightH = Math.Max(aerocenter[1] - f.m_fGroundY, 0.5);
			// per wing: the ground under the wing's centre each step, under each section once that is within 1.5 spans
			// (a wing over a cliff edge with the fuselage over the drop)
			if (m_bWingGround)
			{
				if (m_iWingGroundOf != i)
				{
					m_iWingGroundOf = i;
					vector wc = owner.CoordToParent(m_Wings[i].GetAerodynamicCenter());
					m_fWingGroundH = wc[1] - SurfaceUnder(owner, wc);
				}
				if (m_fWingGroundH < spanB * 1.5)
					heightH = Math.Max(aerocenter[1] - SurfaceUnder(owner, aerocenter), 0.5);
			}
			if (m_fGroundEffect > 0 && heightH < spanB)
			{
				float hb = 16 * heightH / spanB;
				left = Math.Max(1 - m_fGroundEffect / (1 + hb * hb), 0.05);
			}
			float groundLift = (ar + 2) / (ar + 2 * left);
			if (m_fInducedDrag > 0)
			{
				// from the lift it really makes: more near the ground, less on a damaged wing
				float made = groundLift;
				if (m_aWingLift)
					made *= m_aWingLift[i];
				CD += induced * made * made * m_fInducedDrag * left;
			}
			else
				CD = Math.Max(CD - (1 - left) * induced, CD * 0.4);
			CL *= groundLift;
		}
	}

	//! Debug arrows of one section
	protected void ShowSection(IEntity owner, Physics physics, R3D_FlightStep f, vector aerocenter, vector vSpan, vector dragDir, vector liftDir, vector sectionFlowVelocity, float timeSlice)
	{
		if (f.m_bShowDebug)
		{
			debugShapes.Insert(Shape.CreateArrow(aerocenter, aerocenter + vSpan*3, 0.1, Color.BLACK, ShapeFlags.NOZBUFFER));
			debugShapes.Insert(Shape.CreateArrow(aerocenter, aerocenter - dragDir*3, 0.1, Color.RED, ShapeFlags.NOZBUFFER));
			debugShapes.Insert(Shape.CreateArrow(aerocenter, aerocenter + liftDir*3, 0.1, Color.GREEN, ShapeFlags.NOZBUFFER));
			debugShapes.Insert(Shape.CreateArrow(aerocenter, aerocenter - sectionFlowVelocity, 0.1, Color.BLUE, ShapeFlags.NOZBUFFER));
					
			debugText.Insert(DebugTextWorldSpace.Create(GetGame().GetWorld(), "wing", DebugTextFlags.CENTER | DebugTextFlags.FACE_CAMERA, aerocenter[0], aerocenter[1], aerocenter[2]));
		}
	}

	//! Drag of the fuselage: along it, from the side and from below
	protected void FuselageDrag(IEntity owner, Physics physics, R3D_FlightStep f, float timeSlice)
	{
		// against the motion along the fuselage, either way (it used to push backward always, speeding up a backward
		// roll), and the sideslip measured from the fuselage axis the flow comes along, so it does not flip from +180 to
		// -180 degrees moving backward
		float axialSign = 1;
		if (f.m_vFlowVelocityLocal[2] < 0)
			axialSign = -1;
		float sideSlipAngle = Math.Atan2(-f.m_vFlowVelocityLocal[0], Math.AbsFloat(f.m_vFlowVelocityLocal[2]))*Math.RAD2DEG;	// [deg], -90 .. 90
		// from the flow along the fuselage only (not the whole airspeed: a pure sideways slide has no axial drag)
		float axialShare = 0;
		if (f.m_vFlowVelocity.LengthSq() > 0.01)
			axialShare = f.m_vFlowVelocityLocal[2] * f.m_vFlowVelocityLocal[2] / f.m_vFlowVelocity.LengthSq();
		vector vLongitudinalDrag = f.m_fDynamicPressure * axialShare * m_fFrontalDragArea * m_fFrontalDragCoefficient * axialSign * -owner.VectorToParent(vector.Forward);
		if (m_fMachDragRise > 0 && m_fCriticalMach < 1.05)
		{
			float rise = Math.Clamp((Math.Sqrt(f.m_fMachSqr) - m_fCriticalMach) / (1.05 - m_fCriticalMach), 0, 1);
			vLongitudinalDrag = vLongitudinalDrag * (1 + m_fMachDragRise * rise * rise * (3 - 2 * rise));
		}
		// per degree of sideslip as before for a small slip (sin x ~ x), rounded off for a large one: linear in degrees, a
		// 90 degree slide pushed ninety times as hard as one degree (now 57)
		float slipShape = Math.Sin(sideSlipAngle * Math.DEG2RAD) * Math.RAD2DEG;
		vector vSideslipDrag = f.m_fDynamicPressure * m_fSideDragArea * m_fSideDragCoefficient * slipShape * owner.VectorToParent(vector.Right);
		vector vVerticalDrag;
		if (m_fVerticalDrag > 0)
			vVerticalDrag = owner.VectorToParent(vector.Up) * (-0.5 * f.m_fDensity * f.m_vFlowVelocityLocal[1] * Math.AbsFloat(f.m_vFlowVelocityLocal[1]) * m_fVerticalDrag);
		
		if (f.m_bSimulates && f.m_vAbsoluteVelocity.LengthSq() > 1)
		{
			physics.ApplyImpulseAt(f.m_vCoaApply, (vLongitudinalDrag + vSideslipDrag + vVerticalDrag) * timeSlice);
		}
		
		//#ifdef WORKBENCH
		f.m_vAeroSum += vLongitudinalDrag;
		f.m_vAeroSum += vSideslipDrag;
		f.m_vAeroSum += vVerticalDrag;
		if (f.m_bKeepForces)
		{
			KeepForce(f.m_vCoa, vLongitudinalDrag, Color.ORANGE);
			KeepForce(f.m_vCoa, vSideslipDrag, Color.ORANGE);
			if (m_fVerticalDrag > 0)
				KeepForce(f.m_vCoa, vVerticalDrag, Color.ORANGE);
		}
		//#endif
	}

	//! The landing gear: its drag, its wheels, and its way up or down
	protected void GearStep(IEntity owner, Physics physics, R3D_FlightStep f, float timeSlice)
	{
		int i = 0;
		foreach (ADM_LandingGear gear: m_Gear)
		{
			// the machine simulating the aircraft moves the replicated gear; elsewhere the gear shown follows its own copy
			// (UpdateShownGear, every frame, physics awake or not)
			float fState = m_fGearStates[i];
			if (!f.m_bSimulates)
				fState = ShownGear(i);
			if (fState > 0 && !f.m_bLight)
			{
				vector gearMat[4];
				gear.m_vPosition.GetWorldTransform(gearMat);
				
				// against the airflow at the gear itself (a sideslip or a steep descent turns the drag with it), at that
				// flow's own dynamic pressure
				vector gearFlow = physics.GetVelocityAt(gearMat[3]) + f.m_vWind;
				float fDrag = 0.5 * f.m_fDensity * gearFlow.LengthSq() * gear.m_fDragArea * gear.m_fDragCoefficient * fState;
				vector vDrag = -gearFlow.Normalized() * fDrag;
				
				if (f.m_bSimulates && f.m_vAbsoluteVelocity.LengthSq() > 1)
				{
					physics.ApplyImpulseAt(gearMat[3], vDrag * timeSlice);
				}
				
				//#ifdef WORKBENCH
				f.m_vAeroSum += vDrag;
				if (f.m_bKeepForces)
					KeepForce(gearMat[3], vDrag, Color.RED);
				//#endif
			}
			
			if (f.m_bSimulates)
				WriteGearSignal(gear, fState);

			UpdateGearWheels(owner, gear, fState);
			
			if (f.m_bSimulates && m_bGearDeployed[i] && m_fGearStates[i] < 1 && !(gear.m_fRotationRate <= 0 || gear.m_fRotationAngle == 0))
			{
				m_fGearStates[i] = Math.Clamp(m_fGearStates[i] + gear.m_fRotationRate/Math.AbsFloat(gear.m_fRotationAngle) * timeSlice, 0, 1);
			}
			
			if (f.m_bSimulates && !m_bGearDeployed[i] && m_fGearStates[i] > 0 && !(gear.m_fRotationRate <= 0 || gear.m_fRotationAngle == 0))
			{
				m_fGearStates[i] = Math.Clamp(m_fGearStates[i] - gear.m_fRotationRate/Math.AbsFloat(gear.m_fRotationAngle) * timeSlice, 0, 1);
			}
			
			i++;
		}
	}

	//! Thrust lever signals
	protected void ShowThrust(IEntity owner, Physics physics, R3D_FlightStep f, float timeSlice)
	{
		if (m_SignalsManager)
		{
			// elsewhere the lever is the pilot's shared one (5 updates a second at most), followed smoothly
			float thrustInput = m_AirplaneController.GetAirplaneInput().GetInput(ADM_InputType.Thrust);
			if (f.m_bSimulates)
				m_fShownThrust = thrustInput;
			else
				m_fShownThrust += (thrustInput - m_fShownThrust) * (1 - 1 / (1 + timeSlice / SHARED_SURFACE_FADE));
			thrustInput = m_fShownThrust;
			m_SignalsManager.SetSignalValue(m_iRPMSignal, thrustInput);
			m_SignalsManager.SetSignalValue(m_iThrustLeverSignal, (thrustInput + 1) * 0.5);
		}		
	}

	
	//------------------------------------------------------------------------------------------------
	protected void KeepForce(vector pos, vector force, int color)
	{
		m_vDebugForcePos.Insert(pos);
		m_vDebugForces.Insert(force);
		m_iDebugForceColor.Insert(color);
	}

	//------------------------------------------------------------------------------------------------
	//! Share of each wing's lift left after damage
	//! Main wing section: its lift's bending about the wing root (the centreline), N m
	protected void AddRootBend(ADM_WingSection s, float upLift, float area)
	{
		float x = s.m_vAerodynamicCenter[0];
		int side = 0;
		if (x > 0)
			side = 1;
		m_fBendStep[side] = m_fBendStep[side] + upLift * Math.AbsFloat(x);
		m_fBendAreaX += area * Math.AbsFloat(x);
		m_fBendArea += area;
	}

	//! End of a step: the load factor each wing root carries. Even wings: the aircraft's; one wing lifting more (rolling
	//! while pulling, a damaged other wing): that wing's share above the mean, over the bending one wing carries at 1 g
	//! (half the weight at the area centre of one wing)
	protected void SideLoads(float weight, float dt)
	{
		float m1 = 0;
		if (m_fBendArea > 0)
			m1 = 0.5 * weight * m_fBendAreaX / m_fBendArea;
		float mean = (m_fBendStep[0] + m_fBendStep[1]) / 2;
		for (int s = 0; s < 2; s++)
		{
			float n = m_fLoadFactor;
			if (m1 > 0)
				n = m_fLoadFactor + (m_fBendStep[s] - mean) / m1;
			m_fSideLoad[s] = n;
			if (n >= m_fUltPos || n <= m_fUltNeg)
				m_fUltRun[s] = m_fUltRun[s] + dt;
			else
				m_fUltRun[s] = 0;
			m_fUltRunMax[s] = Math.Max(m_fUltRunMax[s], m_fUltRun[s]);
			m_bUltStep[s] = true;
			m_fBendStep[s] = 0;
		}
		m_fBendAreaX = 0;
		m_fBendArea = 0;
		if (m_bKeepLoadSteps && m_aLoadSteps.Count() < LOAD_STEPS_KEPT)
		{
			m_aLoadSteps.Insert(m_fLoadFactor);
			m_aLoadSteps.Insert(m_fSideLoad[0]);
			m_aLoadSteps.Insert(m_fSideLoad[1]);
			m_aLoadSteps.Insert(dt);
		}
	}

	//! Load factor the wing on one side (0: -x, 1: +x) carries, g: highest and lowest of the steps since the last call,
	//! unsmoothed. False when no step has run since
	bool TakeSideLoadRange(int side, out float minLoad, out float maxLoad)
	{
		if (m_fSideMax[side] < m_fSideMin[side])
			return false;
		minLoad = m_fSideMin[side];
		maxLoad = m_fSideMax[side];
		m_fSideMax[side] = -1000;
		m_fSideMin[side] = 1000;
		return true;
	}

	//! Main wing on one side: 0 the wing at -x, 1 at +x, -1 neither (tail, or a wing across the centreline)
	protected int WingSide(int w)
	{
		if (m_Wings[w].GetSurfaceArea() < 0.75 * m_fMainAreaNow)
			return -1;
		float x = m_Wings[w].GetAerodynamicCenter()[0];
		if (x < -0.5)
			return 0;
		if (x > 0.5)
			return 1;
		return -1;
	}

	//! A point (model space) on a main wing: within a section's chord and span strip, 1 m above or below it, and beyond
	//! rootX of the centreline. For telling wing hits from engine, tail and gear hits
	bool IsOnMainWing(vector local, float rootX)
	{
		if (Math.AbsFloat(local[0]) <= rootX || !m_Wings)
			return false;
		foreach (int w, ADM_Wing wing : m_Wings)
		{
			if (WingSide(w) < 0 || !wing.m_Sections)
				continue;
			int n = wing.m_Sections.Count();
			foreach (int k, ADM_WingSection s : wing.m_Sections)
			{
				vector ac = s.m_vAerodynamicCenter;
				// sweep: the aerodynamic centre line's slope through this section (from its neighbours), so a point out
				// along a swept section is judged against the chord there
				int k0 = Math.Max(k - 1, 0);
				int k1 = Math.Min(k + 1, n - 1);
				vector a0 = wing.m_Sections[k0].m_vAerodynamicCenter;
				vector a1 = wing.m_Sections[k1].m_vAerodynamicCenter;
				if (Math.AbsFloat(a1[0] - a0[0]) > 0.1)
				{
					float slope = (a1[2] - a0[2]) / (a1[0] - a0[0]);
					ac[2] = ac[2] + slope * (local[0] - ac[0]);
					ac[1] = ac[1] + (a1[1] - a0[1]) / (a1[0] - a0[0]) * (local[0] - ac[0]);
				}
				// across: half the section's span either side; along: leading edge (m_ACPosition of the chord ahead) to
				// trailing edge, 0.3 m margin
				if (Math.AbsFloat(local[0] - ac[0]) > 0.5 * Math.AbsFloat(s.m_Span) + 0.3)
					continue;
				float c = Math.AbsFloat(s.m_Chord);
				float ahead = Math.Clamp(s.m_ACPosition, 0, 1) * c;
				if (local[2] > ac[2] + ahead + 0.3 || local[2] < ac[2] - (c - ahead) - 0.3)
					continue;
				if (Math.AbsFloat(local[1] - ac[1]) > 1)
					continue;
				return true;
			}
		}
		return false;
	}

	//! The main wing's area centre, model space: the area-weighted aerodynamic centres of the main wing sections (both
	//! sides), and their root-mean-square distance out from the centreline (spanX: a load spread over the span weighs
	//! like halves at +-spanX). False before the wings are known
	bool GetMainWingCentre(out vector centre, out float spanX)
	{
		if (!m_Wings)
			return false;
		float big = 0;
		foreach (ADM_Wing wing : m_Wings)
			big = Math.Max(big, wing.GetSurfaceArea());
		if (big <= 0)
			return false;
		vector sum = vector.Zero;
		float area = 0;
		float sqX = 0;
		foreach (ADM_Wing wing2 : m_Wings)
		{
			// the main wing halves: the biggest wings, out to one side (not a tailplane or fin)
			if (wing2.GetSurfaceArea() < 0.75 * big || Math.AbsFloat(wing2.GetAerodynamicCenter()[0]) < 0.5 || !wing2.m_Sections)
				continue;
			foreach (ADM_WingSection s : wing2.m_Sections)
			{
				sum += s.m_vAerodynamicCenter * s.m_fSurfaceArea;
				area += s.m_fSurfaceArea;
				sqX += s.m_vAerodynamicCenter[0] * s.m_vAerodynamicCenter[0] * s.m_fSurfaceArea;
			}
		}
		if (area <= 0)
			return false;
		centre = sum / area;
		spanX = Math.Sqrt(Math.Max(sqX / area - centre[0] * centre[0], 0));
		return true;
	}

	//! The main wing's area (both halves) and mean chord (area over span), m^2 and m. False before the wings are known
	bool GetMainWingRef(out float area, out float chord)
	{
		if (!m_Wings)
			return false;
		float big = 0;
		foreach (ADM_Wing wing : m_Wings)
			big = Math.Max(big, wing.GetSurfaceArea());
		area = 0;
		float span = 0;
		foreach (ADM_Wing wing2 : m_Wings)
		{
			if (wing2.GetSurfaceArea() < 0.75 * big || Math.AbsFloat(wing2.GetAerodynamicCenter()[0]) < 0.5)
				continue;
			area += wing2.GetSurfaceArea();
			span += wing2.GetWingspan();
		}
		if (area <= 0 || span <= 0)
			return false;
		chord = area / span;
		return true;
	}

	//! m_bWingGround: the ground (or the sea) right under a point
	protected float SurfaceUnder(IEntity owner, vector at)
	{
		BaseWorld w = owner.GetWorld();
		float y = w.GetSurfaceY(at[0], at[2]);
		if (w.IsOcean())
			y = Math.Max(y, w.GetOceanBaseHeight());
		return y;
	}

	//! m_bMachLift: the section's finite-wing lift coefficient cl at Mach^2 machSqr. The lift slope of a wing of aspect
	//! ratio wholeAr goes as 2 pi A / (2 + sqrt(A^2 beta^2 + 4)), beta = sqrt(1 - M^2): f is that over its Mach 0 value,
	//! held at Mach 0.75. The gain is full at zero lift and fades to none at the section's peak lift (ar: the factor the
	//! curve was scaled by), so the slope grows with Mach but the peak lift and its angle stay, and the curve stays smooth
	protected float MachLift(float cl, float wholeAr, float ar, float machSqr, ADM_WingSection s)
	{
		if (machSqr <= 0 || wholeAr <= 0 || ar <= 0)
			return cl;
		float b2 = 1 - Math.Min(machSqr, 0.5625);
		float f = (2 + Math.Sqrt(wholeAr * wholeAr + 4)) / (2 + Math.Sqrt(wholeAr * wholeAr * b2 + 4));
		s.FindStallAngles();
		float stallAt = s.m_fStallAoA;
		if (cl < 0)
			stallAt = s.m_fStallAoANeg;
		float peak = Math.AbsFloat(LegacyCurve.Curve(ECurveType.CurveProperty2D, stallAt, s.m_vLiftCurve)[1] * ar / (ar + 2));
		if (peak < 0.05)
			return cl;
		float w = Math.Clamp(1 - Math.AbsFloat(cl) / peak, 0, 1);
		return cl * (1 + (f - 1) * w);
	}

	protected void UpdateWingLift()
	{
		m_aWingLift = null;
		if (!m_bFrameLooked)
		{
			m_bFrameLooked = true;
			m_Frame = R3D_AircraftOverstressComponent.Cast(GetOwner().FindComponent(R3D_AircraftOverstressComponent));
		}
		m_bPerWingOn = m_Frame && m_Frame.IsPerWing();
		if (m_bPerWingOn)
		{
			for (int w = 0; w < m_Wings.Count(); w++)
			{
				int side = WingSide(w);
				if (side < 0)
					continue;
				float loss = m_Frame.GetWingLiftLoss(side);
				if (loss <= 0)
					continue;
				if (!m_aWingLift)
				{
					m_aWingLift = {};
					for (int k = 0; k < m_Wings.Count(); k++)
						m_aWingLift.Insert(1);
				}
				m_aWingLift[w] = m_aWingLift[w] * (1 - loss);
			}
		}
		if (!m_aDamageEffects)
			return;
		foreach (ADM_DamageEffect effect : m_aDamageEffects)
		{
			if (effect.m_iWing < 0 || effect.m_iWing >= m_Wings.Count() || effect.m_fLiftLoss <= 0)
				continue;
			// per wing: the frame component's own damage replaces a hit zone's lift loss on a left or right main wing
			if (m_bPerWingOn && WingSide(effect.m_iWing) >= 0)
				continue;
			float amount = effect.GetAmount(m_DamageManager);
			if (amount <= 0)
				continue;
			if (!m_aWingLift)
			{
				m_aWingLift = {};
				for (int w = 0; w < m_Wings.Count(); w++)
					m_aWingLift.Insert(1);
			}
			m_aWingLift[effect.m_iWing] = m_aWingLift[effect.m_iWing] * (1 - effect.m_fLiftLoss * amount);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Simulating machine, R3D_AircraftMassComponent m_bLoadBalance: the physics engine turns the aircraft about the
	//! prefab's centre of mass, the load has moved the real one by d. Every force but gravity (wings, engines, wheels)
	//! acts about the real centre: add -d x those forces, worked out from what they do, mass x (acceleration - gravity),
	//! as a force pair (no net force). Parked that is the load's weight at d, in a turn it grows with the load factor.
	protected void ApplyLoadBalance(IEntity owner, Physics ph, vector com, float timeSlice)
	{
		if (!m_Mass)
			m_Mass = R3D_AircraftMassComponent.Cast(owner.FindComponent(R3D_AircraftMassComponent));
		vector vel = ph.GetVelocity();
		vector last = m_vBalanceLastVel;
		m_vBalanceLastVel = vel;
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		float gap = now - m_fBalanceLastAt;
		m_fBalanceLastAt = now;
		// a gap (asleep, skipped steps, a new owner) or a jump in velocity (teleport, reset): start the history again
		bool jump = timeSlice > 0 && vector.Distance(vel, last) / timeSlice > 150;
		if (!m_Mass || timeSlice <= 0 || !m_bBalanceVelKnown || gap > Math.Max(timeSlice * 3, 0.1) || jump)
		{
			m_bBalanceVelKnown = true;
			m_vBalanceFelt = Vector(0, 9.81, 0);
			return;
		}
		vector d = owner.VectorToParent(m_Mass.GetBalanceOffset());
		if (d.LengthSq() < 0.000001)
			return;
		// what the aircraft feels (specific force), smoothed over about 0.1 s: one step's velocity change is noisy
		vector felt = (vel - last) / timeSlice + Vector(0, 9.81, 0);
		m_vBalanceFelt = m_vBalanceFelt + (felt - m_vBalanceFelt) * Math.Clamp(timeSlice / 0.1, 0, 1);
		vector impulse = m_vBalanceFelt * (-ph.GetMass() * timeSlice);
		ph.ApplyImpulseAt(com + d, impulse);
		ph.ApplyImpulseAt(com, -impulse);
	}

	//------------------------------------------------------------------------------------------------
	//! Simulating machine: the drag and imbalance of the stores carried, and the drag damage adds
	protected void ApplyLoadAndDamage(IEntity owner, vector flow, float dynamicPressure, vector com, float timeSlice)
	{
		Physics ph = owner.GetPhysics();
		vector right = owner.VectorToParent(vector.Right);
		vector dragDir = -flow.Normalized();
		if (!m_Mass)
			m_Mass = R3D_AircraftMassComponent.Cast(owner.FindComponent(R3D_AircraftMassComponent));
		if (m_Mass)
		{
			float side;
			float area = m_Mass.GetStoresDrag(side);
			if (area > 0)
				ph.ApplyImpulseAt(com + right * side, dragDir * (dynamicPressure * area * timeSlice));
			// the aircraft's whole mass sits at its centre: the uneven part is added as a pair of forces, no net weight
			float uneven = m_Mass.GetStoresImbalance();
			if (Math.AbsFloat(uneven) > 1)
			{
				// it weighs as much as the aircraft's load factor says (last step's)
				vector pull = owner.GetTransformAxis(1) * (-uneven * 9.81 * Math.Clamp(m_fLoadFactor, -4, 9) * timeSlice);
				ph.ApplyImpulseAt(com + right, pull);
				ph.ApplyImpulseAt(com, -pull);
			}
		}
		if (!m_aDamageEffects)
			return;
		foreach (ADM_DamageEffect effect : m_aDamageEffects)
		{
			float amount = effect.GetAmount(m_DamageManager);
			if (amount <= 0)
				continue;
			if (effect.m_fDragArea > 0)
				ph.ApplyImpulseAt(owner.CoordToParent(effect.m_vPosition), dragDir * (dynamicPressure * effect.m_fDragArea * amount * timeSlice));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! A retracting gear stops carrying the vehicle: its wheels' radius shrinks with the gear state (1 down, 0 up), so
	//! raising the gear on the ground lets the vehicle settle onto its belly. Fully down, the wheels get their radius back.
	protected void UpdateGearWheels(IEntity owner, ADM_LandingGear gear, float state)
	{
		if (gear.m_fWheelPickRadius <= 0)
			return;

		if (!m_WheelSim)
			m_WheelSim = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
		if (!m_WheelSim)
			return;

		if (!gear.m_aWheelIdx)
		{
			if (m_WheelSim.WheelCount() == 0)
				return;	// the wheel simulation is not set up yet: match the wheels on a later tick
			gear.m_aWheelIdx = {};
			gear.m_aWheelRadius = {};
			vector gearPos = gear.m_vPosition.GetModelTransformAxis(3);
			for (int w = 0; w < m_WheelSim.WheelCount(); w++)
			{
				// WheelGetPosition is not in model space (offset towards the centre of mass, ~3 m lower on a large transport):
				// match horizontally, where gear legs are apart
				vector wp = m_WheelSim.WheelGetPosition(w);
				if (Math.Sqrt((wp[0] - gearPos[0]) * (wp[0] - gearPos[0]) + (wp[2] - gearPos[2]) * (wp[2] - gearPos[2])) > gear.m_fWheelPickRadius)
					continue;
				gear.m_aWheelIdx.Insert(w);
				gear.m_aWheelRadius.Insert(m_WheelSim.WheelGetRadius(w));
			}
		}

		if (state >= 0.999)
		{
			if (!gear.m_bWheelsShrunk)
				return;
			gear.m_bWheelsShrunk = false;
			foreach (int k, int idx : gear.m_aWheelIdx)
				m_WheelSim.WheelSetRadiusState(idx, gear.m_aWheelRadius[k]);
			return;
		}

		gear.m_bWheelsShrunk = true;
		foreach (int k2, int idx2 : gear.m_aWheelIdx)
			m_WheelSim.WheelSetRadiusState(idx2, Math.Max(gear.m_aWheelRadius[k2] * state, 0.01));
	}

	//------------------------------------------------------------------------------------------------
	void CalculatePanels()
	{
		vector acTotal = vector.Zero;
		float acTotalArea = 0;
		
		for (int i = 0; i < m_Wings.Count(); i++)
		{
			m_Wings[i].CalculatePanels();
			acTotalArea += m_Wings[i].GetSurfaceArea();
			acTotal += m_Wings[i].GetAerodynamicCenter() * m_Wings[i].GetSurfaceArea();
		}
		
		if (acTotalArea > 0) acTotal /= acTotalArea;
		m_vAerodynamicCenter = acTotal;
	}
	
	//------------------------------------------------------------------------------------------------
	//! The wind on this aircraft, m/s (the weather's, times m_fWindStrength)
	vector GetWindVector()
	{
		// the weather's wind is the same for every aircraft: looked up once a frame
		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return vector.Zero;
		float now = world.GetWorldTime();
		if (now != s_fWindAt || world != s_WindWorld)
		{
			// a new world: the standard atmosphere again until an aircraft that follows the temperature looks it up
			if (world != s_WindWorld)
			{
				ADM_InternationalStandardAtmosphere.SetTemperatureOffset(0);
				s_fTempAt = -100000;
			}
			s_WindWorld = world;
			s_vWind = LookUpWind();
			s_fWindAt = now;
		}
		// every 10 s by whichever aircraft follows the temperature (the same time of day and settings on every machine)
		if (m_bAirTemperature && (now >= s_fTempAt + 10000 || now < s_fTempAt))
		{
			s_fTempAt = now;
			ADM_InternationalStandardAtmosphere.SetTemperatureOffset(LookUpTemperature() - 15);
		}
		return s_vWind * m_fWindStrength;
	}
	protected static vector s_vWind;
	protected static float s_fWindAt = -1;

	// turbulence (m_fTurbulence), on the machine that simulates the aircraft
	protected vector m_vGust;			// gust along the track, across it and up, m/s (filter state)
	protected float m_fGustP;			// rolling gust, rad/s (filter state)
	protected float m_fGustRoll;		// this step's rolling gust, rad/s (0: none)
	protected float m_fTurbSigmaHigh = -1;	// gust strength higher up from the weather here, m/s (-1: not looked up yet)
	protected float m_fTurbWind;		// the wind speed then, m/s
	protected float m_fTurbRain;		// and the rain, 0..1
	protected float m_fTurbAt = -100000;	// world time of the last weather look-up, ms (every 5 s)

	//! A standard normal random number (Box-Muller)
	protected static float Gauss()
	{
		float u = Math.Max(Math.RandomFloat01(), 0.000001);
		float v = Math.RandomFloat01();
		return Math.Sqrt(-2 * Math.Log(u)) * Math.Cos(2 * Math.PI * v);
	}

	//! m_fTurbulence: the gust (the air's own velocity, m/s, world axes) this step, from first-order Dryden filters along
	//! the track, across it and up, discretised exactly (the same gusts at any frame rate). Sets m_fGustRoll
	protected vector Turbulence(IEntity owner, vector flow, float dt)
	{
		float now = owner.GetWorld().GetWorldTime();
		if (now >= m_fTurbAt + 5000 || now < m_fTurbAt)
		{
			m_fTurbAt = now;
			LookUpTurbulence(owner);
		}
		vector pos = owner.GetOrigin();
		float agl = pos[1] - SurfaceUnder(owner, pos);
		float speed = flow.Length();
		float k = Math.Max(m_fTurbulence, 0);
		float calm = 0.1 * m_fTurbWind * (1 + 2 * m_fTurbRain) + m_fTurbSigmaHigh;
		m_fGustSigma = 0;
		if (dt <= 0 || agl < 3 || speed < 20 || m_fTurbSigmaHigh < 0 || calm * k < 0.01)
		{
			m_vGust = vector.Zero;
			m_fGustP = 0;
			return vector.Zero;
		}
		// MIL-F-8785C: low altitude (below 1000 ft) sigma_w = 0.1 W20, sigma_u = sigma_v = sigma_w / (0.177 + 0.000823 h)^0.4,
		// L_w = h, L_u = L_v = h / (0.177 + 0.000823 h)^1.2 (feet); above 2000 ft the same strength on every axis, L = 1750 ft;
		// between, blended
		float hFt = Math.Clamp(agl * 3.281, 10, 1000);
		float q = 0.177 + 0.000823 * hFt;
		float sigLowW = 0.1 * m_fTurbWind * (1 + 2 * m_fTurbRain);
		float sigLowU = sigLowW / Math.Pow(q, 0.4);
		float lwLow = hFt / 3.281;
		float luLow = hFt / Math.Pow(q, 1.2) / 3.281;
		float blend = Math.Clamp((agl * 3.281 - 1000) / 1000, 0, 1);
		float sigW = sigLowW + (m_fTurbSigmaHigh - sigLowW) * blend;
		float sigU = sigLowU + (m_fTurbSigmaHigh - sigLowU) * blend;
		float lw = lwLow + (533 - lwLow) * blend;
		float lu = luLow + (533 - luLow) * blend;
		sigW *= k;
		sigU *= k;
		m_fGustSigma = sigW * Math.Clamp(agl / 15, 0, 1);	// as applied: the vertical gust fades out near the ground
		float aU = Math.Pow(2.718281828, -speed * dt / lu);
		float aW = Math.Pow(2.718281828, -speed * dt / lw);
		m_vGust[0] = m_vGust[0] * aU + sigU * Math.Sqrt(1 - aU * aU) * Gauss();
		m_vGust[1] = m_vGust[1] * aU + sigU * Math.Sqrt(1 - aU * aU) * Gauss();
		m_vGust[2] = m_vGust[2] * aW + sigW * Math.Sqrt(1 - aW * aW) * Gauss();
		// rolling gust (MIL-F-8785C): spectrum sigma_w^2 / (V L_w) 0.8 (pi L_w / 4b)^(1/3) / (1 + (4b w / pi V)^2), so
		// sigma_p^2 = 0.1 pi^2 sigma_w^2 (pi / 4b)^(1/3) L_w^(-2/3) / b; band V pi / 4b
		if (m_fTurbSpan <= 0)
		{
			m_fTurbSpan = 1;
			foreach (ADM_Wing wing : m_Wings)
				m_fTurbSpan = Math.Max(m_fTurbSpan, wing.GetWingspan());
		}
		float b = m_fTurbSpan;
		float sigP = sigW * Math.PI * Math.Sqrt(0.1 * Math.Pow(Math.PI / (4 * b), 1.0 / 3.0) / Math.Pow(Math.Max(lw, 1), 2.0 / 3.0) / b);
		float aP = Math.Pow(2.718281828, -speed * dt * Math.PI / (4 * b));
		m_fGustP = m_fGustP * aP + sigP * Math.Sqrt(1 - aP * aP) * Gauss();
		m_fGustRoll = m_fGustP;
		// along the track and across it (level), and up
		vector along = Vector(flow[0], 0, flow[2]);
		if (along.LengthSq() < 1)
		{
			// straight up or down: the aircraft's heading (its forward or, nose vertical, its up axis), level
			along = owner.GetTransformAxis(2);
			if (along[0] * along[0] + along[2] * along[2] < 0.01)
				along = owner.GetTransformAxis(1);
			along[1] = 0;
			if (along.LengthSq() < 0.0001)
				along = "1 0 0";
		}
		along.Normalize();
		vector across = Vector(along[2], 0, -along[0]);
		if (m_bTurbDebug && now >= m_fTurbDbgAt)
		{
			m_fTurbDbgAt = now + 2000;
			Print(string.Format("R3D turbulence: agl %1 m, sigma u %2 w %3 m/s (high %4, wind %5, rain %6), gust %7, roll %8", agl.ToString(-1, 0), sigU.ToString(-1, 2), sigW.ToString(-1, 2), m_fTurbSigmaHigh.ToString(-1, 2), m_fTurbWind.ToString(-1, 1), m_fTurbRain.ToString(-1, 2), m_vGust, m_fGustP.ToString(-1, 3)));
		}
		// the ground stops air moving up and down at it: the vertical gust fades out over the last 15 m
		return along * m_vGust[0] + across * m_vGust[1] + Vector(0, m_vGust[2] * Math.Clamp(agl / 15, 0, 1), 0);
	}
	protected float m_fTurbDbgAt;
	protected float m_fGustSigma;	// this step's vertical gust strength, m/s; 0 calm or not simulated here

	//! m_fTurbulence: the vertical gust strength here now (root mean square), m/s;
	//! 0 in calm air or where the aircraft is not simulated. For the autopilot's gust allowances
	float GetGustSigma()
	{
		return m_fGustSigma;
	}
	protected bool m_bTurbDebug;	// -r3dTurbDebug: log the gusts every 2 s
	protected float m_fTurbSpan;	// the widest wing's span, m (0: not looked up yet)

	//! The weather here: wind and rain (and cloud) for the gust strength. Higher up (MIL-HDBK-1797 levels): smooth
	//! (0.5 m/s) under full overcast, moderate (about 3) in rain, severe (6) in a storm (heavy rain, strong wind), plus a
	//! twentieth of the wind. -r3dTurbForce <m/s>: that strength higher up and a tenth of 15 m/s near the ground (tests)
	protected void LookUpTurbulence(IEntity owner)
	{
		m_fTurbSigmaHigh = 0;
		m_fTurbWind = 0;
		m_fTurbRain = 0;
		m_bTurbDebug = R3D_TestSwitch.IsOn("r3dTurbDebug");
		string force;
		if (R3D_TestSwitch.Get("r3dTurbForce", force) && force.ToFloat() > 0)
		{
			m_fTurbSigmaHigh = force.ToFloat();
			m_fTurbWind = 15;
			return;
		}
		ChimeraWorld world = ChimeraWorld.CastFrom(owner.GetWorld());
		if (!world)
			return;
		TimeAndWeatherManagerEntity tw = world.GetTimeAndWeatherManager();
		if (!tw)
			return;
		m_fTurbWind = tw.GetWindSpeed();
		float overcast = 0;
		LocalWeatherSituation lws = new LocalWeatherSituation();
		if (tw.TryGetCompleteLocalWeather(lws, 0, owner.GetOrigin()))
		{
			m_fTurbRain = Math.Clamp(lws.GetRainIntensity(), 0, 1);
			overcast = Math.Clamp(lws.GetOvercast(), 0, 1);
		}
		float storm = Math.Clamp(m_fTurbRain * 1.5 - 0.5, 0, 1) * Math.Clamp(m_fTurbWind / 12, 0, 1);
		m_fTurbSigmaHigh = 0.5 * overcast + 2 * Math.Clamp(m_fTurbRain * 2, 0, 1) + 3 * storm + 0.05 * m_fTurbWind;
	}
	protected static float s_fTempAt = -100000;	// world time of the last air temperature look-up, ms (every 10 s)

	//! m_bAirTemperature: the air temperature at sea level now, C. The game master's override (low at 05:00, high at
	//! 15:00, a cosine between) when on, otherwise 10 to 20 C the same way
	protected static float LookUpTemperature()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return 15;
		TimeAndWeatherManagerEntity tw = world.GetTimeAndWeatherManager();
		if (!tw)
			return 15;
		float lo = 10;
		float hi = 20;
		if (tw.GetOverrideTemperature())
		{
			lo = tw.GetTemperatureAirMinOverride();
			hi = Math.Max(tw.GetTemperatureAirMaxOverride(), lo);
		}
		float h = tw.GetTimeOfTheDay();
		// warmest at 15:00, coolest at 05:00: rising over 10 h, falling over 14
		float k;
		if (h >= 5 && h < 15)
			k = 0.5 - 0.5 * Math.Cos((h - 5) / 10 * Math.PI);
		else
		{
			float since = h - 15;
			if (since < 0)
				since += 24;
			k = 0.5 + 0.5 * Math.Cos(since / 14 * Math.PI);
		}
		return lo + (hi - lo) * k;
	}
	protected static BaseWorld s_WindWorld;

	//------------------------------------------------------------------------------------------------
	protected static vector LookUpWind()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world) return vector.Zero;
		TimeAndWeatherManagerEntity timemgr = world.GetTimeAndWeatherManager();
		if (!timemgr) return vector.Zero;
		
		vector angles = vector.Zero;
		float speed = timemgr.GetWindSpeed();
		angles[0] = timemgr.GetWindDirection();
		
		vector mat[3];
		Math3D.AnglesToMatrix(angles, mat);
		
		return speed * mat[2];
	}
	
	//------------------------------------------------------------------------------------------------
	float GetAltitude()
	{
		auto owner = GetOwner();
		if (!owner) return 0;
		return owner.GetOrigin()[1];
	}
	
	//------------------------------------------------------------------------------------------------
	vector GetCenterOfMass()
	{
		auto owner = GetOwner();
		if (!owner) return vector.Zero;
		
		return owner.CoordToParent(owner.GetPhysics().GetCenterOfMass()); // world coordinates
	}
	
	//------------------------------------------------------------------------------------------------
	vector GetWorldVelocity(vector pos = vector.Zero)
	{		
		auto owner = GetOwner();
		if (!owner) return vector.Zero;
		
		return owner.GetPhysics().GetVelocityAt(pos); 
	}
	
	//------------------------------------------------------------------------------------------------
	vector GetTrueAirVelocity(vector pos = vector.Zero)
	{
		return GetWorldVelocity(pos) + GetWindVector();
	}
	
	//------------------------------------------------------------------------------------------------
	array<ref ADM_LandingGear> GetGear()
	{
		return m_Gear;
	}
	
	//------------------------------------------------------------------------------------------------
//#ifdef WORKBENCH
	vector debugPoints[6];
	vector debugACLine[2];
	vector debugPointsControlSurface[6];

	void Draw(IEntity owner)
	{
		if (!m_Wings || !owner) return;

		vector acTotal = vector.Zero;
		float acTotalArea = 0;

		for (int i = 0; i < m_Wings.Count(); i++)
		{
			vector wingRoot = owner.CoordToParent(m_Wings[i].m_vRootPosition);
			vector previousSectionLE = vector.Zero;

			for (int j = 0; j < m_Wings[i].m_Sections.Count(); j++)
			{
				ADM_WingSection curSection = m_Wings[i].m_Sections[j];

				float surfaceArea = curSection.m_fSurfaceArea;
				vector vNormal = owner.VectorToParent(curSection.m_vNormal);
				vector vChord = owner.VectorToParent(curSection.m_vChord);
				vector vSpan = vNormal * vChord;

				vector acLocal = curSection.m_vAerodynamicCenter;
				vector ac = owner.CoordToParent(acLocal);

				float fSpan = curSection.m_Span;
				float fChord = curSection.m_Chord;

				float controlChordPercent = 0;
				if (curSection.m_ControlSurfaces)
				{
					for (int k = 0; k < curSection.m_ControlSurfaces.Count(); k++)
					{
						float chordPercent = curSection.m_ControlSurfaces[k].m_fChordPercent;
						if (chordPercent > controlChordPercent)
							controlChordPercent = chordPercent;
					}
				}

				vector transformMatrix[3];
				Math3D.MatrixIdentity3(transformMatrix);
				transformMatrix[0][2] = Math.Tan(curSection.m_SweepAngle * Math.DEG2RAD);

				vSpan = vSpan.Multiply3(transformMatrix);
				vChord = vChord.Multiply3(transformMatrix);

				debugPoints[0] = wingRoot + previousSectionLE;
				debugPoints[1] = debugPoints[0] + vSpan * fSpan;
				debugPoints[2] = debugPoints[0] - vChord * fChord * (1 - controlChordPercent);

				debugPoints[3] = debugPoints[1];
				debugPoints[4] = debugPoints[2];
				debugPoints[5] = debugPoints[0] + vSpan * fSpan - vChord * fChord * (1 - controlChordPercent);

				previousSectionLE = debugPoints[1] - wingRoot;

				debugACLine[0] = ac - vSpan * fSpan / 2;
				debugACLine[1] = ac + vSpan * fSpan / 2;

				acTotal += acLocal * surfaceArea;
				acTotalArea += surfaceArea;

				Shape.CreateTris(ARGB(100, 255, 0, 0), ShapeFlags.ONCE | ShapeFlags.TRANSP | ShapeFlags.DOUBLESIDE | ShapeFlags.NOZBUFFER, debugPoints, 2);
				Shape.CreateLines(Color.CYAN, ShapeFlags.ONCE | ShapeFlags.NOZBUFFER, debugACLine, 2);

				if (DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWNORMALSDEBUG))
					Shape.CreateArrow(ac, ac + vNormal, 0.1, Color.GREEN, ShapeFlags.ONCE | ShapeFlags.NOZBUFFER);

				if (curSection.m_ControlSurfaces)
				{
					for (int k = 0; k < curSection.m_ControlSurfaces.Count(); k++)
					{
						ADM_ControlSurface controlSurface = curSection.m_ControlSurfaces[k];

						debugPointsControlSurface[0] = debugPoints[4];
						debugPointsControlSurface[1] = debugPoints[5];
						debugPointsControlSurface[2] = debugPointsControlSurface[0] - vChord * fChord * controlSurface.m_fChordPercent;

						debugPointsControlSurface[3] = debugPointsControlSurface[1];
						debugPointsControlSurface[4] = debugPointsControlSurface[2];
						debugPointsControlSurface[5] = debugPointsControlSurface[0] + vSpan * fSpan - vChord * fChord * controlSurface.m_fChordPercent;

						// Apply rotation using quaternion matrix
						vector vSpanDir = -vSpan.Normalized();
						float angleRad = controlSurface.GetAngle() * Math.DEG2RAD;

						float quat[4];
						vector axis = vSpanDir.Normalized();
						float sinHalf = Math.Sin(angleRad / 2);
						float cosHalf = Math.Cos(angleRad / 2);
						quat[0] = axis[0] * sinHalf;
						quat[1] = axis[1] * sinHalf;
						quat[2] = axis[2] * sinHalf;
						quat[3] = cosHalf;

						vector rotMat[3];
						Math3D.QuatToMatrix(quat, rotMat);

						vector pivot = debugPointsControlSurface[0];
						for (int p = 0; p < 6; p++)
						{
							vector localOffset = debugPointsControlSurface[p] - pivot;
							vector rotatedOffset =
								rotMat[0] * localOffset[0] +
								rotMat[1] * localOffset[1] +
								rotMat[2] * localOffset[2];

							debugPointsControlSurface[p] = pivot + rotatedOffset;
						}

						Shape.CreateTris(ARGB(100, 0, 0, 100), ShapeFlags.ONCE | ShapeFlags.TRANSP | ShapeFlags.DOUBLESIDE | ShapeFlags.NOZBUFFER, debugPointsControlSurface, 2);
					}
				}
			}
		}

		if (acTotalArea > 0) acTotal /= acTotalArea;
		vector coa = owner.CoordToParent(acTotal + m_vAerodynamicCenterOffset);
		Shape.CreateSphere(Color.BLUE, ShapeFlags.ONCE | ShapeFlags.NOZBUFFER, coa, 0.1);
		if (owner.GetPhysics()) Shape.CreateSphere(Color.YELLOW, ShapeFlags.ONCE | ShapeFlags.NOZBUFFER, GetCenterOfMass(), 0.1);
	}

	//------------------------------------------------------------------------------------------------
	protected void DebugMenu(IEntity owner, float timeSlice)
	{
		if (DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWPANELSDEBUG))
			Draw(owner);
		
		vector com = GetCenterOfMass();
		vector coa = owner.CoordToParent(m_vAerodynamicCenter + m_vAerodynamicCenterOffset);
		vector flowVelocity = GetTrueAirVelocity(com);
		vector wind = GetWindVector();
		if (DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWWIND))
		{
			Shape.CreateArrow(com, com + wind, 1, Color.YELLOW, ShapeFlags.ONCE);
		}
		
		if (DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWATMOSPHEREDEBUG))
		{
			DbgUI.Begin(string.Format("ISA Properties: %1", owner.GetName()));
			float altitude = GetAltitude();
			float density = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.Density);
			float pressure = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.Pressure);
			float temperature = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.Temperature);
			float dynamicViscosity = ADM_InternationalStandardAtmosphere.GetDynamicViscosity(altitude);
			float reynoldsNumber = density * flowVelocity.Length() / dynamicViscosity;
			
			DbgUI.Text(string.Format("Altitude: %1 m", altitude));
			DbgUI.Text(string.Format("Density: %1 kg/m^3", density));
			DbgUI.Text(string.Format("Pressure: %1 Pa", pressure));
			DbgUI.Text(string.Format("Temperature: %1 K", temperature));
			DbgUI.Text(string.Format("Dynamic Viscosity: %1 Pa*s", dynamicViscosity));
			DbgUI.Text(string.Format("Reynolds Number: %1 m^-1", reynoldsNumber));
			DbgUI.Text("");
			DbgUI.End();
		}
		
		if (DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWPLANEDEBUG))
		{
			DbgUI.Begin(string.Format("ADM_FixedWing: %1", owner.GetName()));
			float turningRadius = 0;
			
			DbgUI.Text(string.Format("World Velocity COM: %1 m/s", Math.Round(GetWorldVelocity(com).Length() * 100)/100));
			DbgUI.Text(string.Format("True Air Speed COM: %1 m/s", Math.Round(flowVelocity.Length() * 100)/100));
			DbgUI.Text(string.Format("Turning Radius: %1 ft", Math.Round(turningRadius*100)/100));
			DbgUI.Text("");
			DbgUI.Text("Gear:");
			for (int i=0; i < m_Gear.Count(); i++)
			{
				DbgUI.Text(string.Format(" - %1: %2", i, m_fGearStates[i]));
			}
			DbgUI.End();
			
			//#ifdef WORKBENCH
			float maxForce = 1;
			for (int i = 0; i < m_vDebugForces.Count(); i++)
			{
				if (m_vDebugForces[i].Length() > maxForce) 
					maxForce = m_vDebugForces[i].Length();
			}
			
			for (int i = 0; i < m_vDebugForces.Count(); i++)
			{
				Shape.CreateArrow(m_vDebugForcePos[i], m_vDebugForcePos[i] + 5*m_vDebugForces[i]/maxForce, 0.1, m_iDebugForceColor[i], ShapeFlags.ONCE | ShapeFlags.NOZBUFFER);
			}
			//#endif
		}
	}
	
	//------------------------------------------------------------------------------------------------
	protected override event void _WB_OnParentChange(IEntity owner, IEntitySource src, IEntitySource prevParentSrc)
	{
		CalculatePanels();
	}
	
	//------------------------------------------------------------------------------------------------
	protected override event void _WB_AfterWorldUpdate(IEntity owner, float timeSlice)
	{
		DebugMenu(owner, timeSlice);
	}
	
	//------------------------------------------------------------------------------------------------
	override void EOnDiag(IEntity owner, float timeSlice)
	{
		super.EOnDiag(owner, timeSlice);
		DebugMenu(owner, timeSlice);
	}
//#endif
}
