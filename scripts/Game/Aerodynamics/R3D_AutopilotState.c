//! What the autopilot is doing
enum R3D_EAutopilotMode
{
	OFF,
	HOLD,	//!< fly a heading at an altitude
	ROUTE,	//!< fly through a list of points (x, z and altitude above sea level)
	ORBIT,	//!< circle a point
	LAND,	//!< fly onto a runway's final approach, down the glide path, flare, touch down and stop
	TAXI,	//!< on the ground: follow a path of points at taxi speed and stop on the last one
	TAKEOFF,	//!< on the runway: run-up, takeoff roll on the centreline, rotate, climb out, gear and flaps up, then HOLD
	AIM		//!< dive with the flight path on a point (EngageAim), pull out above a floor, then HOLD climbing
}

//! Where a takeoff has got to
enum R3D_ETakeoffPhase
{
	LINEUP,		//!< taxiing onto the centreline facing the takeoff direction (a turn on the runway end if need be)
	RUNUP,		//!< brakes held, takeoff flaps, power coming up
	ROLL,		//!< brakes off, full power, steering on the centreline
	ROTATE,		//!< at the rotation speed: nose up to the rotation attitude until the wheels leave the runway
	CLIMB,		//!< climbing out straight ahead: gear up, then flaps up; HOLD once at the clear height
	REJECTED	//!< too slow for the runway left: power off, reverse and brakes, stopped on the runway
}

//! Where a landing has got to
enum R3D_ELandPhase
{
	ENTRY,		//!< flying to the final approach gate
	FINAL,		//!< on the extended centreline: gear down, flaps, then the glide path
	FLARE,		//!< close to the runway: sink rate eased off, power to idle
	ROLLOUT,	//!< on the wheels: reverse thrust, brakes, nose wheel steering on the centreline
	STOPPED,	//!< stopped on the runway, parking brake set
	GOAROUND	//!< missed approach: full power, wings level, climbing straight ahead before turning back
}

class R3D_AutopilotStateClass : ScriptComponentClass
{
}

//! What the autopilot knows and was told: its settings, its state shared with the other machines, and helpers every flight phase uses.
//! One autopilot is one component, R3D_AutopilotComponent; it is built up in layers, a file each: state, aim, route, takeoff,
//! taxi, landing, and the component itself, which flies it frame by frame. Put R3D_AutopilotComponent on the aircraft, never a layer.
class R3D_AutopilotState : ScriptComponent
{
	[Attribute("0", desc: "Rudder learnt a second (0..1) per degree the takeoff run is off the centreline aim point, and per degree of sideslip in the air: takes out the steady swing of propellers (ADM_EngineComponent m_ePropRotation) or of a failed engine. 0: none of this; the rudder of the takeoff run, of the flare (m_fDecrabHeight) and of an AIM dive (m_fAimRudderGain) are set on their own", category: "Controls")]
	protected float m_fRudderTrimRate;

	[Attribute("0", UIWidgets.EditBox, "Weight the landing speeds are set for, kg; 0: the prefab's physics mass (empty). Heavier flies faster by sqrt(mass / this)", category: "Landing")]
	protected float m_fReferenceMass;

	[Attribute("0", UIWidgets.CheckBox, "Speeds are airspeeds: rotation, the takeoff reject check and the speed the throttle holds (with its height-for-speed term) use the equivalent airspeed (ground speed plus the flight model's wind, corrected for air density), so a headwind lifts off sooner, a tailwind and a high airfield later. Off: ground speed (the old behaviour)", category: "Takeoff")]
	protected bool m_bAirspeedSpeeds;

	[Attribute("0", UIWidgets.EditBox, "Flaps up from the takeoff setting only from this speed on, at the reference weight, km/h (heavier needs more by sqrt(mass / reference)). Set it above the clean wing's stall, or a heavy aircraft sinks as they come in. 0: by the wing's stall margin alone", category: "Takeoff")]
	protected float m_fFlapsUpSpeed;

