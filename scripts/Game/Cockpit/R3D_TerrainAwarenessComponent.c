//------------------------------------------------------------------------------------------------
//! Terrain awareness and warning state, published in the vehicle signal TAWSState
enum R3D_ETAWSState
{
	NONE,		//!< nothing ahead
	SINK_RATE,	//!< caution: descending fast close to the ground
	TERRAIN,	//!< caution: the present flight path reaches the ground ahead
	PULL_UP,	//!< warning: pull up now or the escape manoeuvre will not clear the ground
	FLY_UP,		//!< the automatic fly-up has the controls
	INHIBITED	//!< no power, on the ground, too slow or switched off
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Terrain awareness and warning (TAWS) with an automatic fly-up, from ray traces down and ahead")]
class R3D_TerrainAwarenessComponentClass : R3D_AircraftFrameComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Terrain awareness and warning system (TAWS) with an automatic ground collision avoidance fly-up for ADM aircraft.
//!
//! Sensing, a few times a second: one ray straight down gives the height above whatever is below (ground, trees,
//! buildings; vehicle signal RadarAltitude, metres), and a fan of rays ahead along the ground track, at several angles
//! from above the horizon to steeply below it and a few degrees either side, finds points of the landscape ahead. Each
//! hit is a terrain point at a distance along the track and a height.
//!
//! Prediction, against those points:
//!  - the present flight path, straight on (TERRAIN caution when it comes within the clearance in m_fCautionTime),
//!  - the escape manoeuvre: after a reaction time, roll wings level, then pull at m_fRecoveryG until climbing at
//!    m_fClimbAngle. PULL UP when, with the pilot's reaction time, it would no longer clear the ground by m_fClearance;
//!    the automatic fly-up takes the controls when, with the system's own short reaction time, it would no longer clear
//!    it by m_fFlyUpBuffer, and gives them back once the aircraft climbs clear.
//!  - descent rate against height (SINK RATE caution), with the gear up.
//! With the gear down the warnings only cover a hard impact (landing is not a terrain conflict).
//!
//! Every machine with a player computes the warnings from its own view of the aircraft (local signals TAWSState,
//! TAWSTime, RadarAltitude; nothing is replicated); the fly-up acts where the aircraft is simulated (the pilot's machine).
//! The fly-up is switched off while the vehicle signal TAWSAutoOff is 1 (e.g. R3D_SignalToggleAction in the cockpit).
class R3D_TerrainAwarenessComponent : R3D_AircraftFrameComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Automatic fly-up: take the controls when the escape manoeuvre is about to stop clearing the ground")]
	protected bool m_bAutoFlyUp;

	[Attribute("5", UIWidgets.Slider, "Sensor and prediction updates per second", "1 20 1")]
	protected float m_fUpdateRate;

	[Attribute("30", UIWidgets.Slider, "Look-ahead time along the flight path, seconds", "5 60 1")]
	protected float m_fLookAheadTime;

	[Attribute("1000", UIWidgets.EditBox, "Shortest forward ray length, metres")]
	protected float m_fMinRange;

	[Attribute("6000", UIWidgets.EditBox, "Longest forward ray length, metres")]
	protected float m_fMaxRange;

	[Attribute("3000", UIWidgets.EditBox, "Down ray length (radar altimeter range), metres")]
	protected float m_fDownRange;

	[Attribute("", UIWidgets.EditBox, "Forward ray angles above (+) and below (-) the horizon, degrees (empty: 15 8 3 0 -2 -4 -7 -11 -16 -24 -35 -50)")]
	protected ref array<float> m_aRayElevations;

	[Attribute("4", UIWidgets.EditBox, "Rays swept per update: the rays close to the flight path are cast on every update, the rest of the fan (higher, lower, the sides) this many at a time in turn, their last hits kept for m_fHitKeepTime. 0: every ray on every update")]
	protected int m_iSweepRays;

	[Attribute("1.2", UIWidgets.EditBox, "Seconds a swept ray's last hit is kept (the terrain stays where it was found)")]
	protected float m_fHitKeepTime;

	[Attribute("12", UIWidgets.EditBox, "Side rays: degrees either side of the ground track (0: none)")]
	protected float m_fSideAzimuth;

	[Attribute("", UIWidgets.EditBox, "Side ray angles above (+) and below (-) the horizon, degrees (empty: 3 0 -4 -11 -24)")]
	protected ref array<float> m_aSideElevations;

	[Attribute("45", UIWidgets.EditBox, "Clearance the escape manoeuvre must keep over the ground (PULL UP below it) and the flight path must keep (TERRAIN), metres")]
	protected float m_fClearance;

	[Attribute("20", UIWidgets.EditBox, "Clearance under which the automatic fly-up takes the controls, metres")]
	protected float m_fFlyUpBuffer;

	[Attribute("25", UIWidgets.EditBox, "TERRAIN caution when the flight path straight on comes within the clearance in this time, seconds")]
	protected float m_fCautionTime;

	[Attribute("2", UIWidgets.EditBox, "Pilot reaction time assumed for the PULL UP warning, seconds")]
	protected float m_fPilotDelay;

	[Attribute("0.3", UIWidgets.EditBox, "Fly-up reaction time, seconds")]
	protected float m_fAutoDelay;

