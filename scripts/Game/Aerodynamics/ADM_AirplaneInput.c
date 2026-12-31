enum ADM_InputType
{
	/*
		0 m_fAileronInput
		1 m_fElevatorInput
		2 m_fRudderInput
		3 m_fThrustInput
		4 m_fSpeedBrakeInput
	*/
	Aileron = 0,
	Elevator = 1,
	Rudder = 2,
	Thrust = 3,
	SpeedBrake = 4,
	Flap = 5
}

[EntityEditorProps(category: "GameScripted/Aerodynamics", description: "")]
class ADM_AirplaneInputClass: ScriptComponentClass
{
};

class ADM_AirplaneInput : ScriptComponent
{		
	protected float m_fAileronInput = 0.0;
	protected float m_fElevatorInput = 0.0;
	protected float m_fRudderInput = 0.0;
	protected float m_fThrustInput = 0.0;
	protected float m_fSpeedBrakeInput = 0.0;
	protected float m_fFlapInput = 0.0;
	protected bool m_bSpeedBrakeToggle = false;
	
	protected float m_fSteeringInput = 0.0;
	protected float m_fAutopilotSteerTime = -100000;	// world time [ms] the autopilot last steered (SetPilotSteer)
	protected float m_fWheelBrakeInput = 0.0;
	protected float m_fHandBrakeInput = 0.0;
	protected bool m_bParkingBrakeInput = true;
	protected bool m_bParkingHold;	// parking/hand brake is holding the wheels (only at low speed)
	
	// Parking brake and hand brake only lock the wheels at or below this ground speed (km/h). Above it they
	// apply full wheel brakes instead, which slow the aircraft by brake torque against its mass. A locked
	// handbrake stops the vehicle almost instantly whatever its speed (a heavy transport from 59 km/h in 0.16 s).
	[Attribute(defvalue: "5", params: "0 50 0.5", uiwidget: UIWidgets.Slider, desc: "Parking/hand brake locks the wheels only at or below this speed (km/h); above it they apply full wheel brakes")]
	protected float m_fParkingBrakeHoldKmh;
	protected float m_fTrimModifierInput = 0.0;
	protected float m_fFOVZoom = 0.0;
	
	protected float m_fSteeringAngle = 0.0;

	// Levers and trim shared between pilot seats. These inputs live on the machine whose player flies, so when
	// another seat takes the controls (SCR_VehicleTakeControlsAction) its player would start from its own stale
	// values: throttle back to idle, parking brake on, trim and flaps reset. The machine simulating the aircraft
	// publishes them a few times a second and a player picks them up the moment they get the controls.
	[RplProp(onRplName: "OnSharedLeversReceived")]
	protected float m_fSharedThrust;
	[RplProp(onRplName: "OnSharedLeversReceived")]
	protected bool m_bSharedParkingBrake = true;
	[RplProp(onRplName: "OnSharedLeversReceived")]
	protected ref array<float> m_aSharedSurfaceZero = {};	// control surface trim angles
	[RplProp(onRplName: "OnSharedLeversReceived")]
	protected ref array<float> m_aSharedSurfaceAngle = {};	// control surface angles (flaps hold theirs)
	[RplProp(onRplName: "OnSharedLeversReceived")]
	protected float m_fSharedFlapLever;
	[RplProp(onRplName: "OnSharedLeversReceived")]
	protected bool m_bSharedFlapsClaimed;
	protected bool m_bSharedFromElsewhere;	// the shared values came from another machine
	protected bool m_bWasControlActive;
	protected bool m_bWasSimOwner;
	protected float m_fNextSharePublish;
	static const float SHARE_INTERVAL = 0.2;	// s between publishes

	protected ADM_AirplaneControllerComponent m_AirplaneController;
	protected R3D_TerrainAwarenessComponent m_TerrainAwareness;
	protected RplComponent m_RplComponent;
	protected VehicleWheeledSimulation m_WheeledSim;
	
	float GetInput(ADM_InputType type)
	{
		// the terrain awareness system's automatic fly-up has the stick and pedals while it recovers
		if (m_TerrainAwareness && m_TerrainAwareness.OverridesInput(type))
			return Math.Clamp(m_TerrainAwareness.GetFlyUpInput(type), -1, 1);

		float input = 0;
		switch (type) {
			case ADM_InputType.Flap:
			{
				input += m_fFlapInput;
				break;
			}
			case ADM_InputType.Elevator:
			{
				input += m_fElevatorInput;
				break;
			}
			case ADM_InputType.Aileron:
			{
				input += m_fAileronInput;
				break;
			}
			case ADM_InputType.Rudder:
			{
				input += m_fRudderInput;
				break;
			}
			case ADM_InputType.SpeedBrake:
			{
				input += m_fSpeedBrakeInput;
				break;
			}
			case ADM_InputType.Thrust:
			{
				// where the aircraft is not simulated (the server or other players while a client flies), the
				// engines follow the pilot's published lever, so fuel burn, RPM, propeller pitch and sound match
				if (m_RplComponent && !m_RplComponent.IsOwner())
					input += m_fSharedThrust;
				else
					input += m_fThrustInput;
				break;
			}
		}
		
		input = Math.Clamp(input, -1, 1);
		
		return input;
	}
	
	//------------------------------------------------------------------------------------------------
	// An autopilot or AI pilot (R3D_AutopilotComponent) flies the aircraft through these, on the machine that simulates
	// it: the server for an AI-flown aircraft in multiplayer, the player's own machine in single player. The player's
	// input handlers only act for a player in a pilot seat on that machine, so the two never fight while no player
	// flies. The levers set here are shared like a player's (m_fSharedThrust), so a player taking the seat carries on.

	//! Stick and pedals, -1..1 (the same values the pilot's axes give)
	void SetPilotControls(float aileron, float elevator, float rudder)
	{
		m_fAileronInput = Math.Clamp(aileron, -1, 1);
		m_fElevatorInput = Math.Clamp(elevator, -1, 1);
		m_fRudderInput = Math.Clamp(rudder, -1, 1);
	}

	//! Throttle lever position, ReverseLimit()..1
	void SetPilotThrust(float thrust)
	{
		m_fThrustInput = Math.Clamp(thrust, ReverseLimit(), 1);
	}

	//! Flap lever -1..1 (the flaps travel toward input * max angle)
	//! 0 means flaps up: a flap surface that does not auto-zero HOLDS its angle on an input of exactly 0 (the lever's
	//! "no input"), so 0 here is passed on as a hair below it, which sends the flaps to their retracted angle
	//! claim: the autopilot's own takeoff or landing flaps, which it takes up itself (see TrackFlaps)
	void SetPilotFlaps(float flap, bool claim = false)
	{
		if (!claim)
			m_bFlapsClaimed = false;	// a mission's flaps
		else if (flap > 0)
			m_bFlapsClaimed = m_bTrackFlaps;
		if (flap == 0)
			flap = -0.001;
		m_fFlapInput = Math.Clamp(flap, -1, 1);
	}

	protected bool m_bTrackFlaps;
	protected bool m_bFlapsClaimed;
	protected bool m_bSentFlapsClaimed;	// last shared from this machine
	protected float m_fSentFlapLever;

	//! The autopilot of this aircraft takes its takeoff and landing flaps up by itself, whoever simulates it by then:
	//! remember which flaps are its own, and hand the flap lever over with them
	void TrackFlaps()
	{
		m_bTrackFlaps = true;
	}

	//! Flaps the autopilot put out are not in yet (simulating machine). A pilot's or a mission's flaps end it
	bool AreFlapsClaimed()
	{
		if (m_bFlapsClaimed && m_fFlapInput <= 0 && !AreFlapsOut())
			m_bFlapsClaimed = false;
		return m_bFlapsClaimed;
	}

	//! Stop the autopilot's own flaps where they are while they come up; they stay its own, to go on with later
	void PauseFlapsUp()
	{
		if (m_bFlapsClaimed && m_fFlapInput < 0)
			m_fFlapInput = 0;
	}

	//! The flap lever is up: the flaps are in or on their way
	bool IsFlapLeverUp()
	{
		return m_fFlapInput < 0;
	}

	bool AreFlapsOut()
	{
		array<ADM_ControlSurface> all = {};
		GetControlSurfaces(all);
		foreach (ADM_ControlSurface cs : all)
		{
			if (cs.m_Type == ADM_InputType.Flap && Math.AbsFloat(cs.m_fCurAngle) > 0.5)
				return true;
		}
		return false;
	}

	//! Speed brake lever -1..1 for the autopilot: above 0 out by that share, -1 fully in (a speed brake that holds its
	//! angle on 0 needs -1 to come back in; 0 afterwards leaves it there)
	void SetPilotSpeedBrake(float brake)
	{
		m_fSpeedBrakeInput = Math.Clamp(brake, -1, 1);
	}