	[Attribute("0", UIWidgets.EditBox, "Fastest climb above the flaps-up height while still gaining m_fFlapsUpSpeed, m/s (not with higher ground ahead). 0: m_fMaxClimb", category: "Takeoff")]
	protected float m_fFlapsUpClimb;

	[Attribute("45", UIWidgets.EditBox, "Largest bank angle, degrees", category: "Limits")]
	protected float m_fMaxBank;

	[Attribute("6", UIWidgets.EditBox, "Fastest climb, m/s", category: "Limits")]
	protected float m_fMaxClimb;

	[Attribute("400", UIWidgets.EditBox, "Speed when none is given, km/h", category: "Defaults")]
	protected float m_fCruiseSpeed;

	[Attribute("50", UIWidgets.EditBox, "Height the flight path keeps over the ground ahead (trees and buildings are not seen: allow for them), metres", category: "Terrain")]
	protected float m_fTerrainClearance;

	[Attribute("25", UIWidgets.EditBox, "Ground ahead looked at for the terrain floor, seconds of flight", category: "Terrain")]
	protected float m_fTerrainLookAhead;

	[Attribute("0", UIWidgets.EditBox, "Speed the pitch gain, damping and elevator trim rate are set for, km/h. The elevator's power grows with the square of the speed, so away from it they are scaled by (this / speed)^2, within the two limits below; without it, gains that fly the approach well swing the nose at top speed. 0 = off (fixed gains, as before)", category: "Gains")]
	protected float m_fGainRefSpeed;

	[Attribute("0.2", UIWidgets.EditBox, "Pitch gain scaling never below this share (fast)", category: "Gains")]
	protected float m_fGainMinScale;

	[Attribute("1", UIWidgets.EditBox, "Pitch gain scaling never above this share (slow, below the reference speed)", category: "Gains")]
	protected float m_fGainMaxScale;

	[Attribute("0.04", UIWidgets.EditBox, "Aileron per degree of bank error", category: "Gains")]
	protected float m_fRollGain;

	[Attribute("0.03", UIWidgets.EditBox, "Aileron per degree a second of roll rate (damping)", category: "Gains")]
	protected float m_fRollDamping;

	[Attribute("0", UIWidgets.EditBox, "Aileron trim learnt while the bank stays off the wanted one, per degree and second: holds the wings against an uneven load (try 0.004). Without it the heavy wing keeps the aircraft banked and it drifts off the approach. 0: none", category: "Gains")]
	protected float m_fAileronTrimRate;

	[Attribute("0.5", UIWidgets.EditBox, "Largest aileron input", category: "Gains")]
	protected float m_fMaxAileron;