	[Attribute("2", UIWidgets.EditBox, "Load factor of the escape pull-up, g")]
	protected float m_fRecoveryG;

	[Attribute("30", UIWidgets.EditBox, "Roll rate to wings level in the escape manoeuvre, degrees a second")]
	protected float m_fRollRate;

	[Attribute("8", UIWidgets.EditBox, "Climb angle the escape pull-up ends at, degrees")]
	protected float m_fClimbAngle;

	[Attribute("35", UIWidgets.EditBox, "Inhibited below this speed, m/s")]
	protected float m_fMinSpeed;

	[Attribute("1", UIWidgets.EditBox, "Descent rate the SINK RATE caution, and the PULL UP that follows it, allow: times the limit for transports (4 m/s and 0.05 m/s more per metre of height). An aircraft that dives on purpose needs about 4; the escape manoeuvre still warns in time")]
	protected float m_fSinkRateScale;

	[Attribute("6", UIWidgets.EditBox, "Gear down: warn only for an impact faster than this descent rate, m/s")]
	protected float m_fGearDownSink;

	[Attribute("1", UIWidgets.ComboBox, "Elevator input that raises the nose: 1 or -1", "", ParamEnumArray.FromEnum(R3D_ETAWSSign))]
	protected int m_iPullSign;

	[Attribute("1", UIWidgets.ComboBox, "Aileron input that rolls right: 1 or -1", "", ParamEnumArray.FromEnum(R3D_ETAWSSign))]
	protected int m_iRollRightSign;

	[Attribute("10", UIWidgets.EditBox, "No automatic fly-up for this long after leaving the ground, seconds")]
	protected float m_fTakeoffInhibit;

	[Attribute("0.5", UIWidgets.EditBox, "Fly-up: elevator per g of load factor error")]
	protected float m_fFlyUpGain;

	[Attribute("3", UIWidgets.EditBox, "Fly-up: angle of attack margin to the stall, degrees, under which the pull eases (none: a push)")]
	protected float m_fFlyUpStallMargin;

	[Attribute("", UIWidgets.EditBox, "SoundComponent event played (repeatedly) for the PULL UP warning and the fly-up; empty for none")]
	protected string m_sWarningSound;

	[Attribute("", UIWidgets.EditBox, "SoundComponent event played (repeatedly) for the TERRAIN and SINK RATE cautions; empty for none")]
	protected string m_sCautionSound;

	[Attribute("1.5", UIWidgets.EditBox, "Seconds between repeats of the warning or caution sound")]
	protected float m_fSoundRepeat;

	[Attribute("0", UIWidgets.CheckBox, "Draw the rays, hits and predicted paths (diag builds)")]
	protected bool m_bDebugDraw;

	protected R3D_ETAWSState m_eState = R3D_ETAWSState.INHIBITED;
	protected bool m_bLocalAboard;			// the local player is in this aircraft (machines that do not fly it)
	protected float m_fNextAboardCheck;
	protected float m_fRadarAlt = -1;
	protected float m_fTimeToConflict = -1;
	protected float m_fPilotClearance = 1e9;
	protected float m_fAutoClearance = 1e9;
	protected bool m_bFlyingUp;
	protected float m_fFlyUpClearSince = -1;
	protected float m_fFlyUpElevator;
	protected float m_fFlyUpAileron;
	protected float m_fElevTrim;
	protected float m_fLastRoll;
	protected float m_fLastGroundTime = -1e9;
	protected float m_fLastGearDownTime = -1e9;	// last update with the gear down (a go-around raises it low and climbing)
	protected float m_fFlyUpPullShare = 1;	// the fly-up's stall limiter: drops at once, recovers over half a second
	protected float m_fFlyUpPull;	// the fly-up's lagged stick, pull terms
	protected const float FLYUP_STICK_LAG = 0.25;	// seconds
	protected float m_fNextUpdate;
	protected float m_fNextSound;
	protected float m_fBoundRadius = 20;
	protected ref TraceParam m_TraceParam = new TraceParam();
	// the fan, one entry per ray: azimuth and elevation (degrees), its last hit (world) and when (-1: none)
	protected ref array<float> m_aRayAz = {};
	protected ref array<float> m_aRayEl = {};
	protected ref array<vector> m_aRayHit = {};
	protected ref array<float> m_aRayHitAt = {};
	protected int m_iSweepCursor;
	protected vector m_vLastTrack;
	protected float m_fLastSenseAt = -1;
	protected bool m_bLastSwept;		// the last sensing pass used kept hits (not the whole fan)
	// -r3dTawsBench: traces cast, logged every 10 s with the time of 100 sensing passes
	protected static int s_iTraces;
	protected float m_fNextBench = -1;
	protected bool m_bSimulating;

	protected SignalsManagerComponent m_Signals;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected VehicleWheeledSimulation m_Wheels;
	protected ADM_FixedWingSimulation m_Sim;
	protected RplComponent m_Rpl;
	protected SoundComponent m_Sound;
	protected ref R3D_AircraftFlightData m_Data;
	protected bool m_bParked;		// the last look was at an aircraft whose physics sleeps
	protected int m_iStateSignal = -1;
	protected int m_iTimeSignal = -1;
	protected int m_iRadarSignal = -1;