	//! Toe brakes 0..1 and the parking brake
	void SetPilotBrakes(float wheel, bool parking)
	{
		m_fWheelBrakeInput = Math.Clamp(wheel, 0, 1);
		m_bParkingBrakeInput = parking;
	}

	//! Nose wheel steering -1..1, applied at once
	void SetPilotSteer(float steer)
	{
		m_fAutopilotSteerTime = GetGame().GetWorld().GetWorldTime();
		m_fSteeringInput = Math.Clamp(steer, -1, 1);
		if (m_AirplaneController)
		{
			float lim = GetSteerLimit();
			m_fSteeringAngle = Math.Clamp(m_fSteeringInput * m_AirplaneController.m_fMaxSteerAngle, -lim, lim);
		}
	}
	
	//! Nose wheel angle limit for the current ground speed, degrees: full angle when taxiing, then falling as
	//! 1 / speed squared (the same sideways grip at any speed) to m_fSteerFastAngle (a keyboard tap at takeoff speed
	//! cannot put 20 degrees on; a 60 degree wheel allows 15 at 60 km/h and 8 from 82 km/h)
	float GetSteerLimit()
	{
		float maxA = m_AirplaneController.m_fMaxSteerAngle;
		float fastA = m_AirplaneController.m_fSteerFastAngle;
		if (m_AirplaneController.m_fSteerFastAngleAutopilot >= 0 && GetGame().GetWorld().GetWorldTime() - m_fAutopilotSteerTime < 500)
			fastA = m_AirplaneController.m_fSteerFastAngleAutopilot;
		if (fastA <= 0 || fastA >= maxA)
			return maxA;
		float v0 = Math.Max(m_AirplaneController.m_fSteerSlowSpeedKmh, 1);
		float v = Math.AbsFloat(m_AirplaneController.GetSimulation().GetSpeedKmh());
		if (v <= v0)
			return maxA;
		return Math.Max(maxA * (v0 / v) * (v0 / v), fastA);
	}

	//! Throttle lever position
	float GetThrustLever()
	{
		return m_fThrustInput;
	}

	//! The parking brake lever
	bool IsParkingBrakeSet()
	{
		return m_bParkingBrakeInput;
	}

	//! A control is held or still moving something. The throttle does not count: it stays where the last pilot left it,
	//! moves nothing by itself, and a running engine is asked for separately (ADM_FixedWingSimulation.RestOrWake)
	bool HasAnyInput()
	{
		return m_fAileronInput != 0 
					|| m_fElevatorInput != 0 
					|| m_fRudderInput != 0 
					|| m_fSpeedBrakeInput != 0 
					|| FlapsTravelling()
					|| m_fSteeringInput != 0;
	}

	protected ref array<ADM_ControlSurface> m_aFlapSurfaces;

	//! The flap input still moves a flap surface. The lever stays set once the flaps are there (the autopilot's flaps-up
	//! is a hair below 0), and counting it as input woke a parked aircraft's physics every frame.
	protected bool FlapsTravelling()
	{
		if (m_fFlapInput == 0)
			return false;
		if (!m_aFlapSurfaces)
		{
			m_aFlapSurfaces = {};
			array<ADM_ControlSurface> all = {};
			GetControlSurfaces(all);
			foreach (ADM_ControlSurface cs : all)
			{
				if (cs.m_Type == ADM_InputType.Flap)
					m_aFlapSurfaces.Insert(cs);
			}
		}
		foreach (ADM_ControlSurface flap : m_aFlapSurfaces)
		{
			float input = m_fFlapInput;
			if (flap.m_bInvertInput)
				input = -input;
			float target = flap.m_fMaxAngle;
			if (input < 0)
				target = flap.m_fMinAngle;
			target *= Math.AbsFloat(input);
			if (Math.AbsFloat(flap.m_fCurAngle - target) > 0.05)
				return true;
		}
		return false;
	}
	
	//------------------------------------------------------------------------------------------------
	// A player in the pilot seat while the autopilot flies (a Game Master put them there, or they got in mid-flight):
	// their axes are not written over the autopilot's (a centred stick, a mouse twitch or the camera moving the
	// mouse-flown controls fought it: a transport was pulled to 3.8 g in its climb-out and broke up). Input held well past
	// the centre (TAKEOVER_INPUT for TAKEOVER_TIME) takes the controls: the autopilot lets go, and the input counts from then
	static const float TAKEOVER_INPUT = 0.5;
	static const float TAKEOVER_TIME = 0.4;
	protected ref array<float> m_aTakeoverSince = {-1, -1, -1, -1};	// per axis: aileron, elevator, rudder, throttle
	protected ref array<float> m_aTakeoverLast = {-1, -1, -1, -1};
	protected R3D_AutopilotComponent m_Autopilot;

	//! True while the autopilot keeps the controls: the player's input on this axis is not used (and, held past the
	//! centre for TAKEOVER_TIME without a gap, ends that)
	protected bool AutopilotHolds(int axis, float value)
	{
		if (!m_Autopilot)
			m_Autopilot = R3D_AutopilotComponent.Cast(GetOwner().FindComponent(R3D_AutopilotComponent));
		if (!m_Autopilot || !m_Autopilot.IsEngaged())
		{
			m_aTakeoverSince[axis] = -1;
			return false;
		}
		if (axis == 3)
			m_fIdleGateStart = -1;	// (the throttle's reverse gate starts again once the player has it)
		if (Math.AbsFloat(value) < TAKEOVER_INPUT)
		{
			m_aTakeoverSince[axis] = -1;
			return true;
		}
		float now = GetGame().GetWorld().GetWorldTime() / 1000.0;
		if (m_aTakeoverSince[axis] < 0 || now - m_aTakeoverLast[axis] > 0.15)
			m_aTakeoverSince[axis] = now;	// a new push (or one after a gap)
		m_aTakeoverLast[axis] = now;
		if (now - m_aTakeoverSince[axis] < TAKEOVER_TIME)
			return true;
		for (int i = 0; i < 4; i++)
			m_aTakeoverSince[i] = -1;
		m_Autopilot.PilotTookOver();
		return false;
	}

	void AileronInput(float aileron = 0.0, EActionTrigger reason = 0) 
	{
		if (!IsControlActive()) return;
		if (AutopilotHolds(0, aileron))
			return;
		
		m_RollStick.m_fKeys = Math.Clamp(aileron, -1, 1);
	}
	
	void ElevatorInput(float elevator = 0.0, EActionTrigger reason = 0) 
	{ 
		if (!IsControlActive()) return;
		if (AutopilotHolds(1, elevator))
			return;
		
		m_PitchStick.m_fKeys = Math.Clamp(elevator, -1, 1);
	}

	//------------------------------------------------------------------------------------------------
	// The stick. A joystick or a gamepad is the stick itself. Keys push it over gradually and let it ease back, the mouse
	// (only with the game's setting "mouse control in aircraft") moves it and it stays where it was put.
	protected ref R3D_VirtualStick m_PitchStick = new R3D_VirtualStick(0.9, 0.3);
	protected ref R3D_VirtualStick m_RollStick = new R3D_VirtualStick(0.5, 0.18);
	protected ref R3D_StallGuard m_StallGuard = new R3D_StallGuard();
	protected R3D_StallWarningComponent m_StallWarning;

	void MouseAileronInput(float aileron = 0.0, EActionTrigger reason = 0)
	{
		if (aileron != 0 && IsControlActive() && CharacterControllerComponent.GetMouseControlAircraft() && !AutopilotHolds(0, aileron))
			m_RollStick.MoveMouse(aileron);
	}

	void MouseElevatorInput(float elevator = 0.0, EActionTrigger reason = 0)
	{
		if (elevator != 0 && IsControlActive() && CharacterControllerComponent.GetMouseControlAircraft() && !AutopilotHolds(1, elevator))
			m_PitchStick.MoveMouse(elevator);
	}

	protected ref R3D_MouseStickDisplay m_MouseMark;

	protected void UpdateMouseMark(bool flying)
	{
		if (!flying || !CharacterControllerComponent.GetMouseControlAircraft())
		{
			m_MouseMark = null;
			return;
		}
		if (!m_MouseMark)
			m_MouseMark = new R3D_MouseStickDisplay();
		int pullSign = -1;
		if (m_StallWarning)
			pullSign = m_StallWarning.m_iPullSign;
		m_MouseMark.Show(Vector(m_RollStick.m_fMouse, m_PitchStick.m_fMouse, 0), pullSign);
	}

	static const float RELEASE_TIME = 0.5;	// s from the stick let go to its trimmed position, and back to the pilot's hand
	protected float m_fGrip = 1;			// 1 the pilot holds the stick, 0 let go
	protected R3D_PilotGComponent m_PilotG;