	// commands: set on the authority, flown by the machine simulating the aircraft
	// (where it is going is sent to that machine only: the others only need the mode)
	[RplProp()]
	protected R3D_EAutopilotMode m_eMode;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fAltitude;		// above sea level, metres
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fSpeed;			// km/h
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected ref array<vector> m_aRoute = {};	// ROUTE: x, altitude above sea level, z
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected int m_iRouteIndex;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected vector m_vRwyThreshold;	// LAND: runway threshold on the centreline (y: runway elevation)
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fRwyTouchdown;	// LAND: where the wheels should touch, metres past the threshold (0: the aircraft's own aim point)
	[RplProp()]
	protected int m_iTaxiSeq;			// bumped by every taxi command: the simulating owner starts it afresh
	[RplProp()]
	protected int m_iTakeoffSeq;		// bumped by every takeoff command
	[RplProp()]
	protected bool m_bAimPulling;		// AIM: the simulating machine started the pull-out (as the authority knows it)
	protected float m_fAimRudderTrim;		// rudder the AIM dive has learnt for a steady sideslip (wind, asymmetric stores)
	protected float m_fAimSlip;				// last sideslip the AIM dive measured, deg (flight path right of the nose)
	protected float m_fAimBankBias;		// AIM: learnt bank that holds the ground track on the point (a steady sideways pull, e.g. uneven stores)
	protected float m_fAimBias;			// learnt pitch offset that holds the flight path on the line (the pitch loop's own error)
	protected vector m_vTaxiFrom;		// where the aircraft was when the taxi began (start of the path)
	protected bool m_bTakeoffFlapsOut;	// takeoff flaps set and not yet taken up (an aircraft without m_fFlapsUpSpeed)
	protected bool m_bFlapsWait;		// flaps still out, but too low (or diving) to take them up: no shallow climb for them
	// queued next commands (authority only)
	protected ref R3D_AirfieldData m_NextTaxiAirfield;
	protected int m_iTaxiTurnSide;		// simulating machine: turning round at the start of the taxi to this side (1 right, -1 left, 0 the nearer)
	protected ref R3D_AirfieldRunway m_NextTakeoffRunway;
	protected bool m_bUpset;			// rolling wings level before any pull (see the bank loop)
	protected float m_fRwyWidth;		// LAND (authority): runway width, m (0: not known; no turn at the runway's end)
	protected ref R3D_AirfieldData m_EndTurnAirfield;	// turning at the runway's end: then on to this node
	protected ref R3D_AirfieldRunway m_EndTurnTakeoff;	// and the takeoff queued behind that taxi
	protected bool m_bInitialClimb;		// lifted off, below the initial climb height: the attitude is held here

	// landing (on the simulating machine)
	protected R3D_ELandPhase m_eLandPhase;
	protected bool m_bGlideCaptured;
	protected float m_fGlideAlt;
	protected float m_fAlongRunway;		// metres past the threshold
	protected float m_fOffCentreline;	// metres, + right of it
	protected float m_fWheelAGL;		// wheels above the ground, metres
	[RplProp()]
	protected int m_iLandingSeq;		// bumped by every landing command: the simulating owner starts the landing afresh
	protected bool m_bStopSent;			// owner (client): told the authority the landing stopped
	[RplProp()]
	protected bool m_bNoBoarding;		// an AI-only flight (e.g. a supply flight): players cannot get in
	protected bool m_bGmFuelSet;		// server only, stays with this aircraft when its flight plan is cleared
	protected bool m_bMarginLogged;	// the approach's stall-margin speed was logged (once a landing)
	protected float m_fMarginSpeed;		// km/h added to the approach speed for the stall margin

	protected ADM_AirplaneControllerComponent m_Controller;
	protected ADM_AirplaneInput m_Input;
	protected RplComponent m_Rpl;
	protected SCR_DamageManagerComponent m_Damage;

	// controller state (on the simulating machine)
	protected float m_fPitchTrim = 2;
	protected vector m_vLastNoseAxis;	// body axes last update (body rates in an upset)
	protected float m_fRollBodySign;	// body roll rate to the Euler roll rate's sign (learnt in level flight)
	protected float m_fRollRate;
	protected bool m_bFlying;			// flew last frame (state above is current)
	protected float m_fTerrainFloor;	// lowest altitude the flight path keeps now, above sea level
	protected float m_fWantBank;
	protected float m_fWantAltitude;
	protected float m_fRawFloor;
	protected float m_fClimbWant;
	protected float m_fPitchWant;
	protected float m_fElevator;
	protected float m_fElevatorTrim;	// steady elevator found for the attitude (integrator)
	protected float m_fElevatorHand;	// the smoothed part of the stick (attitude error and trim); the damping goes on top
	protected float m_fAileronTrim;	// steady aileron learnt against a pull to one side (m_fAileronTrimRate)
	protected static const float RUDDER_TRIM_MAX = 1;	// most rudder learnt, share of the pedal travel: an outer engine out takes nearly all of it at low speed
	protected static const float SLIP_RUDDER = 0.04;	// rudder per degree of SwingNow on top of the learnt part
	protected float m_fRudderNow;	// rudder sent last, + right (kept with m_fRudderTrimRate only)
	protected float m_fRudderTrim;	// steady rudder learnt against a pull to one side (m_fRudderTrimRate), + right
	protected float m_fStallMargin = 30;
	protected float m_fTurnRate;		// degrees a second, + right
	protected ADM_FixedWingSimulation m_Sim;