	// terrain points ahead from the last update: distance along the ground track, height (world y)
	protected ref array<float> m_aHitDist = {};
	protected ref array<float> m_aHitY = {};
	protected ref array<ref Shape> m_aDebug = {};

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		m_Wheels = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_Sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		vector mins, maxs;
		owner.GetBounds(mins, maxs);
		m_fBoundRadius = Math.Max(vector.Distance(mins, maxs) * 0.5 + 2, 5);
		if (!m_aRayElevations || m_aRayElevations.IsEmpty())
			m_aRayElevations = {15, 8, 3, 0, -2, -4, -7, -11, -16, -24, -35, -50};
		if (!m_aSideElevations || m_aSideElevations.IsEmpty())
			m_aSideElevations = {3, 0, -4, -11, -24};
		foreach (float el : m_aRayElevations)
			AddRay(0, el);
		if (m_fSideAzimuth > 0)
		{
			foreach (float sel : m_aSideElevations)
			{
				AddRay(-m_fSideAzimuth, sel);
				AddRay(m_fSideAzimuth, sel);
			}
		}
		if (R3D_TestSwitch.IsOn("r3dTawsNoSweep"))
			m_iSweepRays = 0;
		// aircraft spawned together do not all sense in the same frame
		m_fNextUpdate = owner.GetWorld().GetWorldTime() / 1000.0 + Math.RandomFloat01() / Math.Max(m_fUpdateRate, 1);
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! Present warning state
	R3D_ETAWSState GetState()
	{
		return m_eState;
	}

	//! Height above whatever is below (ground, trees, buildings), metres; -1 beyond the down ray
	float GetRadarAltitude()
	{
		return m_fRadarAlt;
	}

	//! Seconds until the flight path straight on reaches the clearance; -1 when it does not within the look-ahead
	float GetTimeToConflict()
	{
		return m_fTimeToConflict;
	}

	//! Lowest clearance the escape manoeuvre keeps with the pilot's reaction time, metres
	float GetEscapeClearance()
	{
		return m_fPilotClearance;
	}

	//! The automatic fly-up has the controls
	bool IsFlyingUp()
	{
		return m_bFlyingUp;
	}

	//! Control input the fly-up commands for this input type (only while IsFlyingUp)
	float GetFlyUpInput(ADM_InputType type)
	{
		if (type == ADM_InputType.Elevator)
			return m_fFlyUpElevator;
		if (type == ADM_InputType.Aileron)
			return m_fFlyUpAileron;
		return 0;
	}

	//! True while the fly-up overrides this input type
	bool OverridesInput(ADM_InputType type)
	{
		return m_bFlyingUp && (type == ADM_InputType.Elevator || type == ADM_InputType.Aileron || type == ADM_InputType.Rudder);
	}

	//! Short text of the state for displays: "PULL UP", "TERRAIN", "SINK RATE", "FLY UP" or empty
	static string StateText(R3D_ETAWSState state)
	{
		switch (state)
		{
			case R3D_ETAWSState.SINK_RATE: return "SINK RATE";
			case R3D_ETAWSState.TERRAIN: return "TERRAIN";
			case R3D_ETAWSState.PULL_UP: return "PULL UP";
			case R3D_ETAWSState.FLY_UP: return "FLY UP";
		}
		return "";
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		bool simulating = !m_Rpl || m_Rpl.IsOwner();
		if (simulating != m_bSimulating)
		{
			// the aircraft changed hands: neither a fly-up nor a load factor from before counts now
			m_bSimulating = simulating;
			m_bFlyingUp = false;
			m_fFlyUpElevator = 0;
			m_fFlyUpAileron = 0;
			if (m_Data)
				m_Data.ResetHistory();
		}
		// a dedicated server shows nothing; it only works here when it simulates the aircraft
		if (System.IsConsoleApp() && !m_bSimulating)
			return;
		// other players' aircraft: its warnings are only seen and heard inside, so sense the terrain only while the
		// local player is aboard (checked twice a second)
		if (!m_bSimulating)
		{
			float t = owner.GetWorld().GetWorldTime() / 1000.0;
			if (t >= m_fNextAboardCheck)
			{
				m_fNextAboardCheck = t + 0.5;
				m_bLocalAboard = LocalPlayerAboard(owner);
			}
			if (!m_bLocalAboard)
			{
				m_eState = R3D_ETAWSState.INHIBITED;
				return;
			}
		}

		// parked and asleep: the ground has not moved either
		Physics body = owner.GetPhysics();
		if (m_bParked && body && !body.IsActive())
			return;
		m_bParked = false;

		if (!m_Data)
			m_Data = new R3D_AircraftFlightData(owner);
		m_Data.Update(timeSlice);	// load factor, for the fly-up

		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (now >= m_fNextUpdate)
		{
			m_fNextUpdate = now + 1 / Math.Max(m_fUpdateRate, 1);
			UpdateState(owner, now);
			if (R3D_TestSwitch.IsOn("r3dTawsBench"))
				Bench(owner, now);
			PublishSignals();
			PlaySounds(now);
			m_bParked = body && !body.IsActive() && m_eState == R3D_ETAWSState.INHIBITED && !m_bFlyingUp;
		}
		if (m_bFlyingUp)
			FlyUp(owner, timeSlice);
	}