	//! A blacked out pilot lets go of stick and pedals: they return to the trimmed position until the pilot comes round
	protected void ReleaseStick(float timeSlice)
	{
		if (!m_PilotG)
			m_PilotG = R3D_PilotGComponent.Cast(GetOwner().FindComponent(R3D_PilotGComponent));
		if (!m_PilotG)
			return;
		if (m_PilotG.IsBlackedOut())
			m_fGrip = Math.Max(0, m_fGrip - timeSlice / RELEASE_TIME);
		else if (m_PitchStick.m_bAnalog)
			m_fGrip = Math.Min(1, m_fGrip + timeSlice / RELEASE_TIME);
		else
			m_fGrip = 1;	// keys move the stick gradually themselves, and the stall limit needs its stick unchanged
		if (m_fGrip >= 1 || IsAutopilotEngaged())
			return;
		if (m_fGrip <= 0)
		{
			// a pilot who comes round starts with the stick in the middle, also with a key still held, and the stall limit
			// has not taken the pull nobody made for a margin
			m_PitchStick.Reset();
			m_RollStick.Reset();
			m_StallGuard.Reset();
			m_fAileronInput = 0;
			m_fElevatorInput = 0;
			m_fRudderInput = 0;
			return;
		}
		m_fAileronInput *= m_fGrip;
		m_fElevatorInput *= m_fGrip;
		m_fRudderInput *= m_fGrip;
	}

	//! Each frame a player flies: the stick from what they press
	protected void UpdateStick(InputManager inputManager, float timeSlice)
	{
		if (IsAutopilotEngaged())
		{
			m_PitchStick.Reset();
			m_RollStick.Reset();
			m_StallGuard.Reset();
			return;
		}
		EInputDeviceType device = inputManager.GetLastUsedInputDevice();
		bool analog = device == EInputDeviceType.GAMEPAD || device == EInputDeviceType.JOYSTICK;
		m_fAileronInput = m_RollStick.Update(analog, timeSlice);
		float elevator = m_PitchStick.Update(analog, timeSlice);

		// keys and mouse give no feel for how hard the wing is pulled: the stick stops short of the stall and of the airframe's
		// g limit for them
		if (!m_StallWarning)
			m_StallWarning = R3D_StallWarningComponent.Cast(GetOwner().FindComponent(R3D_StallWarningComponent));
		if (m_StallWarning && !m_PitchStick.m_bAnalog && IsClearOfGround() && R3D_FlightSettings.IsStallGuardOn())
		{
			m_StallGuard.SetSpeed(m_StallWarning.GetSpeedShare(), m_StallWarning.GetLoadShare(), timeSlice);
			elevator = m_StallGuard.Limit(elevator, m_StallWarning.m_iPullSign, m_StallWarning.GetSpare(m_StallGuard.HoldRoll(m_StallWarning.GetRollCost(), timeSlice)), m_StallWarning.GetSpareRate(), m_StallWarning.m_fGuardReach, timeSlice);
		}
		else
		{
			m_StallGuard.Reset();
		}
		m_fElevatorInput = elevator;
	}
	
	void RudderInput(float rudder = 0.0, EActionTrigger reason = 0) 
	{
		if (!IsControlActive()) return;
		if (AutopilotHolds(2, rudder))
			return;
		
		m_fRudderInput = rudder;
		m_fRudderInput = Math.Clamp(m_fRudderInput, -1, 1);
	}
	
	void ThrustInput(float thrust = 0.0, EActionTrigger reason = 0) 
	{ 
		if (!IsControlActive()) return;
		if (m_DecoyTrigger && m_DecoyTrigger.KeepsThrottle(thrust, m_fThrustInput, IsAutopilotEngaged()))
			return;	// the key is held for the flares
		if (AutopilotHolds(3, thrust))
			return;
		
		float next = m_fThrustInput + thrust * m_AirplaneController.m_fThrustVelocity;
		float lowest = ReverseLimit();
		// idle gate: pulling back from forward thrust stops at idle; holding the pull for m_fIdleGateTime lifts
		// the levers over the gate into the reverse range
		if (lowest < 0 && next < 0 && m_fThrustInput >= 0)
		{
			float now = GetGame().GetWorld().GetWorldTime() / 1000.0;
			if (m_fIdleGateStart < 0 || m_fThrustInput > 0)
				m_fIdleGateStart = now;
			if (now - m_fIdleGateStart < m_fIdleGateTime)
				next = 0;
		}
		else if (thrust >= 0)
		{
			m_fIdleGateStart = -1;
		}
		m_fThrustInput = Math.Clamp(next, lowest, 1);
	}

	//------------------------------------------------------------------------------------------------
	// Joystick: throttle lever and trim switches
	protected ref R3D_ThrottleLever m_ThrottleLever = new R3D_ThrottleLever();
	protected bool m_bStickFromTrim;
	protected static const float FRAME_GAP = 0.5;	// s without a frame that counts as having lost the aircraft
	protected float m_fLastFrameTime;

	protected bool IsAutopilotEngaged()
	{
		if (!m_Autopilot)
			m_Autopilot = R3D_AutopilotComponent.Cast(GetOwner().FindComponent(R3D_AutopilotComponent));
		return m_Autopilot && m_Autopilot.IsEngaged();
	}

	void ThrottleLeverInput(float lever = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;

		lever = Math.Clamp(lever, 0, 1);
		bool autopilot = IsAutopilotEngaged();
		if (!m_ThrottleLever.Takes(lever, m_fThrustInput, autopilot, GetGame().GetWorld().GetWorldTime() / 1000.0))
			return;
		if (autopilot)
			m_Autopilot.PilotTookOver();
		// a lever resting at idle must not restart the hold that lifts the throttle into reverse
		if (m_fThrustInput != lever)
			m_fIdleGateStart = -1;
		m_fThrustInput = lever;
	}

	static const float TRIM_WHEEL_STEP = 0.025;	// share of the elevator's larger limit per notch of the wheel

	//! The mouse wheel is trimming (left Alt and wheel unless the player changed it): it does nothing else meanwhile, no
	//! zoom, no scrolling through prompts and no turning of knobs. Never while the player isn't flying an airplane.
	static bool IsWheelTrimming()
	{
		InputManager inputManager = GetGame().GetInputManager();
		if (!inputManager || !inputManager.IsUsingMouseAndKeyboard() || !inputManager.IsContextActive("R3D_AirplaneContext"))
			return false;
		return inputManager.GetActionValue("R3D_AirplaneTrimWheel") != 0 || inputManager.GetActionValue("R3D_AirplaneTrimModifierNew") > 0;
	}