	//------------------------------------------------------------------------------------------------
	//! Speeds for the same lift at the current weight: sqrt(mass / reference mass), 0.8 .. 1.6
	float WeightFactor()
	{
		IEntity owner = GetOwner();
		if (m_fReferenceMass <= 0 || !owner.GetPhysics())
			return 1;
		return Math.Clamp(Math.Sqrt(owner.GetPhysics().GetMass() / m_fReferenceMass), 0.8, 1.6);
	}

	//------------------------------------------------------------------------------------------------
	// Commands (authority only: the server, or the single player game)

	//! True where the commands can be given
	bool IsAuthority()
	{
		return !m_Rpl || !m_Rpl.IsProxy();
	}

	protected float MassKg()
	{
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return 1;
		return ph.GetMass();
	}

	// Reports of the simulating owner (a client). The server takes one once the aircraft is, by what it knows itself, where
	// the report says; until then (the movement may still be on its way) it waits, and a newer command makes it void.
	protected ref R3D_CallLimit m_ReportLimit = new R3D_CallLimit(5, 20);
	static const float REPORT_AGAIN = 3;	// s after which the simulating owner repeats a report nothing came of

	protected float Seconds()
	{
		return GetOwner().GetWorld().GetWorldTime() * 0.001;
	}

	//! Which command of its kind runs
	protected int SeqOf(R3D_EAutopilotMode mode)
	{
		if (mode == R3D_EAutopilotMode.TAXI)
			return m_iTaxiSeq;
		if (mode == R3D_EAutopilotMode.TAKEOFF)
			return m_iTakeoffSeq;
		return m_iLandingSeq;
	}

	//! Simulating owner (a client): report now? Again every few seconds, until the server has moved on
	protected bool MayReport(bool reported)
	{
		float now = Seconds();
		if (reported && now - m_fReportSentAt < REPORT_AGAIN)
			return false;
		m_fReportSentAt = now;
		return true;
	}
	protected float m_fReportSentAt;

	//! Authority: players cannot get into this aircraft (AI-only flights such as supply flights); replicated
	void SetNoBoarding(bool noBoarding)
	{
		if (!Replication.IsServer())
			return;
		m_bNoBoarding = noBoarding;
		Replication.BumpMe();
	}

	bool IsNoBoarding()
	{
		return m_bNoBoarding;
	}

	void MarkGmFuelSet() { m_bGmFuelSet = true; }
	bool HasGmFuelSetting() { return m_bGmFuelSet; }

	//! A fresh command: nothing queued behind the command it replaces is carried over (a landing replaced by one at
	//! another airfield went on to taxi toward the first airfield's node)
	protected void ClearQueued()
	{
		m_NextTaxiAirfield = null;
		m_NextTakeoffRunway = null;
		m_EndTurnAirfield = null;
		m_EndTurnTakeoff = null;
	}