	//------------------------------------------------------------------------------------------------
	//! The local player's character sits in this aircraft
	protected static bool LocalPlayerAboard(IEntity owner)
	{
		ChimeraCharacter me = ChimeraCharacter.Cast(SCR_PlayerController.GetLocalControlledEntity());
		if (!me)
			return false;
		CompartmentAccessComponent access = me.GetCompartmentAccessComponent();
		if (!access)
			return false;
		BaseCompartmentSlot slot = access.GetCompartment();
		if (!slot)
			return false;
		IEntity vehicle = slot.GetOwner();
		return vehicle && (vehicle == owner || vehicle.GetRootParent() == owner);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateState(IEntity owner, float now)
	{
		Physics ph = owner.GetPhysics();
		m_aDebug.Clear();
		vector pos = owner.GetOrigin();
		m_fRadarAlt = TraceDown(owner, pos);

		vector vel;
		if (ph)
			vel = ph.GetVelocity();
		float speed = vel.Length();
		bool powered = m_Data.HasPower();
		bool onGround = AnyWheelContact();
		bool destroyed = !ph || !ph.IsDynamic();
		if (onGround)
			m_fLastGroundTime = now;
		// gear history on every update (IsGearDeployed is the selection: false from the moment it is raised)
		bool gearDown = m_Controller && m_Controller.IsGearDeployed();
		if (gearDown)
			m_fLastGearDownTime = now;
		if (!powered || onGround || speed < m_fMinSpeed || destroyed)
		{
			m_eState = R3D_ETAWSState.INHIBITED;
			m_bFlyingUp = false;
			m_fTimeToConflict = -1;
			return;
		}

		vector track = Vector(vel[0], 0, vel[2]);
		float groundSpeed = track.Length();
		if (groundSpeed < 1)
			track = owner.VectorToParent(vector.Forward);
		track[1] = 0;
		track.Normalize();
		groundSpeed = Math.Max(groundSpeed, 1);
		float gamma = Math.Atan2(vel[1], groundSpeed);	// flight path angle, radians
		float roll = owner.GetYawPitchRoll()[2];

		float range = Math.Clamp(speed * m_fLookAheadTime, m_fMinRange, m_fMaxRange);
		// the sweep only while well clear: the last pass found no conflict ahead and the escape kept a wide margin
		bool wellClear = m_eState == R3D_ETAWSState.NONE && m_fTimeToConflict < 0 && m_fAutoClearance > m_fFlyUpBuffer * 3;
		SenseAhead(owner, pos, track, range, gamma * Math.RAD2DEG, now, !wellClear);

		float clearance = m_fClearance;
		if (gearDown)
			clearance = 0;

		// present flight path straight on: when it comes within the clearance, and when it would hit
		float timeToImpact;
		PathConflict(pos, gamma, groundSpeed, clearance, timeToImpact);
		// a conflict that rests on kept hits: confirmed by the whole fan cast now before anything acts on it
		if (m_bLastSwept && (m_fTimeToConflict >= 0 || timeToImpact >= 0))
		{
			SenseAhead(owner, pos, track, range, gamma * Math.RAD2DEG, now, true);
			PathConflict(pos, gamma, groundSpeed, clearance, timeToImpact);
		}
		// the warnings and the fly-up are for a flight path that leads into the ground: not for climbing out over
		// trees just after takeoff, where only the escape model (a fixed climb angle) would call it marginal
		// a straight path that comes within the clearance counts too: a turning aircraft flies into terrain the straight
		// line only skims
		bool headingIn = (timeToImpact >= 0 && timeToImpact < m_fLookAheadTime) || (m_fTimeToConflict >= 0 && m_fTimeToConflict < m_fLookAheadTime);
		bool justAirborne = now - m_fLastGroundTime < m_fTakeoffInhibit;

		// escape manoeuvre with the pilot's and with the fly-up's reaction time
		m_fPilotClearance = EscapeClearance(pos[1], speed, gamma, roll, m_fPilotDelay);
		// the fly-up's own reaction time plus its stick lag (FlyUp)
		m_fAutoClearance = EscapeClearance(pos[1], speed, gamma, roll, m_fAutoDelay + FLYUP_STICK_LAG);
		// a go-around is a takeoff without the runway: the gear comes up low over the ground while climbing away, and the
		// escape model calls it marginal. Held off for the takeoff inhibit after the gear came up, while climbing, unless
		// the escape would no longer clear the ground at all or the straight path hits it soon.
		bool goAroundClimb = now - m_fLastGearDownTime < m_fTakeoffInhibit && gamma > 0 && m_fAutoClearance > 0 && !(timeToImpact >= 0 && timeToImpact < 10);

		bool autoOff = !m_bAutoFlyUp || SignalValue("TAWSAutoOff") > 0.5;
		float sink = -vel[1];
		if (gearDown)
		{
			// landing: only a hard impact counts
			bool hard = sink > m_fGearDownSink && m_fTimeToConflict >= 0 && m_fTimeToConflict < m_fCautionTime;
			if (hard && m_fPilotClearance < 0)
				m_eState = R3D_ETAWSState.PULL_UP;
			else if (hard)
				m_eState = R3D_ETAWSState.SINK_RATE;
			else
				m_eState = R3D_ETAWSState.NONE;
			m_bFlyingUp = false;
			return;
		}

		// automatic fly-up: engage when the escape no longer keeps the buffer, release once climbing clear for a second
		if (!autoOff && m_bSimulating)
		{
			if (!m_bFlyingUp && m_fAutoClearance < m_fFlyUpBuffer && headingIn && !justAirborne && !goAroundClimb)
			{
				m_bFlyingUp = true;
				m_fFlyUpClearSince = -1;
				m_fElevTrim = 0;
				m_fFlyUpPullShare = 1;
				if (m_Sim && m_fFlyUpStallMargin > 0)
					m_fFlyUpPullShare = Math.Clamp(m_Sim.GetWingStallMargin() / m_fFlyUpStallMargin, -1, 1);
				m_fFlyUpPull = 0;
				m_fFlyUpElevator = 0;
				Print(string.Format("R3D TAWS: automatic fly-up, escape clearance %1 m, radar altitude %2 m", m_fAutoClearance.ToString(-1, 0), m_fRadarAlt.ToString(-1, 0)), LogLevel.NORMAL);
			}
			else if (m_bFlyingUp)
			{
				// clear: climbing, or (when the stall margin keeps it from climbing steeply) no longer heading into terrain
				bool clear = (gamma * Math.RAD2DEG > m_fClimbAngle * 0.5 || (!headingIn && gamma > 0)) && EscapeClearance(pos[1], speed, gamma, roll, 0) > m_fClearance * 1.5 && (m_fTimeToConflict < 0 || m_fTimeToConflict > m_fCautionTime);
				if (!clear)
					m_fFlyUpClearSince = -1;
				else if (m_fFlyUpClearSince < 0)
					m_fFlyUpClearSince = now;
				else if (now - m_fFlyUpClearSince > 1)
				{
					m_bFlyingUp = false;
					Print("R3D TAWS: fly-up complete, controls back to the pilot", LogLevel.NORMAL);
				}
			}
		}
		else
			m_bFlyingUp = false;

		float sinkLimit = (4 + Math.Max(m_fRadarAlt, 0) * 0.05) * m_fSinkRateScale;
		bool sinking = m_fRadarAlt >= 0 && m_fRadarAlt < 600 && sink > sinkLimit;
		if (m_bFlyingUp)
			m_eState = R3D_ETAWSState.FLY_UP;
		else if ((m_fPilotClearance < m_fClearance && headingIn) || (sinking && sink > sinkLimit * 1.6))
			m_eState = R3D_ETAWSState.PULL_UP;
		else if (m_fTimeToConflict >= 0 && m_fTimeToConflict < m_fCautionTime)
			m_eState = R3D_ETAWSState.TERRAIN;
		else if (sinking)
			m_eState = R3D_ETAWSState.SINK_RATE;
		else
			m_eState = R3D_ETAWSState.NONE;
	}

	//------------------------------------------------------------------------------------------------
	//! Height above the first thing straight below, metres; -1 when nothing within the down range
	protected float TraceDown(IEntity owner, vector pos)
	{
		vector start = pos - Vector(0, m_fBoundRadius * 0.5, 0);
		float frac = Trace(owner, start, start - Vector(0, m_fDownRange, 0));
		if (frac >= 1)
			return -1;
		vector hit = start - Vector(0, m_fDownRange * frac, 0);
		AddDebugLine(start, hit, 0xff00ffff);
		return pos[1] - hit[1];
	}

	//! Time until the straight flight path comes within the clearance (m_fTimeToConflict) and meets the ground (-1: not
	//! within the terrain points)
	protected void PathConflict(vector pos, float gamma, float groundSpeed, float clearance, out float timeToImpact)
	{
		m_fTimeToConflict = -1;
		timeToImpact = -1;
		float tanG = Math.Tan(gamma);
		for (int i = 0; i < m_aHitDist.Count(); i++)
		{
			float d = m_aHitDist[i];
			if (d <= 0)
				continue;
			float pathY = pos[1] + d * tanG;
			float t = d / groundSpeed;
			if (pathY - m_aHitY[i] < clearance && (m_fTimeToConflict < 0 || t < m_fTimeToConflict))
				m_fTimeToConflict = t;
			if (pathY - m_aHitY[i] < 0 && (timeToImpact < 0 || t < timeToImpact))
				timeToImpact = t;
		}
	}

	protected void AddRay(float azimuth, float elevation)
	{
		m_aRayAz.Insert(azimuth);
		m_aRayEl.Insert(elevation);
		m_aRayHit.Insert(vector.Zero);
		m_aRayHitAt.Insert(-1);
	}

	//! Fan of rays ahead along the ground track; fills the terrain points. The rays within 6 degrees of the flight path
	//! (straight ahead) are cast every time; the others m_iSweepRays at a time, in turn, so the whole fan is renewed
	//! about once a second at 5 updates a second; a ray's last hit stays a terrain point for m_fHitKeepTime.
	protected void SenseAhead(IEntity owner, vector pos, vector track, float range, float gammaDeg, float now, bool forceFull = false)
	{
		m_aHitDist.Clear();
		m_aHitY.Clear();
		int count = m_aRayAz.Count();
		int swept = 0;
		int sweepable = 0;
		for (int i = 0; i < count; i++)
		{
			if (!OnPath(i, gammaDeg))
				sweepable++;
		}
		// turning hard (an orbit, a terrain-following turn): the whole fan every time, as the kept hits drift off the
		// track it now looks along (a transport orbiting low at 40 deg of bank flew up over hills it had kept from 1 s before)
		// also the whole fan: asked for, the first pass (nothing kept yet), and no ray along the path at this angle
		bool full = m_iSweepRays <= 0 || forceFull || m_fLastSenseAt < 0 || sweepable == count;
		if (m_fLastSenseAt >= 0 && now > m_fLastSenseAt)
		{
			float turnDeg = Math.Acos(Math.Clamp(vector.Dot(track, m_vLastTrack), -1, 1)) * Math.RAD2DEG;
			if (turnDeg / (now - m_fLastSenseAt) > 3)
				full = true;
		}
		m_vLastTrack = track;
		m_fLastSenseAt = now;
		m_bLastSwept = !full;
		int want = m_iSweepRays;
		if (full)
			want = sweepable;
		// the path rays, then the next rays of the sweep from the cursor on
		for (int i = 0; i < count; i++)
		{
			if (OnPath(i, gammaDeg) || full)
				CastAhead(owner, pos, track, i, range, now);
		}
		if (!full)
		{
			for (int k = 0; k < count && swept < Math.Min(want, sweepable); k++)
			{
				int j = (m_iSweepCursor + k) % count;
				if (OnPath(j, gammaDeg))
					continue;
				CastAhead(owner, pos, track, j, range, now);
				swept++;
				if (swept >= Math.Min(want, sweepable))
				{
					m_iSweepCursor = (j + 1) % count;
					break;
				}
			}
		}
		// every ray's hit still fresh and still inside the fan: a terrain point, at its distance along the ground track now
		vector right = Vector(track[2], 0, -track[0]);
		float coneTan = Math.Tan((m_fSideAzimuth + 2) * Math.DEG2RAD);
		for (int i = 0; i < count; i++)
		{
			float at = m_aRayHitAt[i];
			if (at < 0 || now - at > m_fHitKeepTime)
				continue;
			vector hit = m_aRayHit[i];
			if (at < now)
			{
				float along = vector.Dot(hit - pos, track);
				if (along <= 0 || Math.AbsFloat(vector.Dot(hit - pos, right)) > along * coneTan + m_fBoundRadius)
					continue;
			}
			m_aHitDist.Insert(vector.Dot(hit - pos, track));
			m_aHitY.Insert(hit[1]);
		}
		// the radar altimeter hit counts as ground at the aircraft
		if (m_fRadarAlt >= 0)
		{
			m_aHitDist.Insert(0.01);
			m_aHitY.Insert(pos[1] - m_fRadarAlt);
		}
	}

	//! Ray i lies along the flight path: straight ahead, within 6 degrees of the path angle
	protected bool OnPath(int i, float gammaDeg)
	{
		if (m_aRayAz[i] != 0)
			return false;
		// along the path, or along the escape climb (what the escape model flies into)
		return Math.AbsFloat(m_aRayEl[i] - gammaDeg) <= 6 || Math.AbsFloat(m_aRayEl[i] - m_fClimbAngle) <= 6;
	}

	protected void CastAhead(IEntity owner, vector pos, vector track, int i, float range, float now)
	{
		float azimuth = m_aRayAz[i];
		float elevation = m_aRayEl[i];
		float ca = Math.Cos(azimuth * Math.DEG2RAD);
		float sa = Math.Sin(azimuth * Math.DEG2RAD);
		vector h = Vector(track[0] * ca + track[2] * sa, 0, track[2] * ca - track[0] * sa);
		float ce = Math.Cos(elevation * Math.DEG2RAD);
		vector dir = h * ce + Vector(0, Math.Sin(elevation * Math.DEG2RAD), 0);
		vector start = pos + dir * m_fBoundRadius;
		vector end = pos + dir * range;
		float frac = Trace(owner, start, end);
		if (frac >= 1)
		{
			AddDebugLine(start, end, 0x4000ff00);
			m_aRayHitAt[i] = -1;
			return;
		}
		vector hit = start + (end - start) * frac;
		AddDebugLine(start, hit, 0xffff8000);
		m_aRayHit[i] = hit;
		m_aRayHitAt[i] = now;
	}

	//! -r3dTawsBench: every 10 s, the traces cast a second and the time of 100 more sensing passes
	protected void Bench(IEntity owner, float now)
	{
		if (m_fNextBench < 0)
		{
			m_fNextBench = now + 10;
			s_iTraces = 0;
			return;
		}
		if (now < m_fNextBench)
			return;
		float perSec = s_iTraces / 10.0;
		vector pos = owner.GetOrigin();
		vector track = owner.GetTransformAxis(2);
		track[1] = 0;
		track.Normalize();
		// 100 forward traces of full length along the nose, nothing stored
		float t0 = System.GetTickCount();
		for (int n = 0; n < 100; n++)
		{
			float el = -0.5 * n * Math.DEG2RAD;
			Trace(owner, pos, pos + (track * Math.Cos(el) + Vector(0, Math.Sin(el), 0)) * m_fMaxRange);
		}
		float ms = System.GetTickCount() - t0;
		Print(string.Format("R3DTEST TAWS bench: %1 traces/s (all aircraft), 100 traces of %2 m in %3 ms (sweep %4)", perSec, m_fMaxRange, ms, m_iSweepRays), LogLevel.NORMAL);
		m_fNextBench = now + 10;
		s_iTraces = 0;
	}

	//! Fraction of the segment before the first hit (terrain, objects, sea surface), 1 for none
	protected float Trace(IEntity owner, vector start, vector end)
	{
		s_iTraces++;
		TraceParam tp = m_TraceParam;
		tp.Start = start;
		tp.End = end;
		tp.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		tp.LayerMask = EPhysicsLayerPresets.Projectile;
		tp.Exclude = owner;
		return owner.GetWorld().TraceMove(tp, GroundFilter);
	}

	//! What the terrain rays see: the ground, the sea and things fixed to it (trees, buildings, masts), not anything
	//! that moves. Another aircraft ahead (a formation lead at the same height) read as terrain set off the fly-up.
	protected bool GroundFilter(notnull IEntity ent)
	{
		IEntity root = ent.GetRootParent();
		Physics ph = root.GetPhysics();
		return !ph || !ph.IsDynamic();
	}

	//------------------------------------------------------------------------------------------------
	//! Lowest clearance over the terrain points of the escape manoeuvre: straight on for the reaction time, roll wings
	//! level, then pull at m_fRecoveryG until climbing at m_fClimbAngle, then straight on. In the vertical plane along
	//! the ground track (the turn while rolling out is ignored). 1e9 when there are no terrain points.
	protected float EscapeClearance(float y0, float speed, float gamma, float rollDeg, float delay)
	{
		if (m_aHitDist.IsEmpty())
			return 1e9;
		float maxDist;
		foreach (float hd : m_aHitDist)
			maxDist = Math.Max(maxDist, hd);

		// path samples: distance along the track and height
		array<float> px = {0};
		array<float> py = {y0};
		float x = 0;
		float y = y0;
		float g = gamma;
		// an aircraft already climbing steeper than the escape climb keeps its climb: no nuisance warning in a steep climb-out
		float climb = Math.Max(m_fClimbAngle * Math.DEG2RAD, gamma);
		float rollTime = Math.AbsFloat(rollDeg) / Math.Max(m_fRollRate, 1);
		float v = Math.Max(speed, 1);
		const float DT = 0.25;
		float t = 0;
		while (x < maxDist && t < 120)
		{
			t += DT;
			if (t > delay + rollTime && g < climb)
				g = Math.Min(g + 9.81 * (m_fRecoveryG - Math.Cos(g)) / v * DT, climb);
			x += v * Math.Cos(g) * DT;
			y += v * Math.Sin(g) * DT;
			px.Insert(x);
			py.Insert(y);
		}

		float worst = 1e9;
		int n = px.Count();
		for (int i = 0; i < m_aHitDist.Count(); i++)
		{
			float d = m_aHitDist[i];
			if (d < 0)
				continue;
			// path height at d, linear between samples
			float pathY = py[n - 1];
			for (int k = 1; k < n; k++)
			{
				if (px[k] < d)
					continue;
				float span = px[k] - px[k - 1];
				float f = 0;
				if (span > 0.001)
					f = (d - px[k - 1]) / span;
				pathY = py[k - 1] + (py[k] - py[k - 1]) * f;
				break;
			}
			worst = Math.Min(worst, pathY - m_aHitY[i]);
		}
		return worst;
	}

	//------------------------------------------------------------------------------------------------
	//! Fly-up: wings level, then hold the recovery load factor (elevator from the g error, with a slow trim term)
	protected void FlyUp(IEntity owner, float timeSlice)
	{
		float roll = owner.GetYawPitchRoll()[2];
		float dt = Math.Max(timeSlice, 0.001);
		float rollRate = (roll - m_fLastRoll) / dt;
		if (Math.AbsFloat(rollRate) > 360)
			rollRate = 0;	// wrapped past 180, or the first frame
		m_fLastRoll = roll;
		m_fFlyUpAileron = Math.Clamp(-roll * 0.04 - rollRate * 0.03, -1, 1) * m_iRollRightSign;

		float gNow = 1;
		if (m_Data)
			gNow = m_Data.GetG();
		// pull only once the wings are nearly level, so the lift points up
		float wantG = 1;
		if (Math.AbsFloat(roll) < 45)
			wantG = m_fRecoveryG;
		// never pull the wing past its stall: the pull eases as the angle of attack margin runs out (from m_fFlyUpStallMargin
		// down to none) and turns into a push once it is gone. A fixed-g pull in a go-around, gear just up at 55 m, took a
		// heavy aircraft to 30 deg nose up and stalled it.
		// smoothed (half a second): the margin follows the angle of attack at once, and taken raw it switched the
		// elevator between full pull and push, rocking the nose 5 deg either way every 1.5 s
		float pullTarget = 1;
		if (m_Sim && m_fFlyUpStallMargin > 0)
			pullTarget = Math.Clamp(m_Sim.GetWingStallMargin() / m_fFlyUpStallMargin, -1, 1);
		// eases off at once, comes back over half a second: unloading is never late, and the cap does not switch
		if (pullTarget < m_fFlyUpPullShare)
			m_fFlyUpPullShare = pullTarget;
		else
			m_fFlyUpPullShare += (pullTarget - m_fFlyUpPullShare) * Math.Clamp(dt / 0.5, 0, 1);
		float pullShare = m_fFlyUpPullShare;
		if (pullShare < 1 && wantG > 1)
			wantG = 1 + (wantG - 1) * pullShare;
		float err = wantG - gNow;
		// the trim does not wind further into the pull while the margin is short
		if (pullShare >= 1 || err < 0)
			m_fElevTrim = Math.Clamp(m_fElevTrim + err * 0.3 * timeSlice, -0.5, 0.8);
		if (pullShare < 0.5)
			m_fElevTrim = Math.Min(m_fElevTrim, 0);
		// the pull itself is capped too: a stalled wing that has lost its lift would otherwise still get pulled for the g
		// it cannot make
		// and the stick moves like a pilot's hand (a quarter-second lag), not a switch
		// (in pull terms; the stall cap goes on after the lag so a release is never delayed)
		float pullWant = Math.Clamp(m_fElevTrim + err * m_fFlyUpGain, -0.4, 1);
		m_fFlyUpPull += (pullWant - m_fFlyUpPull) * Math.Clamp(dt / FLYUP_STICK_LAG, 0, 1);
		// past the stall (negative share) the cap becomes a push: up to the fly-up's full push at a margin of minus
		// m_fFlyUpStallMargin
		float pullCap = pullShare;
		if (pullShare < 0)
			pullCap = pullShare * 0.4;
		m_fFlyUpElevator = Math.Clamp(m_fFlyUpPull, -0.4, pullCap) * m_iPullSign;
	}

	//------------------------------------------------------------------------------------------------
	protected bool AnyWheelContact()
	{
		if (!m_Wheels)
			return false;
		for (int i = 0, n = m_Wheels.WheelCount(); i < n; i++)
		{
			if (m_Wheels.WheelHasContact(i))
				return true;
		}
		return false;
	}

	protected float SignalValue(string name)
	{
		if (!m_Signals)
			return 0;
		int i = m_Signals.FindSignal(name);
		if (i == -1)
			return 0;
		return m_Signals.GetSignalValue(i);
	}

	protected void PublishSignals()
	{
		if (!m_Signals)
			return;
		if (m_iStateSignal == -1)
			m_iStateSignal = m_Signals.AddOrFindSignal("TAWSState");
		if (m_iTimeSignal == -1)
			m_iTimeSignal = m_Signals.AddOrFindSignal("TAWSTime");
		if (m_iRadarSignal == -1)
			m_iRadarSignal = m_Signals.AddOrFindSignal("RadarAltitude");
		m_Signals.SetSignalValue(m_iStateSignal, m_eState);
		m_Signals.SetSignalValue(m_iTimeSignal, m_fTimeToConflict);
		m_Signals.SetSignalValue(m_iRadarSignal, m_fRadarAlt);
	}

	protected void PlaySounds(float now)
	{
		if (!m_Sound || now < m_fNextSound)
			return;
		string ev;
		if (m_eState == R3D_ETAWSState.PULL_UP || m_eState == R3D_ETAWSState.FLY_UP)
			ev = m_sWarningSound;
		else if (m_eState == R3D_ETAWSState.TERRAIN || m_eState == R3D_ETAWSState.SINK_RATE)
			ev = m_sCautionSound;
		if (ev.IsEmpty())
			return;
		m_Sound.SoundEvent(ev);
		m_fNextSound = now + m_fSoundRepeat;
	}

	protected void AddDebugLine(vector a, vector b, int color)
	{
#ifdef ENABLE_DIAG
		if (!m_bDebugDraw)
			return;
		vector pts[2];
		pts[0] = a;
		pts[1] = b;
		m_aDebug.Insert(Shape.CreateLines(color, ShapeFlags.NOZBUFFER, pts, 2));
#endif
	}

	//------------------------------------------------------------------------------------------------
	//! Switches the debug drawing of rays (for tests)
	void SetDebugDraw(bool on)
	{
		m_bDebugDraw = on;
	}

	//! One line about the state (for tests and debugging)
	string DebugState()
	{
		return string.Format("%1, radar alt %2 m, conflict in %3 s, escape clearance pilot %4 m / auto %5 m, %6 terrain points, fly-up %7 (elev %8 ail %9)",
			typename.EnumToString(R3D_ETAWSState, m_eState), m_fRadarAlt.ToString(-1, 0), m_fTimeToConflict.ToString(-1, 1), m_fPilotClearance.ToString(-1, 0), m_fAutoClearance.ToString(-1, 0), m_aHitDist.Count(), m_bFlyingUp, m_fFlyUpElevator.ToString(-1, 2), m_fFlyUpAileron.ToString(-1, 2));
	}
}

enum R3D_ETAWSSign
{
	MINUS_ONE = -1,
	PLUS_ONE = 1
}