	//! Each frame where the aircraft is simulated: the trim switches and wheel, and whether the stick counts from the trimmed angle.
	//! The autopilot and the automatic fly-up keep steering from the untrimmed angle, which their gains are set for.
	protected void UpdateTrimSwitches(InputManager inputManager, bool playerFlies, float timeSlice)
	{
		bool fromTrim = playerFlies && !IsAutopilotEngaged() && !(m_TerrainAwareness && m_TerrainAwareness.OverridesInput(ADM_InputType.Elevator));
		float pitch, roll, yaw, wheel;
		if (fromTrim && inputManager)
		{
			wheel = inputManager.GetActionValue("R3D_AirplaneTrimWheel");
			pitch = inputManager.GetActionValue("R3D_AirplaneTrimPitch");
			roll = inputManager.GetActionValue("R3D_AirplaneTrimRoll");
			yaw = inputManager.GetActionValue("R3D_AirplaneTrimYaw");
		}
		if (fromTrim == m_bStickFromTrim && pitch == 0 && roll == 0 && yaw == 0 && wheel == 0)
			return;
		m_bStickFromTrim = fromTrim;

		// a parked aircraft's physics sleeps, and its surfaces only move while it is awake
		Physics physics = GetOwner().GetPhysics();
		if ((pitch != 0 || roll != 0 || yaw != 0 || wheel != 0) && physics && !physics.IsActive())
			physics.SetActive(true);

		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		foreach (ADM_ControlSurface surface : surfaces)
		{
			surface.m_bStickFromTrim = fromTrim;
			float trim = 0;
			if (surface.m_Type == ADM_InputType.Elevator)
				trim = pitch;
			else if (surface.m_Type == ADM_InputType.Aileron)
				trim = roll;
			else if (surface.m_Type == ADM_InputType.Rudder)
				trim = yaw;
			if (trim != 0)
				surface.MoveTrim(Math.Clamp(trim, -1, 1), timeSlice);
			// a notch lasts one frame, so it is a step, not a speed; how fast a mouse counts must not matter
			if (wheel != 0 && surface.m_Type == ADM_InputType.Elevator)
				surface.MoveTrim(TRIM_WHEEL_STEP * Math.AbsFloat(wheel) / wheel, ADM_ControlSurface.TRIM_SWITCH_TIME);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool m_bAutopilotFlew;

	//! Each frame where the aircraft is simulated. The autopilot steers without the trim and holds the elevator, the
	//! ailerons and (m_fRudderTrimRate) the rudder itself. When a player takes over in the air, what
	//! it held in straight flight becomes the trim: the nose would drop (or rise) if the stick simply went back to neutral.
	protected void HandOverTrim(InputManager inputManager, bool playerFlies, bool gained)
	{
		bool engaged = IsAutopilotEngaged();
		if (engaged == m_bAutopilotFlew && !gained)
			return;
		m_bAutopilotFlew = engaged;
		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		foreach (ADM_ControlSurface surface : surfaces)
			surface.m_bAutopilot = engaged;
		if (engaged || gained || !playerFlies || !inputManager)
			return;
		float elevator, aileron, rudder;
		bool holdsRudder = m_Autopilot.GetHeldRudder(rudder);
		if (holdsRudder)
			m_fRudderInput = Math.Clamp(inputManager.GetActionValue("R3D_AirplaneRudder"), -1, 1);
		if (!IsClearOfGround())
			return;
		if (holdsRudder)
		{
			foreach (ADM_ControlSurface pedals : surfaces)
			{
				if (pedals.m_Type == ADM_InputType.Rudder)
					pedals.SetTrim(rudder);
			}
		}
		if (!m_Autopilot.GetHeldTrim(elevator, aileron))
			return;
		foreach (ADM_ControlSurface trimmed : surfaces)
		{
			if (trimmed.m_Type == ADM_InputType.Elevator)
				trimmed.SetTrim(elevator);
			else if (trimmed.m_Type == ADM_InputType.Aileron)
				trimmed.SetTrim(aileron);
		}
		// the autopilot's last stick position is in the trim now: only the player's own stays
		m_PitchStick.m_fKeys = Math.Clamp(inputManager.GetActionValue("R3D_AirplaneElevators"), -1, 1);
		m_RollStick.m_fKeys = Math.Clamp(inputManager.GetActionValue("R3D_AirplaneAilerons"), -1, 1);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a trim switch in the cockpit was clicked. The trim is kept where the aircraft is simulated, so the step goes
	//! there; from there it comes back to everyone with the levers. type: Elevator, Aileron or Rudder, step: share of the
	//! larger limit, positive like the trim switches of a joystick.
	void StepTrim(ADM_InputType type, float step)
	{
		if (!Replication.IsServer())
			return;
		if (m_RplComponent && !m_RplComponent.IsOwner())
			Rpc(RpcDo_StepTrim, type, step);
		else
			RpcDo_StepTrim(type, step);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_StepTrim(ADM_InputType type, float step)
	{
		Physics physics = GetOwner().GetPhysics();
		if (physics && !physics.IsActive())
			physics.SetActive(true);	// see UpdateTrimSwitches

		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		foreach (ADM_ControlSurface surface : surfaces)
		{
			if (surface.m_Type == type)
				surface.MoveTrim(step, ADM_ControlSurface.TRIM_SWITCH_TIME);
		}
	}

	//! Rudder angle now, trim and pedals, as a share of the limit on its side, -1..1 in the direction of the pedals' input
	float GetRudderShare()
	{
		if (!IsClearOfGround())
			return 0;
		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		foreach (ADM_ControlSurface surface : surfaces)
		{
			if (surface.m_Type != ADM_InputType.Rudder)
				continue;
			float angle = surface.GetAngle();
			float limit = surface.m_fMaxAngle;
			if (angle < 0)
				limit = surface.m_fMinAngle;
			if (limit == 0)
				return 0;
			float share = Math.AbsFloat(angle / limit);
			if ((angle < 0) != surface.m_bInvertInput)
				share = -share;
			return share;
		}
		return 0;
	}

	//! Trimmed angle now as a share of the limit on its side, -1..1 (0: neutral or no such surface). Where the aircraft is
	//! not simulated it is the shared value, which follows at most 5 times a second.
	float GetTrim(ADM_InputType type)
	{
		bool shared = m_RplComponent && !m_RplComponent.IsOwner();
		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		foreach (int i, ADM_ControlSurface surface : surfaces)
		{
			if (surface.m_Type != type)
				continue;
			float zero = surface.m_fZeroAngle;
			if (shared)
			{
				zero = 0;
				if (m_aSharedSurfaceZero && m_aSharedSurfaceZero.IsIndexValid(i))
					zero = m_aSharedSurfaceZero[i];
			}
			float limit = surface.m_fMaxAngle;
			if (zero < 0)
				limit = surface.m_fMinAngle;
			if (limit == 0)
				return 0;
			float trim = Math.AbsFloat(zero / limit);
			if ((zero < 0) != surface.m_bInvertInput)
				trim = -trim;
			return trim;
		}
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	// Reverse thrust (engines with ADM_EngineComponent.m_fReverseThrust): the throttle goes below 0, to -1 at full reverse,
	// only while a wheel touches the ground
	[Attribute(defvalue: "0.4", params: "0 3 0.05", uiwidget: UIWidgets.Slider, desc: "Seconds to hold the throttle back at idle before it goes into reverse")]
	protected float m_fIdleGateTime;
	protected float m_fIdleGateStart = -1;

	//! Lowest throttle input now: -1 with reverse-capable engines on the ground, otherwise 0
	float ReverseLimit()
	{
		if (!m_WheeledSim || !m_AirplaneController)
			return 0;
		bool reverse;
		foreach (ADM_EngineComponent engine : m_AirplaneController.GetEngines())
		{
			if (engine && engine.CanReverse())
			{
				reverse = true;
				break;
			}
		}
		if (!reverse)
			return 0;
		for (int i = 0, n = m_WheeledSim.WheelCount(); i < n; i++)
		{
			if (m_WheeledSim.WheelHasContact(i))
				return -1;
		}
		return 0;
	}
	
	void SpeedBrakeInput(float airBrake = 0.0, EActionTrigger reason = 0) 
	{ 
		if (!IsControlActive()) return;
		
		m_fSpeedBrakeInput = airBrake; 
		m_fSpeedBrakeInput = Math.Clamp(m_fSpeedBrakeInput, -1, 1);
		
		if (airBrake > 0) 
		{
			m_bSpeedBrakeToggle = true;
		} else {
			m_bSpeedBrakeToggle = false;
		}
	}
	
	void FlapInput(float flap = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;
		
		m_fFlapInput = flap;
		m_fFlapInput = Math.Clamp(m_fFlapInput, -1, 1);
		if (flap != 0)
			m_bFlapsClaimed = false;	// the pilot's flaps now
	}
	
	void ToggleGear(float gear = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;
		m_AirplaneController.ToggleGear();
	}
	
	void TrimReset(float trimReset = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;
		m_AirplaneController.ResetTrim();
	}
	
	void Steering(float steering = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;
		m_fSteeringInput = steering;
	}
	
	void WheelBrake(float wheelBrake = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;
		if (wheelBrake > 0)
		{
			UpdateSharedButton();
			if (m_bSharedHeld && m_bSharedFires)
				wheelBrake = 0;	// this press is the trigger
		}
		m_fWheelBrakeInput = wheelBrake;
	}
	
	void HandBrake(float handBrake = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;
		m_fHandBrakeInput = handBrake;
	}
	
	void ParkingBrake(float parkingBrake = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;
		// two quick trigger presses in the air must not set the parking brake for the landing
		UpdateSharedButton();
		if (IsClearOfGround() && GetGame().GetWorld().GetWorldTime() / 1000.0 - m_fSharedLast < SHARED_DOUBLE_PRESS)
			return;
		m_bParkingBrakeInput = !m_bParkingBrakeInput;
	}
	
	void TrimModifier(float trimModifier = 0.0, EActionTrigger reason = 0)
	{
		if (!IsControlActive()) return;
		m_fTrimModifierInput = trimModifier;
	}
	
	void AdjustFOV(float input = 0.0, EActionTrigger reason = 0) 
	{
		// every aircraft in the world listens: only the one this player flies follows the wheel
		if (!IsControlActive() || IsWheelTrimming())
			return;
		m_fFOVZoom += 0.05*input; 
		m_fFOVZoom = Math.Clamp(m_fFOVZoom, 0, 1);
		
		if (input != 0)
			m_AirplaneController.UpdateFOV(m_fFOVZoom);
	}
	
	//------------------------------------------------------------------------------------------------
	// Fire button (R3D_VehicleFire). Since Reforger 1.9 the vanilla turret controller no longer reacts to a
	// vehicle fire action, so pull the trigger of the weapon racks the pilot controls (turrets the
	// pilot compartment auto-connects to, e.g. "WeaponsRack") directly.
	protected bool m_bWeaponFireInput;
	protected float m_fLastFireInputTime = -1;
	static const float FIRE_RELEASE_DELAY = 0.15; // s without fire input before the trigger is released

	void WeaponFire(float value = 0.0, EActionTrigger reason = 0)
	{
		if (value <= 0.5 || !IsControlActive())
			return;
		UpdateSharedButton();
		if (m_bSharedHeld && !m_bSharedFires)
			return;	// this press is the wheel brake
		UpdateDecoyTrigger();
		if (m_DecoyTrigger && m_DecoyTrigger.BlocksFire())
			return;	// this press releases flares
		m_fLastFireInputTime = GetGame().GetWorld().GetWorldTime() / 1000.0;
	}

	//------------------------------------------------------------------------------------------------
	// The key for the decoy flares
	protected ref R3D_DecoyTrigger m_DecoyTrigger;

	protected void UpdateDecoyTrigger()
	{
		if (!m_DecoyTrigger)
			return;
		float lever;
		if (!m_DecoyTrigger.Update(lever) || IsAutopilotEngaged())
			return;
		m_fThrustInput = lever;	// the throttle key was only touched for the flares
		m_fIdleGateStart = -1;
	}

	//------------------------------------------------------------------------------------------------
	// The gamepad's right shoulder button is both the wheel brake and the trigger (R3D_AirplaneSharedButton reads the
	// button itself). On the ground it only brakes, in the air it only fires. A press that started as the brake never
	// becomes the trigger; one held through the touchdown becomes the brake. Mouse, keyboard and joystick are not affected.
	protected bool m_bSharedHeld;
	protected bool m_bSharedFires;
	protected float m_fSharedLast = -1;			// [s] last time the button was seen held
	protected float m_fLastWheelContact = -1;	// [s]
	static const float AIR_DELAY = 1.0;				// [s] without wheel contact before the aircraft counts as flying (bounces)
	static const float AIR_MIN_SPEED = 50;			// [km/h]
	static const float SHARED_DOUBLE_PRESS = 0.5;	// [s]

	protected bool ReadSharedButton()
	{
		InputManager inputManager = GetGame().GetInputManager();
		return inputManager && inputManager.GetActionValue("R3D_AirplaneSharedButton") > 0.5;
	}

	protected void UpdateWheelContact()
	{
		if (!m_WheeledSim)
			return;
		for (int i = 0, n = m_WheeledSim.WheelCount(); i < n; i++)
		{
			if (m_WheeledSim.WheelHasContact(i))
			{
				m_fLastWheelContact = GetGame().GetWorld().GetWorldTime() / 1000.0;
				return;
			}
		}
	}

	protected bool IsClearOfGround()
	{
		if (m_fLastWheelContact >= 0 && GetGame().GetWorld().GetWorldTime() / 1000.0 - m_fLastWheelContact < AIR_DELAY)
			return false;
		return m_AirplaneController && m_AirplaneController.GetSimulation() && m_AirplaneController.GetSimulation().GetSpeedKmh() > AIR_MIN_SPEED;
	}

	protected void UpdateSharedButton()
	{
		bool held = ReadSharedButton();
		if (held)
		{
			bool flying = IsClearOfGround();
			if (!m_bSharedHeld)
				m_bSharedFires = flying;
			else if (!flying)
				m_bSharedFires = false;
			m_fSharedLast = GetGame().GetWorld().GetWorldTime() / 1000.0;
		}
		m_bSharedHeld = held;
	}

	//------------------------------------------------------------------------------------------------
	// AI trigger (R3D air missions): the server holds the trigger for an AI crew, without the player gate
	protected bool m_bAutopilotFire;
	protected bool m_bAutopilotGunsOnly;
	protected bool m_bAutopilotRackHeld;	// the rack's trigger was set by the autopilot last frame (released once more)

	//! Authority: hold (true) or release the trigger of the selected weapon group for an AI-flown aircraft.
	//! Stores (bombs, rocket pods) release once per press, as for a player; guns fire while held.
	//! gunsOnly: never releases stores, whatever the selected group holds.
	void SetAutopilotFire(bool held, bool gunsOnly = false)
	{
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;
		m_bAutopilotGunsOnly = gunsOnly;
		m_bAutopilotFire = held;
	}

	bool IsAutopilotFiring()
	{
		return m_bAutopilotFire;
	}

	//! Authority: select a weapon group of the pilot's weapons rack by index (as listed on the rack); false if none
	bool SetAutopilotWeaponGroup(int index)
	{
		if (m_RplComponent && m_RplComponent.IsProxy())
			return false;
		SCR_FireModeManagerComponent fireModes;
		TurretControllerComponent rack = R3D_StoresFire.FindRack(GetOwner(), fireModes);
		if (!rack || !fireModes || index < 0 || index >= fireModes.GetNumberOfAvailableWeaponGroups())
			return false;
		fireModes.RequestSetWeaponsGroup(index);
		return true;
	}

	// Called every frame: hold the trigger while the fire button is held (bridging single-frame gaps)
	protected void UpdateWeaponFire()
	{
		bool fire = m_fLastFireInputTime >= 0 && IsControlActive()
			&& GetGame().GetWorld().GetWorldTime() / 1000.0 - m_fLastFireInputTime < FIRE_RELEASE_DELAY;
		fire = fire || m_bAutopilotFire;
		if (!fire && !m_bWeaponFireInput)
			return;

		// Stores (rocket pods, bomb racks) of the selected weapon group are released by R3D_StoresFire,
		// once per press: the game's own weapon-group firing does nothing under the car controller
		bool stores = R3D_StoresFire.HasGroupStores(GetOwner());
		if (fire && !m_bWeaponFireInput && stores)
		{
			if (m_bAutopilotFire && m_bAutopilotGunsOnly)
				Print("ADM_AirplaneInput: the weapon group selected for a gun attack holds stores, nothing released", LogLevel.WARNING);
			else
				RequestFireStores();
		}

		m_bWeaponFireInput = fire;
		// an AI crew's rack may not be taken over by the pilot compartment: the autopilot trigger drives it directly
		TurretControllerComponent aiRack;
		if (m_bAutopilotFire || m_bAutopilotRackHeld)
		{
			SCR_FireModeManagerComponent fireModes;
			aiRack = R3D_StoresFire.FindRack(GetOwner(), fireModes);
		}
		m_bAutopilotRackHeld = m_bAutopilotFire;
		IEntity child = GetOwner().GetChildren();
		while (child)
		{
			// the turret's own trigger stays released for stores, so it can't act on the rounds in flight
			TurretControllerComponent turret = TurretControllerComponent.Cast(child.FindComponent(TurretControllerComponent));
			if (turret && (turret.GetIsOverridden() || turret == aiRack))
				turret.SetFireWeaponWanted(fire && !stores);
			child = child.GetSibling();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected ref R3D_StoresFire m_StoresFire;

	//! Server: releases still queued (a ripple) stay aboard
	void CancelStores()
	{
		if (m_StoresFire)
			m_StoresFire.CancelQueued();
	}

	protected void RequestFireStores()
	{
		if (!m_RplComponent || !m_RplComponent.IsProxy())
		{
			// an AI crew's autopilot decides for itself; a player on this machine is held to the same rules as one on a client
			if (m_bAutopilotFire || MayPilotRelease())
				m_StoresFire.Fire();
		}
		else
			Rpc(RpcAsk_FireStores);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_FireStores()
	{
		if (MayPilotRelease())
			m_StoresFire.Fire();
	}

	protected ref R3D_CallLimit m_StoresLimit = new R3D_CallLimit(10, 4);	// presses taken from a pilot
	protected ref R3D_CallLimit m_LeverLimit = new R3D_CallLimit(8, 40);	// lever positions from the machine flying it

	//! Server: whether a release a pilot's machine asks for is one that pilot could make: awake at the controls of an
	//! aircraft in one piece, with electrical power (the battery switch, or an engine running)
	protected bool MayPilotRelease()
	{
		if (!m_StoresLimit.TakeNow())
			return false;

		Vehicle vehicle = Vehicle.Cast(GetOwner());
		if (!vehicle)
			return false;
		if (!R3D_CrewAccess.IsFit(vehicle.GetPilot()))
			return false;
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.Cast(GetOwner().FindComponent(SCR_DamageManagerComponent));
		if (damage && damage.IsDestroyed())
			return false;
		return m_AirplaneController && (m_AirplaneController.GetPowerStatus() || m_AirplaneController.IsAnyEngineOn());
	}

	//! Server: a store's projectile was launched; launch it on the clients too
	void OnStoreLaunched(IEntity projectile, vector direction, vector velocity, IEntity store)
	{
		RplComponent projectileRpl = RplComponent.Cast(projectile.FindComponent(RplComponent));
		if (!projectileRpl)
			return;

		RplId storeId = RplId.Invalid();
		RplComponent storeRpl = RplComponent.Cast(store.FindComponent(RplComponent));
		if (storeRpl)
			storeId = storeRpl.Id();
		Rpc(RpcDo_LaunchStore, projectileRpl.Id(), direction, velocity, storeId);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_LaunchStore(RplId projectileId, vector direction, vector velocity, RplId storeId)
	{
		RplComponent projectileRpl = RplComponent.Cast(Replication.FindItem(projectileId));
		if (!projectileRpl)
			return;

		IEntity store;
		RplComponent storeRpl = RplComponent.Cast(Replication.FindItem(storeId));
		if (storeRpl)
			store = storeRpl.GetEntity();
		R3D_StoresFire.Launch(projectileRpl.GetEntity(), direction, velocity, null, store);
	}

	bool IsWeaponFireInput()
	{
		return m_bWeaponFireInput;
	}

	float GetTrimModifier()
	{
		return m_fTrimModifierInput;
	}
	
	float GetFOVZoom()
	{
		return m_fFOVZoom;
	}
	
	bool IsControlActive()
	{
		ArmaReforgerScripted game = GetGame();
		if (!game)
			return false;
		
		PlayerController playerController = game.GetPlayerController();
		if (!playerController)
			return false;
		
		IEntity player = playerController.GetControlledEntity();
		if (!player)
			return false;
		
		IEntity parent = player.GetParent();
		if (!parent || parent != GetOwner())
			return false;
		
		SCR_BaseCompartmentManagerComponent cmpmgr = SCR_BaseCompartmentManagerComponent.Cast(parent.FindComponent(SCR_BaseCompartmentManagerComponent));
		ref array<BaseCompartmentSlot> cmps = {};
		cmpmgr.GetCompartments(cmps);
		foreach (BaseCompartmentSlot slot : cmps)
		{
			if (player == slot.GetOccupant() && slot.IsPiloting())
				return true;
		}
		
		return false;
	}
	
	protected float m_fMaxCenterX;
	protected float m_fMaxForwardX;
	protected float m_fMaxBackwardX;
	override void OnDelete(IEntity owner)
	{
		#ifdef WORKBENCH
		DisconnectFromDiagSystem(owner);
		#endif
		super.OnDelete(owner);
		if (!GetGame())
			return;
		InputManager inputManager = GetGame().GetInputManager();
		if (!inputManager)
			return;
		inputManager.RemoveActionListener("R3D_AirplaneAilerons", EActionTrigger.VALUE, AileronInput);
		inputManager.RemoveActionListener("R3D_AirplaneElevators", EActionTrigger.VALUE, ElevatorInput);
		inputManager.RemoveActionListener("R3D_AirplaneMouseRoll", EActionTrigger.VALUE, MouseAileronInput);
		inputManager.RemoveActionListener("R3D_AirplaneMousePitch", EActionTrigger.VALUE, MouseElevatorInput);
		inputManager.RemoveActionListener("R3D_AirplaneRudder", EActionTrigger.VALUE, RudderInput);
		inputManager.RemoveActionListener("R3D_AirplaneThrust", EActionTrigger.VALUE, ThrustInput);
		inputManager.RemoveActionListener("R3D_AirplaneFlaps", EActionTrigger.VALUE, FlapInput);
		inputManager.RemoveActionListener("R3D_AirplaneSpeedBrake", EActionTrigger.VALUE, SpeedBrakeInput);
		inputManager.RemoveActionListener("R3D_AirplaneToggleGear", EActionTrigger.DOWN, ToggleGear);
		inputManager.RemoveActionListener("R3D_AirplaneThrottleLever", EActionTrigger.VALUE, ThrottleLeverInput);
		inputManager.RemoveActionListener("R3D_AirplaneTrimModifierNew", EActionTrigger.VALUE, TrimModifier);
		inputManager.RemoveActionListener("R3D_AirplaneTrimReset", EActionTrigger.DOWN, TrimReset);
		inputManager.RemoveActionListener("R3D_AirplaneSteering", EActionTrigger.VALUE, Steering);
		inputManager.RemoveActionListener("R3D_AirplaneWheelBrake", EActionTrigger.VALUE, WheelBrake);
		inputManager.RemoveActionListener("R3D_AirplaneHandBrake", EActionTrigger.VALUE, HandBrake);
		inputManager.RemoveActionListener("R3D_AirplaneParkingBrake", EActionTrigger.DOWN, ParkingBrake);
		inputManager.RemoveActionListener("R3D_AirplaneAdjustFOV", EActionTrigger.VALUE, AdjustFOV);
		inputManager.RemoveActionListener("R3D_VehicleFire", EActionTrigger.VALUE, WeaponFire);
	}

	override void OnPostInit(IEntity owner)
	{
		#ifdef WORKBENCH
		ConnectToDiagSystem(owner);
		#endif
				
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		m_TerrainAwareness = R3D_TerrainAwarenessComponent.Cast(owner.FindComponent(R3D_TerrainAwarenessComponent));
		m_RplComponent = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_WheeledSim = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
		m_StoresFire = new R3D_StoresFire(owner, this);
		m_DecoyTrigger = new R3D_DecoyTrigger(owner);

		InputManager inputManager = GetGame().GetInputManager();
        inputManager.AddActionListener("R3D_AirplaneAilerons", 			EActionTrigger.VALUE,  AileronInput);
        inputManager.AddActionListener("R3D_AirplaneElevators", 		EActionTrigger.VALUE,  ElevatorInput);
		inputManager.AddActionListener("R3D_AirplaneMouseRoll", EActionTrigger.VALUE, MouseAileronInput);
		inputManager.AddActionListener("R3D_AirplaneMousePitch", EActionTrigger.VALUE, MouseElevatorInput);
        inputManager.AddActionListener("R3D_AirplaneRudder", 			EActionTrigger.VALUE,  RudderInput);
        inputManager.AddActionListener("R3D_AirplaneThrust", 			EActionTrigger.VALUE,  ThrustInput);
        inputManager.AddActionListener("R3D_AirplaneFlaps", 			EActionTrigger.VALUE,  FlapInput);
        inputManager.AddActionListener("R3D_AirplaneSpeedBrake", 		EActionTrigger.VALUE,  SpeedBrakeInput);
        inputManager.AddActionListener("R3D_AirplaneToggleGear", 		EActionTrigger.DOWN,   ToggleGear);
		inputManager.AddActionListener("R3D_AirplaneThrottleLever",		EActionTrigger.VALUE,  ThrottleLeverInput);
		inputManager.AddActionListener("R3D_AirplaneTrimModifierNew",	EActionTrigger.VALUE,  TrimModifier);
		inputManager.AddActionListener("R3D_AirplaneTrimReset",			EActionTrigger.DOWN,   TrimReset);
		inputManager.AddActionListener("R3D_AirplaneSteering",			EActionTrigger.VALUE,  Steering);
		inputManager.AddActionListener("R3D_AirplaneWheelBrake",		EActionTrigger.VALUE,  WheelBrake);
		inputManager.AddActionListener("R3D_AirplaneHandBrake",			EActionTrigger.VALUE,  HandBrake);
		inputManager.AddActionListener("R3D_AirplaneParkingBrake",		EActionTrigger.DOWN,   ParkingBrake);
		inputManager.AddActionListener("R3D_AirplaneAdjustFOV",			EActionTrigger.VALUE,  AdjustFOV);
		inputManager.AddActionListener("R3D_VehicleFire",					EActionTrigger.VALUE,  WeaponFire);
		
		for (int i = 0; i < m_AirplaneController.m_fSteeringForwardStrength.Count(); i++)
		{
			vector strength = m_AirplaneController.m_fSteeringForwardStrength[i];
			if (strength[0] > m_fMaxForwardX)
				m_fMaxForwardX = strength[0];
		}
		for (int i = 0; i < m_AirplaneController.m_fSteeringBackwardStrength.Count(); i++)
		{
			vector strength = m_AirplaneController.m_fSteeringBackwardStrength[i];
			if (strength[0] > m_fMaxBackwardX)
				m_fMaxBackwardX = strength[0];
		}
		for (int i = 0; i < m_AirplaneController.m_fSteeringCenterStrength.Count(); i++)
		{
			vector strength = m_AirplaneController.m_fSteeringCenterStrength[i];
			if (strength[0] > m_fMaxCenterX)
				m_fMaxCenterX = strength[0];
		}
		
		SetEventMask(owner, EntityEvent.FRAME | EntityEvent.SIMULATE);
	}

	//------------------------------------------------------------------------------------------------
	// The vanilla car controller auto-holds full wheel brake when it sees no car throttle, which pins
	// the aircraft in place against jet thrust. While the aircraft engines run, the wheel brakes
	// follow only the pilot's wheel brake and parking brake inputs.
	override void EOnSimulate(IEntity owner, float timeSlice)
	{
		if (!m_WheeledSim || !m_AirplaneController)
			return;

		if (m_RplComponent && !m_RplComponent.IsOwner())
			return;

		// Nosewheel follows only the pilot's steering input. Without this the vanilla car controller's
		// mouse steering (PilotCompartmentSlot MouseSteering) points the wheel at the camera direction.
		if (m_AirplaneController.m_fMaxSteerAngle > 0)
		{
			// the speed limit again: several physics steps can run between two frames' steering updates
			float simLim = GetSteerLimit();
			m_WheeledSim.SetSteering(Math.Clamp(m_fSteeringAngle, -simLim, simLim) / m_AirplaneController.m_fMaxSteerAngle);
		}

		// (the vanilla engine is left running when the aircraft's engines stop by themselves: the brakes keep following too)
		if (!m_AirplaneController.IsAirplaneEngineOn() && !m_AirplaneController.IsEngineOn())
			return;

		float brake = m_fWheelBrakeInput;
		m_bParkingHold = false;
		if (m_bParkingBrakeInput || m_fHandBrakeInput > 0)
		{
			if (Math.AbsFloat(m_WheeledSim.GetSpeedKmh()) <= m_fParkingBrakeHoldKmh)
				m_bParkingHold = true;
			else
				brake = 1;
		}
		
		m_AirplaneController.SetPersistentHandBrake(m_bParkingHold);
		m_WheeledSim.SetBreak(brake, m_bParkingHold);
	}
	
	void UpdateSteering(float timeSlice)
	{
		float speed = m_AirplaneController.GetSimulation().GetSpeedKmh(); // [km/h]
		//float dist = Math.Clamp(speed/m_fMaxCenterX, 0, 1);
		float steeringStrength = LegacyCurve.Curve(ECurveType.CurveProperty2D, speed, m_AirplaneController.m_fSteeringCenterStrength)[1]; // [deg/s]
		
		// if going away from center use m_fSteeringForwardStrength
		if ( (m_fSteeringInput > 0 && m_fSteeringAngle >= 0) || (m_fSteeringInput < 0 && m_fSteeringAngle <= 0) )
		{
			//dist = Math.Clamp(speed/m_fMaxForwardX, 0, 1);
			steeringStrength = LegacyCurve.Curve(ECurveType.CurveProperty2D, speed, m_AirplaneController.m_fSteeringForwardStrength)[1]; 
		}
		
		// if going toward center use m_fSteeringBackwardStrength
		if ( (m_fSteeringInput > 0 && m_fSteeringAngle < 0) || (m_fSteeringInput < 0 && m_fSteeringAngle > 0) )
		{
			//dist = Math.Clamp(speed/m_fMaxBackwardX, 0, 1);
			steeringStrength = LegacyCurve.Curve(ECurveType.CurveProperty2D, speed, m_AirplaneController.m_fSteeringBackwardStrength)[1]; 
		}
		
		float steerLimit = GetSteerLimit();
		float targetAngle = steerLimit;
		if (m_fSteeringInput < 0)
			targetAngle *= -1;
		
		if (m_fSteeringInput == 0 && m_AirplaneController.m_bAutoZeroSteerAngle)
			targetAngle = 0;
		
		if (m_fSteeringInput == 0 && !m_AirplaneController.m_bAutoZeroSteerAngle)
			targetAngle = m_fSteeringAngle;
		
		targetAngle *= Math.AbsFloat(m_fSteeringInput);
		
		float delta = steeringStrength*timeSlice;
		float error = targetAngle - m_fSteeringAngle;
		if (delta > Math.AbsFloat(error))
			delta = Math.AbsFloat(error);
		
		if (error < 0)
			delta *= -1;
		
		m_fSteeringAngle += delta;
		m_fSteeringAngle = Math.Clamp(m_fSteeringAngle, -steerLimit, steerLimit);
	}
	
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		
		if (!m_AirplaneController) return;

		if (IsControlActive())
		{
			UpdateWheelContact();
			UpdateSharedButton();
			UpdateDecoyTrigger();
		}
		UpdateWeaponFire();

		// reverse only on the ground: lifting off (or bouncing) brings the levers back to idle
		if (m_fThrustInput < 0 && ReverseLimit() == 0)
			m_fThrustInput = 0;

		bool active = IsControlActive();
		// no frames reach this component while another machine simulates the aircraft, so losing the controls to another
		// player is only seen afterwards, as a gap: start fresh, or old levers would win over the ones that player left
		float frameTime = GetGame().GetWorld().GetWorldTime() / 1000.0;
		if (frameTime - m_fLastFrameTime > FRAME_GAP)
		{
			if (m_bWasControlActive && !active)
				ClearHeldInputs();	// nobody here has them any more
			m_bWasControlActive = false;
			m_bWasSimOwner = false;
			m_ThrottleLever.Reset();
		}
		m_fLastFrameTime = frameTime;
		// the simulation of the aircraft came (back) to this machine, e.g. to the server when a client pilot got out: carry
		// on from the levers and trim that pilot left, before this machine publishes its own old ones over them
		bool simOwner = !m_RplComponent || m_RplComponent.IsOwner();
		bool gained = simOwner && !m_bWasSimOwner;
		if ((active && !m_bWasControlActive) || gained)
			AdoptSharedLevers();
		// the player let go of the controls (got out, changed seat): the input handlers stop listening, so the release of a
		// held stick, pedal or brake never arrived and stayed applied
		if (!active && m_bWasControlActive)
			ClearHeldInputs();
		if (active && !m_bWasControlActive)
		{
			R3D_ControlsHintComponent hint = R3D_ControlsHintComponent.Cast(owner.FindComponent(R3D_ControlsHintComponent));
			if (hint)
				hint.OnControlsTaken();
			R3D_FlightModel.TellPilot();
		}
		m_bWasControlActive = active;
		m_bWasSimOwner = simOwner;
		PublishSharedLevers();

		InputManager inputManager = GetGame().GetInputManager();
		if (simOwner)
			HandOverTrim(inputManager, active, gained);
		if (inputManager && active && simOwner)
		{
			if (m_fGrip > 0)
				UpdateStick(inputManager, timeSlice);
			ReleaseStick(timeSlice);
		}
		if (active || m_MouseMark)
			UpdateMouseMark(active && simOwner && !IsAutopilotEngaged());
		UpdateTrimSwitches(inputManager, active && simOwner, timeSlice);
		if (inputManager && active)
		{
			// Attempt to ignore car inputs
			inputManager.ResetContext("CarContext");
			inputManager.ActivateContext("R3D_AirplaneContext");
			
			// Apply custom car inputs (steering, brakes)
			UpdateSteering(timeSlice);
			float steerFrac = 0;
			if (m_AirplaneController.m_fMaxSteerAngle > 0)
				steerFrac = m_fSteeringAngle / m_AirplaneController.m_fMaxSteerAngle;
			inputManager.SetActionValue("CarSteering", steerFrac);
			inputManager.SetActionValue("CarBrake", m_fWheelBrakeInput);
			inputManager.SetActionValue("CarHandBrake", m_fHandBrakeInput);
			// with the engines on, EOnSimulate decides whether the parking brake holds (low speed only)
			if (!m_AirplaneController.IsAirplaneEngineOn())
				m_AirplaneController.SetPersistentHandBrake(m_bParkingBrakeInput);
		}
	}
	
	//------------------------------------------------------------------------------------------------
	//! Every control surface of the aircraft, in a fixed order
	protected void GetControlSurfaces(notnull array<ADM_ControlSurface> surfaces)
	{
		ADM_FixedWingSimulation sim = ADM_FixedWingSimulation.Cast(GetOwner().FindComponent(ADM_FixedWingSimulation));
		if (sim)
			sim.GetControlSurfaces(surfaces);
	}

	//------------------------------------------------------------------------------------------------
	//! The machine simulating the aircraft shares its levers and trim (see m_fSharedThrust)
	protected void PublishSharedLevers()
	{
		if (m_RplComponent && !m_RplComponent.IsOwner())
			return;

		// whose flaps they are, and the autopilot's flap lever, go out at once: a handover right after has to know
		bool flapsChanged = AreFlapsClaimed() != m_bSentFlapsClaimed || (m_bFlapsClaimed && m_fFlapInput != m_fSentFlapLever);
		float now = GetGame().GetWorld().GetWorldTime() / 1000.0;
		float due = m_fNextSharePublish;
		if (flapsChanged)
			due -= SHARE_INTERVAL * 0.75;
		if (now < due)
			return;
		m_fNextSharePublish = now + SHARE_INTERVAL;
		m_bSentFlapsClaimed = m_bFlapsClaimed;
		m_fSentFlapLever = m_fFlapInput;

		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		array<float> zeros = {};
		array<float> angles = {};
		foreach (ADM_ControlSurface surface : surfaces)
		{
			zeros.Insert(surface.m_fZeroAngle);
			angles.Insert(surface.GetAngle());
		}

		bool changed = flapsChanged || Math.AbsFloat(m_fThrustInput - m_fSharedThrust) > 0.001 || m_bParkingBrakeInput != m_bSharedParkingBrake || m_bFlapsClaimed != m_bSharedFlapsClaimed || (m_bFlapsClaimed && m_fFlapInput != m_fSharedFlapLever) || zeros.Count() != m_aSharedSurfaceZero.Count() || angles.Count() != m_aSharedSurfaceAngle.Count();
		for (int i = 0; !changed && i < zeros.Count(); i++)
			changed = Math.AbsFloat(zeros[i] - m_aSharedSurfaceZero[i]) > 0.01 || Math.AbsFloat(angles[i] - m_aSharedSurfaceAngle[i]) > 0.05;
		if (!changed)
			return;

		if (!m_RplComponent || !m_RplComponent.IsProxy())
			SetSharedLevers(m_fThrustInput, m_bParkingBrakeInput, m_fFlapInput, m_bFlapsClaimed, zeros, angles);
		else
			Rpc(RpcAsk_ShareLevers, m_fThrustInput, m_bParkingBrakeInput, m_fFlapInput, m_bFlapsClaimed, zeros, angles);
	}

	// reliable: it is only sent when a lever moves (at most 5 a second), and a lost last message would leave the
	// server's engines at an old throttle for good
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ShareLevers(float thrust, bool parkingBrake, float flapLever, bool flapsClaimed, array<float> zeros, array<float> angles)
	{
		// it sends at most 5 a second; the burst is for those a slow connection delivers together
		if (!m_LeverLimit.TakeNow())
			return;
		// from a client: replicated to everyone, so it has to fit this aircraft
		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		if (!zeros || !angles || zeros.Count() != surfaces.Count() || angles.Count() != surfaces.Count() || !R3D_OwnerMoveCheck.IsUsableNumber(thrust) || !R3D_OwnerMoveCheck.IsUsableNumber(flapLever))
			return;
		foreach (int i, ADM_ControlSurface surface : surfaces)
		{
			if (!R3D_OwnerMoveCheck.IsUsableNumber(zeros[i]) || !R3D_OwnerMoveCheck.IsUsableNumber(angles[i]))
				return;
			zeros[i] = Math.Clamp(zeros[i], surface.m_fMinAngle, surface.m_fMaxAngle);
			angles[i] = Math.Clamp(angles[i], surface.m_fMinAngle, surface.m_fMaxAngle);
		}
		SetSharedLevers(Math.Clamp(thrust, -1, 1), parkingBrake, Math.Clamp(flapLever, -1, 1), flapsClaimed && m_bTrackFlaps, zeros, angles);
	}

	//! Server: store the shared levers and replicate them
	protected void SetSharedLevers(float thrust, bool parkingBrake, float flapLever, bool flapsClaimed, array<float> zeros, array<float> angles)
	{
		m_fSharedThrust = thrust;
		m_bSharedParkingBrake = parkingBrake;
		m_fSharedFlapLever = flapLever;
		m_bSharedFlapsClaimed = flapsClaimed;
		m_aSharedSurfaceZero.Copy(zeros);
		m_aSharedSurfaceAngle.Copy(angles);
		m_bSharedFromElsewhere = m_RplComponent && !m_RplComponent.IsOwner();
		Replication.BumpMe();
	}

	//! The angle the machine simulating the aircraft last shared for control surface i (in GetControlSurfaces order);
	//! false if it has not shared one
	bool GetSharedSurfaceAngle(int i, out float angle)
	{
		if (i < 0 || i >= m_aSharedSurfaceAngle.Count())
			return false;
		angle = m_aSharedSurfaceAngle[i];
		return true;
	}

	protected void OnSharedLeversReceived()
	{
		// echoes of what this machine published are the same values; anything else came from another seat
		m_bSharedFromElsewhere = !m_RplComponent || !m_RplComponent.IsOwner();
	}

	//------------------------------------------------------------------------------------------------
	//! A window takes the input now (R3D_ControlPanelDialog): let go of what is held, the levers stay
	void ReleaseHeldInputs()
	{
		if (IsControlActive())
			ClearHeldInputs();
	}

	//------------------------------------------------------------------------------------------------
	//! Held (spring-back) inputs back to neutral; the levers (throttle, flaps, parking brake) stay where they were
	protected void ClearHeldInputs()
	{
		m_fAileronInput = 0;
		m_fElevatorInput = 0;
		m_PitchStick.Reset();
		m_RollStick.Reset();
		m_StallGuard.Reset();
		m_fRudderInput = 0;
		m_fSteeringInput = 0;
		m_fSteeringAngle = 0;
		m_fWheelBrakeInput = 0;
		m_fHandBrakeInput = 0;
		m_fTrimModifierInput = 0;
		m_fSpeedBrakeInput = 0;
		m_bSpeedBrakeToggle = false;
		if (!m_bFlapsClaimed)
			m_fFlapInput = 0;	// a held flap switch: the flaps stop where they are
		m_fIdleGateStart = -1;
		m_ThrottleLever.Reset();
		if (m_DecoyTrigger)
			m_DecoyTrigger.Reset();
	}

	//------------------------------------------------------------------------------------------------
	//! This machine's player just got the controls: carry on from the levers and trim the last pilot left
	protected void AdoptSharedLevers()
	{
		if (!m_bSharedFromElsewhere)
			return;
		m_bSharedFromElsewhere = false;

		m_fThrustInput = Math.Clamp(m_fSharedThrust, ReverseLimit(), 1);
		m_bParkingBrakeInput = m_bSharedParkingBrake;
		if (m_bTrackFlaps)
		{
			// the autopilot's flaps go on as they were told; otherwise they stay where they are, whatever this machine's
			// own lever was last set to
			m_bFlapsClaimed = m_bSharedFlapsClaimed;
			m_fFlapInput = 0;
			if (m_bFlapsClaimed)
				m_fFlapInput = m_fSharedFlapLever;
			m_bSentFlapsClaimed = m_bFlapsClaimed;
			m_fSentFlapLever = m_fFlapInput;
		}
		array<ADM_ControlSurface> surfaces = {};
		GetControlSurfaces(surfaces);
		if (surfaces.Count() != m_aSharedSurfaceZero.Count() || surfaces.Count() != m_aSharedSurfaceAngle.Count())
			return;
		foreach (int i, ADM_ControlSurface surface : surfaces)
		{
			surface.m_fZeroAngle = m_aSharedSurfaceZero[i];
			surface.m_fCurAngle = m_aSharedSurfaceAngle[i];
		}
	}

	//------------------------------------------------------------------------------------------------
	override void EOnDiag(IEntity owner, float timeSlice)
	{
		super.EOnDiag(owner, timeSlice);
	
#ifdef WORKBENCH
		if (DiagMenu.GetBool(SCR_DebugMenuID.DEBUGUI_R3DCORE_AIRPLANES_SHOWINPUT))
		{
			DbgUI.Begin(string.Format("ADM_AirplaneInput: %1", owner.GetName()));
			DbgUI.Text(string.Format("m_fAileronInput: %1", m_fAileronInput));
			DbgUI.Text(string.Format("m_fElevatorInput: %1", m_fElevatorInput));
			DbgUI.Text(string.Format("m_fRudderInput: %1", m_fRudderInput));
			DbgUI.Text(string.Format("m_fThrustInput: %1", m_fThrustInput));
			DbgUI.Text(string.Format("m_fSpeedBrakeInput: %1", m_fSpeedBrakeInput));
			DbgUI.Text(string.Format("m_fFlapInput: %1", m_fFlapInput));
			DbgUI.Text(string.Format("m_bSpeedBrakeToggle: %1", m_bSpeedBrakeToggle));
			DbgUI.Text(string.Format("m_fSteeringInput: %1", m_fSteeringInput));
			DbgUI.Text(string.Format("m_fWheelBrakeInput: %1", m_fWheelBrakeInput));
			DbgUI.Text(string.Format("m_fHandBrakeInput: %1", m_fHandBrakeInput));
			DbgUI.Text(string.Format("m_bParkingBrakeInput: %1", m_bParkingBrakeInput));
			DbgUI.Text(string.Format("m_fTrimModifierInput: %1", m_fTrimModifierInput));
			DbgUI.Text(string.Format("m_fFOVZoom: %1", m_fFOVZoom));
			DbgUI.Text("");
			DbgUI.End();
		}
#endif
	}
}