	//! A player in the pilot seat moved the stick, pedals or throttle well past the centre while this was flying
	//! (ADM_AirplaneInput): the autopilot lets go, here or (from the player's machine) on the authority
	void PilotTookOver()
	{
		if (m_eMode == R3D_EAutopilotMode.OFF)
			return;
		Print("R3D_AutopilotComponent: the pilot took the controls: autopilot off", LogLevel.NORMAL);
		if (IsAuthority())
			Disengage();
		else
		{
			int mode = m_eMode;
			m_eMode = R3D_EAutopilotMode.OFF;	// stop flying here at once; the authority's reply confirms it
			Rpc(RpcAsk_PilotTookOver, mode);
		}
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_PilotTookOver(int mode)
	{
		// (not a newer engagement a late request would cut off), and only for a player awake at the controls
		Vehicle vehicle = Vehicle.Cast(GetOwner());
		if (m_eMode != mode)
			return;
		if (m_ReportLimit.TakeNow() && vehicle && R3D_CrewAccess.IsFit(vehicle.GetPilot()))
			Disengage();
		else
			Rpc(RpcDo_StillEngaged, mode);
	}

	//! Simulating owner: the server did not take the hand-over, so the command it let go of still runs
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_StillEngaged(int mode)
	{
		if (m_eMode == R3D_EAutopilotMode.OFF)
			m_eMode = mode;
	}

	//! Leave the controls where they are and stop flying
	void Disengage()
	{
		if (!IsAuthority())
			return;
		m_eMode = R3D_EAutopilotMode.OFF;
		m_NextTaxiAirfield = null;
		m_NextTakeoffRunway = null;
		Replication.BumpMe();
		R3D_AutopilotPanelComponent panel = R3D_AutopilotPanelComponent.Cast(GetOwner().FindComponent(R3D_AutopilotPanelComponent));
		if (panel)
			panel.ForgetPresets();
	}

	//! Change the altitude (above sea level) and speed (km/h; 0 to keep it) of whatever is being flown
	void SetTargets(float altitude, float speedKmh = 0)
	{
		if (!IsAuthority())
			return;
		m_fAltitude = altitude;
		if (speedKmh > 0)
			m_fSpeed = speedKmh;
		Replication.BumpMe();
	}

	//! Radius of a level turn at the largest bank angle, metres
	float TurnRadius(float speedKmh)
	{
		float v = speedKmh / 3.6;
		float bank = m_fMaxBank;
		if (m_eMode == R3D_EAutopilotMode.LAND)
		{
			float wf = WeightFactor();
			bank /= Math.Max(wf * wf, 1);	// the landing's gentler turns when heavy
		}
		return v * v / (9.81 * Math.Tan(Math.Clamp(bank, 5, 80) * Math.DEG2RAD));
	}

	protected void SetSpeed(float speedKmh)
	{
		if (speedKmh > 0)
			m_fSpeed = speedKmh;
		else if (m_fSpeed <= 0)
			m_fSpeed = m_fCruiseSpeed;
	}

	//------------------------------------------------------------------------------------------------
	// State

	R3D_EAutopilotMode GetMode()
	{
		return m_eMode;
	}

	//! Authority or owner: the altitude commanded, metres above sea level
	float GetTargetAltitude()
	{
		return m_fAltitude;
	}

	//! Authority or owner: the speed commanded, km/h
	float GetTargetSpeed()
	{
		return m_fSpeed;
	}

	bool IsEngaged()
	{
		return m_eMode != R3D_EAutopilotMode.OFF;
	}

	//! Altitude the autopilot is flying to now (the commanded one, or higher over high ground), above sea level
	float GetWantedAltitude()
	{
		return m_fWantAltitude;
	}

	//! Lowest altitude the flight path keeps over the ground ahead, above sea level
	//! Pitch the loop is flying to, degrees (for tests and displays)
	float GetPitchWant()
	{
		return m_fPitchWant;
	}

	//! Elevator commanded, -1 push .. 1 pull
	float GetElevatorCommand()
	{
		return m_fElevator;
	}

	float GetTerrainFloor()
	{
		return m_fTerrainFloor;
	}

	protected int StallSection()
	{
		if (!m_Sim)
			return -1;
		return m_Sim.GetStallSection();
	}

	string DebugState()
	{
		if (m_eMode == R3D_EAutopilotMode.LAND)
			return string.Format("LAND %1, along %2 m, off %3 m, wheels %4 m, glide %5 (alt %6), want alt %7, speed %8, bank %9", typename.EnumToString(R3D_ELandPhase, m_eLandPhase), m_fAlongRunway.ToString(-1, 0), m_fOffCentreline.ToString(-1, 1), m_fWheelAGL.ToString(-1, 1), m_bGlideCaptured, m_fGlideAlt.ToString(-1, 0), m_fWantAltitude.ToString(-1, 0), m_fSpeed.ToString(-1, 0), m_fWantBank.ToString(-1, 1)) + string.Format(", climb want %1, pitch want %2 (trim %3), stall margin %4 (section %5, +%6 km/h), elev %7", m_fClimbWant.ToString(-1, 1), m_fPitchWant.ToString(-1, 1), m_fPitchTrim.ToString(-1, 2), m_fStallMargin.ToString(-1, 1), StallSection(), m_fMarginSpeed.ToString(-1, 0), m_fElevator.ToString(-1, 2));
		return string.Format("mode %1, point %2/%3, want alt %4 (cmd %5, floor %6 raw %7), speed %8, bank %9", typename.EnumToString(R3D_EAutopilotMode, m_eMode), m_iRouteIndex, m_aRoute.Count(), m_fWantAltitude.ToString(-1, 0), m_fAltitude.ToString(-1, 0), m_fTerrainFloor.ToString(-1, 0), m_fRawFloor.ToString(-1, 0), m_fSpeed.ToString(-1, 0), m_fWantBank.ToString(-1, 1)) + string.Format(", climb want %1, pitch want %2 (trim %3), turn %4 deg/s, stall margin %5", m_fClimbWant.ToString(-1, 1), m_fPitchWant.ToString(-1, 1), m_fPitchTrim.ToString(-1, 2), m_fTurnRate.ToString(-1, 1), m_fStallMargin.ToString(-1, 1));
	}

	//------------------------------------------------------------------------------------------------
	//! This machine flies the aircraft: it simulates it and no player here has the controls
	protected bool FliesHere()
	{
		if (m_eMode == R3D_EAutopilotMode.OFF || !m_Input || !m_Controller)
			return false;
		if (m_Rpl && !m_Rpl.IsOwner())
			return false;
		// (a player in the pilot seat does not stop it: ADM_AirplaneInput keeps their axes off it until they take
		// the controls, which switches it off. Letting go on the seating alone handed a climbing aircraft to whatever
		// the mouse did, and it broke up at 3.8 g)
		if (m_Damage && m_Damage.GetState() == EDamageState.DESTROYED)
			return false;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Fastest climb now, m/s: with the takeoff flaps still out above the flaps-up height a shallower one if the aircraft
	//! sets it, so the speed to take them up is gained (not with higher ground ahead)
	protected float MaxClimb(bool lowOrLanding, float height)
	{
		if (m_fFlapsUpSpeed > 0 && m_fFlapsUpClimb > 0 && !lowOrLanding && !m_bFlapsWait && m_fTerrainFloor < height && m_Input.AreFlapsClaimed())
			return Math.Min(m_fMaxClimb, m_fFlapsUpClimb);
		return m_fMaxClimb;
	}

	//! Sideslip, degrees, the air from the right positive; 0 while too slow to tell
	protected float SlipNow(IEntity owner, vector vel)
	{
		vector air = vel;
		if (m_Sim)
			air += m_Sim.GetWindVector();	// (the simulation adds the wind the same way)
		air = owner.VectorToLocal(air);
		if (air[2] < 20)
			return 0;
		return Math.Atan2(air[0], air[2]) * Math.RAD2DEG;
	}

	//! How far the rudder is off, degrees, + right rudder wanted: the sideslip, less the turn the bank does not account for,
	//! degrees a second. (After an engine failure the low wing and the swinging nose cancel out in the sideslip alone.)
	protected float SwingNow(IEntity owner, vector vel, float roll)
	{
		vector air = vel;
		if (m_Sim)
			air += m_Sim.GetWindVector();
		float speed = Math.Max(air.Length(), 20);
		float turn = m_fTurnRate - 9.81 * Math.Tan(Math.Clamp(roll, -60, 60) * Math.DEG2RAD) / speed * Math.RAD2DEG;
		return SlipNow(owner, vel) - Math.Clamp(turn, -10, 10);
	}

	//! Rudder trim: learnt per degree the nose or the airflow is off to one side; asked: the rudder this asks for
	//! in all, + right. Not wound further into a stop the pedals are already at.
	protected void UpdateRudderTrim(float off, float asked, float timeSlice)
	{
		if (m_fRudderTrimRate <= 0 || (asked >= 1 && off > 0) || (asked <= -1 && off < 0))
			return;
		m_fRudderTrim = Math.Clamp(m_fRudderTrim + Math.Clamp(off, -5, 5) * m_fRudderTrimRate * timeSlice, -RUDDER_TRIM_MAX, RUDDER_TRIM_MAX);
	}

	//! Aileron trim: learnt in the air, not while rolling into a turn (far off the wanted bank and still rolling; far
	//! off it but steady is a load the stick alone can't lift, so that is learnt), kept through the flare until the wheels
	//! touch. (Its own function: the flying one is at the script compiler's 64 local variables.)
	protected void UpdateAileronTrim(float bankErr, float rollScale, bool learn, float timeSlice)
	{
		// (the wheels' height is only kept up to date in a landing here; the takeoff run clears the trim itself)
		if (m_fAileronTrimRate <= 0 || (m_eMode == R3D_EAutopilotMode.LAND && m_fWheelAGL < 0.1))
		{
			m_fAileronTrim = 0;
			return;
		}
		if (!learn)
			return;
		// not wound further into a stop the stick is already at (what is asked of it, with and without the damping: the
		// smoothed stick only creeps up to the stop)
		float gain = rollScale;
		if (m_eMode == R3D_EAutopilotMode.TAKEOFF && m_bInitialClimb)
			gain = 1;	// flown on the unscaled roll gains
		float asked = bankErr * m_fRollGain * gain + m_fAileronTrim;
		float damping = m_fRollRate * m_fRollDamping * gain;
		if (bankErr > 0 && Math.Max(asked, asked - damping) >= m_fMaxAileron)
			return;
		if (bankErr < 0 && Math.Min(asked, asked - damping) <= -m_fMaxAileron)
			return;
		if (Math.AbsFloat(bankErr) > 15 && Math.AbsFloat(m_fRollRate) > 3)
			return;
		m_fAileronTrim = Math.Clamp(m_fAileronTrim + Math.Clamp(bankErr, -15, 15) * m_fAileronTrimRate * rollScale * timeSlice, -m_fMaxAileron, m_fMaxAileron);
	}

	//------------------------------------------------------------------------------------------------
	//! Share of the set pitch gains to use at this speed: (m_fGainRefSpeed / speed)^2 within the limits, 1 when off
	//! The speed the autopilot flies by, km/h: with m_bAirspeedSpeeds the equivalent airspeed (the speed through the
	//! air, ground velocity plus the flight model's wind, x sqrt(density / sea-level density): what the wing feels, so
	//! a high airfield rotates at a higher ground speed), else kmh, the ground speed
	float FlownKmh(vector vel, float kmh)
	{
		if (!m_bAirspeedSpeeds || !m_Sim)
			return kmh;
		return (vel + m_Sim.GetWindVector()).Length() * 3.6 * EasFactor();
	}

	//! Equivalent over true airspeed, sqrt(density / sea-level density), with m_bAirspeedSpeeds; else 1 (speeds are ground speeds)
	float EasFactor()
	{
		if (!m_bAirspeedSpeeds || !m_Sim)
			return 1;
		return EasFactorAt(m_Sim.GetAltitude());
	}

	//! The same conversion for planning at the station altitude before takeoff.
	float EasFactorAt(float altitude)
	{
		if (!m_bAirspeedSpeeds || !m_Sim)
			return 1;
		float sigma = ADM_InternationalStandardAtmosphere.GetValue(altitude, ADM_ISAProperties.Density) / 1.225;
		return Math.Sqrt(Math.Max(sigma, 0.01));
	}

	protected bool m_bStallLatched;	// stall recovery on (released 1 deg inside the stall)
	protected float m_fUnstableFor;	// how long the approach has been unstable (StableReason), s
	protected bool m_bMarginFresh;	// this step's stall margin is the first after a break (engaged, or a new owner)	// how long the margin has been inside the warning margin, s
	protected float m_fProbeElevator;	// the elevator then (held, plus the pulse)

	float PitchGainScale(float kmh)
	{
		if (m_fGainRefSpeed <= 0)
			return 1;
		float r = m_fGainRefSpeed / Math.Max(kmh, 50);
		return Math.Clamp(r * r, m_fGainMinScale, m_fGainMaxScale);
	}

	//! value moved toward target by at most step
	protected static float Slew(float value, float target, float step)
	{
		if (target > value)
			return Math.Min(value + step, target);
		return Math.Max(value - step, target);
	}

	//------------------------------------------------------------------------------------------------
	//! Highest ground the aircraft may fly over soon, plus the clearance. Probes the straight track ahead, the curved
	//! path it is turning onto (present turn rate), and both sides at half a turn radius, the ground a turn either
	//! way would cross: a straight-ahead look misses the hill on the inside of a turn.
	protected float TerrainFloor(IEntity owner, vector pos, vector vel)
	{
		BaseWorld world = owner.GetWorld();
		vector dir = vel;
		dir[1] = 0;
		float speed = dir.Length();
		if (speed < 10)
		{
			dir = owner.GetTransformAxis(2);
			dir[1] = 0;
			speed = 10;
		}
		dir.Normalize();
		vector side = Vector(dir[2], 0, -dir[0]);	// right of the track
		float spread = Math.Clamp(TurnRadius(speed * 3.6) * 0.5, 150, 600);
		float heading = Math.Atan2(dir[0], dir[2]);
		float turn = m_fTurnRate * Math.DEG2RAD;
		const int STEPS = 16;
		float dt = m_fTerrainLookAhead / STEPS;
		float highest = world.GetSurfaceY(pos[0], pos[2]);
		vector curved = pos;
		for (int i = 1; i <= STEPS; i++)
		{
			float t = dt * i;
			// straight on, with a probe either side
			vector p = pos + dir * (speed * t);
			highest = Math.Max(highest, world.GetSurfaceY(p[0], p[2]));
			vector l = p - side * spread;
			vector r = p + side * spread;
			highest = Math.Max(highest, world.GetSurfaceY(l[0], l[2]));
			highest = Math.Max(highest, world.GetSurfaceY(r[0], r[2]));
			// along the turn being flown
			if (Math.AbsFloat(m_fTurnRate) > 0.5)
			{
				float h = heading + turn * (t - dt * 0.5);
				curved = curved + Vector(Math.Sin(h), 0, Math.Cos(h)) * (speed * dt);
				highest = Math.Max(highest, world.GetSurfaceY(curved[0], curved[2]));
			}
		}
		// the sea is level 0
		return Math.Max(highest, 0) + m_fTerrainClearance;
	}

	//! See R3D_AutopilotRoute
	void EngageHold(float heading, float altitude, float speedKmh = 0)
	{
	}

	//! See R3D_AutopilotComponent
	protected void HoldReport(R3D_EAutopilotMode mode, int seq, bool rejected = false)
	{
	}

	//! See R3D_AutopilotComponent
	protected void TryReport()
	{
	}

	//! See R3D_AutopilotTaxi
	protected bool StartAfterEndTurn()
	{
		return false;
	}

	//! See R3D_AutopilotLanding
	protected void RunwayAxes(out vector dir, out vector right)
	{
	}

	//! See R3D_AutopilotLanding
	protected void RetractGear()
	{
	}
}
