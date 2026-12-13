//! What the autopilot is doing
enum R3D_EAutopilotMode
{
	OFF,
	HOLD,	//!< fly a heading at an altitude
	ROUTE,	//!< fly through a list of points (x, z and altitude above sea level)
	ORBIT,	//!< circle a point
	LAND	//!< fly onto a runway's final approach, down the glide path, flare, touch down and stop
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

[ComponentEditorProps(category: "R3D/Aircraft", description: "Autopilot for AI-flown aircraft: heading, route and orbit at a set altitude and speed, keeping clear of the ground")]
class R3D_AutopilotComponentClass : ScriptComponentClass
{
}

//! Flies an ADM aircraft through ADM_AirplaneInput's pilot setters, the way a pilot's stick, pedals and throttle would.
//!
//! Multiplayer and single player: the commands (mode, route, orbit, altitude, speed) are set on the authority (the
//! server, or the single player game) and replicated, and whichever machine simulates the aircraft flies them: the
//! server for an aircraft without a player pilot, otherwise the machine that owns it. While a player in a pilot seat
//! has the controls on that machine the autopilot leaves the controls to them; it picks up again when they leave.
//! R3D_TerrainAwarenessComponent's automatic fly-up still overrides the stick (ADM_AirplaneInput.GetInput).
class R3D_AutopilotComponent : ScriptComponent
{
	[Attribute("1", UIWidgets.ComboBox, "Elevator input that raises the nose: 1 or -1", "", ParamEnumArray.FromEnum(R3D_ETAWSSign), category: "Controls")]
	protected int m_iPullSign;

	[Attribute("1", UIWidgets.ComboBox, "Aileron input that rolls right: 1 or -1", "", ParamEnumArray.FromEnum(R3D_ETAWSSign), category: "Controls")]
	protected int m_iRollRightSign;

	[Attribute("1", UIWidgets.ComboBox, "Rudder and nose wheel steering input that turns right: 1 or -1", "", ParamEnumArray.FromEnum(R3D_ETAWSSign), category: "Controls")]
	protected int m_iYawRightSign;

	[Attribute("240", UIWidgets.EditBox, "Final approach speed, gear down and full flaps, km/h", category: "Landing")]
	protected float m_fApproachSpeed;

	[Attribute("50", UIWidgets.EditBox, "Extra speed flown until the glide path is captured, km/h", category: "Landing")]
	protected float m_fApproachExtra;

	[Attribute("2", UIWidgets.EditBox, "Landing attempts before the landing is called off (each failed one is a go-around)", category: "Landing")]
	protected int m_iLandingAttempts;

	[Attribute("7.5", UIWidgets.EditBox, "Flare: seconds from the flare height to touchdown (C-130 tests: 6.8 s empty, 7.7 s at 59 t)", category: "Landing")]
	protected float m_fFlareTime;

	[Attribute("2.8", UIWidgets.EditBox, "Deceleration from the wheel brakes on the runway, m/s2 (about the same at any weight)", category: "Landing")]
	protected float m_fBrakeDecel;

	[Attribute("40000", UIWidgets.EditBox, "Reverse thrust of all engines together, N (slows a light aircraft more than a heavy one)", category: "Landing")]
	protected float m_fReverseForce;

	[Attribute("0.82", UIWidgets.EditBox, "Touchdown speed as a share of the speed on short final (the flare bleeds speed)", category: "Landing")]
	protected float m_fTouchdownSpeedShare;

	[Attribute("100", UIWidgets.EditBox, "Runway that must be left over at the predicted stop, m; less and it goes around", category: "Landing")]
	protected float m_fStopMargin;

	[Attribute("40", UIWidgets.EditBox, "Decision height, wheels above the runway, m: the go-around decision is made above it; below it the landing is committed", category: "Landing")]
	protected float m_fDecisionHeight;

	[Attribute("300", UIWidgets.EditBox, "Go-around: climb straight ahead to this height above the ground before turning back, m", category: "Landing")]
	protected float m_fGoAroundHeight;

	[Attribute("8", UIWidgets.EditBox, "Go-around: the nose comes straight up to at least this attitude, deg (the stall margin still caps it)", category: "Landing")]
	protected float m_fGoAroundPitch;

	[Attribute("0", UIWidgets.EditBox, "Weight the landing speeds are set for, kg; 0: the prefab's physics mass (empty). Heavier flies faster by sqrt(mass / this)", category: "Landing")]
	protected float m_fReferenceMass;

	[Attribute("1", UIWidgets.EditBox, "Flap lever for the landing, 0..1 (half flaps are set on the way to the final approach)", category: "Landing")]
	protected float m_fLandingFlaps;

	[Attribute("5", UIWidgets.EditBox, "Stall margin kept on the approach: speed is added while the wing comes closer to its stall than this, degrees", category: "Landing")]
	protected float m_fApproachMargin;

	[Attribute("3", UIWidgets.EditBox, "Glide path angle, degrees", category: "Landing")]
	protected float m_fGlideSlope;

	[Attribute("150", UIWidgets.EditBox, "Aim point: where the glide path meets the runway, metres past the threshold (the flare then carries the aircraft about 250 m further before the wheels touch)", category: "Landing")]
	protected float m_fAimPoint;

	[Attribute("6000", UIWidgets.EditBox, "Length of the straight final approach, metres from the threshold", category: "Landing")]
	protected float m_fFinalLength;

	[Attribute("12", UIWidgets.EditBox, "Flare height: wheels above the runway, metres", category: "Landing")]
	protected float m_fFlareHeight;

	[Attribute("4", UIWidgets.EditBox, "Landing attitude the flare raises the nose to, so the main wheels touch first, degrees", category: "Landing")]
	protected float m_fTouchdownPitch;

	[Attribute("1", UIWidgets.EditBox, "Sink rate at touchdown, m/s", category: "Landing")]
	protected float m_fTouchdownSink;

	[Attribute("2000", UIWidgets.EditBox, "Runways shorter than this (m) get the assault landing: steep approach, short aim point, little flare, firm touchdown, reverse at once. 0: never; a huge value: always", category: "Assault landing")]
	protected float m_fAssaultBelow;

	[Attribute("4", UIWidgets.EditBox, "Assault landing: glide path angle, degrees", category: "Assault landing")]
	protected float m_fAssaultGlideSlope;

	[Attribute("90", UIWidgets.EditBox, "Assault landing: aim point, metres past the threshold", category: "Assault landing")]
	protected float m_fAssaultAimPoint;

	[Attribute("9", UIWidgets.EditBox, "Assault landing: flare height, wheels above the runway, metres", category: "Assault landing")]
	protected float m_fAssaultFlareHeight;

	[Attribute("2.2", UIWidgets.EditBox, "Assault landing: sink rate at touchdown (firm, no float), m/s", category: "Assault landing")]
	protected float m_fAssaultTouchdownSink;

	[Attribute("3.5", UIWidgets.EditBox, "Assault landing: seconds from the flare height to touchdown (for the stop prediction)", category: "Assault landing")]
	protected float m_fAssaultFlareTime;

	[Attribute("9", UIWidgets.EditBox, "Assault landing: fastest descent, m/s (the steep path at approach speed)", category: "Assault landing")]
	protected float m_fAssaultMaxDescent;

	[Attribute("7", UIWidgets.EditBox, "Highest pitch in the flare (tail strike), degrees", category: "Landing")]
	protected float m_fMaxFlarePitch;

	[Attribute("0.2", UIWidgets.EditBox, "Height of the entity origin above the ground when standing on its wheels, metres", category: "Landing")]
	protected float m_fWheelHeight;

	[Attribute("150", UIWidgets.EditBox, "Full wheel brakes below this speed on the rollout (half above it), km/h", category: "Landing")]
	protected float m_fBrakeSpeed;

	[Attribute("45", UIWidgets.EditBox, "Largest bank angle, degrees", category: "Limits")]
	protected float m_fMaxBank;

	[Attribute("12", UIWidgets.EditBox, "Highest nose-up pitch, degrees", category: "Limits")]
	protected float m_fMaxPitch;

	[Attribute("-10", UIWidgets.EditBox, "Lowest nose-down pitch, degrees", category: "Limits")]
	protected float m_fMinPitch;

	[Attribute("6", UIWidgets.EditBox, "Fastest climb, m/s", category: "Limits")]
	protected float m_fMaxClimb;

	[Attribute("7", UIWidgets.EditBox, "Fastest descent, m/s", category: "Limits")]
	protected float m_fMaxDescent;

	[Attribute("0.15", UIWidgets.EditBox, "Lowest throttle in flight", category: "Limits")]
	protected float m_fMinThrottle;

	[Attribute("400", UIWidgets.EditBox, "Speed when none is given, km/h", category: "Defaults")]
	protected float m_fCruiseSpeed;

	[Attribute("50", UIWidgets.EditBox, "Height the flight path keeps over the ground ahead (trees and buildings are not seen: allow for them), metres", category: "Terrain")]
	protected float m_fTerrainClearance;

	[Attribute("25", UIWidgets.EditBox, "Ground ahead looked at for the terrain floor, seconds of flight", category: "Terrain")]
	protected float m_fTerrainLookAhead;

	[Attribute("400", UIWidgets.EditBox, "A route point counts as reached within this distance, metres", category: "Navigation")]
	protected float m_fArriveRadius;

	[Attribute("1.5", UIWidgets.EditBox, "Bank angle per degree of heading error", category: "Navigation")]
	protected float m_fHeadingGain;

	[Attribute("0.07", UIWidgets.EditBox, "Wanted climb rate per metre of altitude error, 1/s", category: "Gains")]
	protected float m_fAltitudeGain;

	[Attribute("0.4", UIWidgets.EditBox, "Pitch per m/s of climb rate error, degrees", category: "Gains")]
	protected float m_fClimbGain;

	[Attribute("0.12", UIWidgets.EditBox, "Pitch trim found per m/s of climb rate error and second", category: "Gains")]
	protected float m_fPitchTrimRate;

	[Attribute("0.12", UIWidgets.EditBox, "Elevator per degree of pitch error", category: "Gains")]
	protected float m_fPitchGain;

	[Attribute("0.08", UIWidgets.EditBox, "Elevator per degree a second of pitch rate (damping)", category: "Gains")]
	protected float m_fPitchDamping;

	[Attribute("0.01", UIWidgets.EditBox, "Elevator trim found per degree of pitch error and second: the steady elevator the attitude needs at this speed, weight and balance, as a pilot trims it", category: "Gains")]
	protected float m_fElevatorTrimRate;

	[Attribute("0", UIWidgets.EditBox, "Elevator trim it starts flying with (the steady up elevator this aircraft usually needs in level flight); it learns from there", category: "Gains")]
	protected float m_fElevatorTrimStart;

	[Attribute("0.04", UIWidgets.EditBox, "Aileron per degree of bank error", category: "Gains")]
	protected float m_fRollGain;

	[Attribute("0.03", UIWidgets.EditBox, "Aileron per degree a second of roll rate (damping)", category: "Gains")]
	protected float m_fRollDamping;

	[Attribute("0.5", UIWidgets.EditBox, "Largest aileron input", category: "Gains")]
	protected float m_fMaxAileron;

	[Attribute("0.012", UIWidgets.EditBox, "Throttle per km/h of speed error", category: "Gains")]
	protected float m_fSpeedGain;

	[Attribute("0.006", UIWidgets.EditBox, "Throttle trim found per km/h of speed error and second", category: "Gains")]
	protected float m_fThrottleTrimRate;

	[Attribute("0.04", UIWidgets.EditBox, "Throttle added per m/s of wanted climb rate", category: "Gains")]
	protected float m_fClimbThrottle;

	[Attribute("8", UIWidgets.EditBox, "Extra nose-up pitch in a bank, degrees per unit of (load factor - 1): holds the height in turns", category: "Gains")]
	protected float m_fBankPitch;

	[Attribute("10", UIWidgets.EditBox, "Altitude errors smaller than this are eased in gently (no hunting about the target), metres", category: "Smoothing")]
	protected float m_fAltitudeDeadband;

	[Attribute("1.5", UIWidgets.EditBox, "Fastest change of the wanted climb rate, m/s each second", category: "Smoothing")]
	protected float m_fClimbSlew;

	[Attribute("3", UIWidgets.EditBox, "Fastest change of the wanted pitch, degrees a second", category: "Smoothing")]
	protected float m_fPitchSlew;

	[Attribute("10", UIWidgets.EditBox, "Fastest change of the wanted bank, degrees a second", category: "Smoothing")]
	protected float m_fBankSlew;

	[Attribute("0.25", UIWidgets.EditBox, "Stick smoothing time, seconds", category: "Smoothing")]
	protected float m_fStickSmoothing;

	[Attribute("0.3", UIWidgets.EditBox, "Fastest throttle movement, full travel a second", category: "Smoothing")]
	protected float m_fThrottleSlew;

	[Attribute("3", UIWidgets.EditBox, "Fastest drop of the terrain floor once past high ground, m/s", category: "Terrain")]
	protected float m_fFloorDecay;

	[Attribute("1", UIWidgets.CheckBox, "Stall protection: ease the bank and the pull, add power, while the wing nears its stall (ADM_FixedWingSimulation StallMargin)", category: "Limits")]
	protected bool m_bStallProtection;

	// commands: set on the authority, flown by the machine simulating the aircraft
	[RplProp()]
	protected R3D_EAutopilotMode m_eMode;
	[RplProp()]
	protected float m_fAltitude;		// above sea level, metres
	[RplProp()]
	protected float m_fSpeed;			// km/h
	[RplProp()]
	protected float m_fHeading;			// HOLD: degrees
	[RplProp()]
	protected ref array<vector> m_aRoute = {};	// ROUTE: x, altitude above sea level, z
	[RplProp()]
	protected bool m_bLoop;				// ROUTE: start again after the last point; otherwise orbit it
	[RplProp()]
	protected int m_iRouteIndex;
	[RplProp()]
	protected vector m_vOrbitCentre;
	[RplProp()]
	protected float m_fOrbitRadius;
	[RplProp()]
	protected bool m_bOrbitRight;
	[RplProp()]
	protected vector m_vRwyThreshold;	// LAND: runway threshold on the centreline (y: runway elevation)
	[RplProp()]
	protected float m_fRwyHeading;		// LAND: landing direction, degrees
	[RplProp()]
	protected float m_fRwyLength;		// LAND: metres from the threshold

	// landing (on the simulating machine)
	protected R3D_ELandPhase m_eLandPhase;
	protected bool m_bGlideCaptured;
	protected float m_fGlideAlt;
	protected float m_fGearCmdAt = -10;
	protected float m_fGroundSince = -1;
	protected float m_fRolloutAt;
	protected float m_fAlongRunway;		// metres past the threshold
	protected float m_fOffCentreline;	// metres, + right of it
	protected float m_fWheelAGL;		// wheels above the ground, metres
	protected int m_iGoArounds;
	protected bool m_bLandingAborted;
	[RplProp()]
	protected int m_iLandingSeq;		// bumped by every landing command: the simulating owner starts the landing afresh
	protected int m_iLandingSeqSeen;
	protected bool m_bStopSent;			// owner (client): told the authority the landing stopped
	protected float m_fRouteAskedAt;
	protected int m_iRouteAsked = -1;	// owner (client): asked the authority to move on from this waypoint
	[RplProp()]
	protected int m_iRouteSeq;			// bumped by every new route: the simulating owner forgets its waypoint state
	protected int m_iRouteSeqSeen;
	protected bool m_bDownwind;			// ENTRY from inside the gate: flying the downwind leg out past it
	protected float m_fDownwindSide = 1;	// which side of the centreline the downwind leg is on (1 right, -1 left)
	protected string m_sGoAroundReason;
	protected float m_fPredictedStop;
	protected bool m_bInFlare;
	protected float m_fFlareFrac;		// 1 at the flare height, 0 on the runway
	protected float m_fFlareEntryPitch;	// pitch when the flare began
	protected float m_fFlareElevator;	// up elevator the flare has found it needs
	protected float m_fLineTrim;		// metres the centreline aim is moved to take out a steady drift off it
	protected float m_fMarginSpeed;		// km/h added to the approach speed for the stall margin

	protected ADM_AirplaneControllerComponent m_Controller;
	protected ADM_AirplaneInput m_Input;
	protected RplComponent m_Rpl;
	protected SCR_DamageManagerComponent m_Damage;

	// controller state (on the simulating machine)
	protected float m_fPitchTrim = 2;
	protected float m_fThrottleTrim = 0.5;
	protected float m_fLastPitch;
	protected float m_fLastRoll;
	protected float m_fPitchRate;
	protected float m_fRollRate;
	protected bool m_bFlying;			// flew last frame (state above is current)
	protected float m_fTerrainFloor;	// lowest altitude the flight path keeps now, above sea level
	protected float m_fNextTerrain;
	protected float m_fWantBank;
	protected float m_fWantAltitude;
	protected float m_fRawFloor;
	protected float m_fClimbWant;
	protected float m_fPitchWant;
	protected float m_fElevator;
	protected float m_fElevatorTrim;	// steady elevator found for the attitude (integrator)
	protected float m_fAileron;
	protected float m_fElevatorHand;	// the smoothed part of the stick (attitude error and trim); the damping goes on top
	protected float m_fAileronHand;
	protected static const float RATE_FILTER_TIME = 0.03;	// seconds: the pitch and roll rates' filter
	protected static const float LOW_BANK_START = 30;	// metres below the wanted height where the bank starts to shallow
	protected static const float LOW_BANK_SPAN = 120;	// ... over this many metres more
	protected static const float LOW_BANK_MIN = 15;		// ... down to this bank, degrees
	protected static const float ENERGY_HEIGHT_MAX = 150;	// metres: most height error the power counts as speed
	protected float m_fThrottle = 0.5;
	protected float m_fStallMargin = 30;
	protected float m_fLastYaw;
	protected float m_fTurnRate;		// degrees a second, + right
	protected ADM_FixedWingSimulation m_Sim;
	protected R3D_TerrainAwarenessComponent m_Taws;
	protected int m_iTurnPoint = -1;		// route point m_fTurnedOnPoint counts for
	protected float m_fTurnedOnPoint;	// degrees turned since heading for that point
	protected bool m_bApproached;		// flew at that point from close by

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(owner.FindComponent(ADM_AirplaneInput));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_Damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		m_Taws = R3D_TerrainAwarenessComponent.Cast(owner.FindComponent(R3D_TerrainAwarenessComponent));
		if (m_fSpeed <= 0)
			m_fSpeed = m_fCruiseSpeed;
		// the landing speeds are for the prefab's empty weight (the physics mass before anything is loaded)
		if (m_fReferenceMass <= 0 && owner.GetPhysics())
			m_fReferenceMass = owner.GetPhysics().GetMass();
		SetEventMask(owner, EntityEvent.FRAME);
	}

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

	//! Fly a heading (degrees) at an altitude above sea level (metres) and speed (km/h; 0 for the cruise speed)
	void EngageHold(float heading, float altitude, float speedKmh = 0)
	{
		if (!IsAuthority())
			return;
		m_eMode = R3D_EAutopilotMode.HOLD;
		m_fHeading = heading;
		m_fAltitude = altitude;
		SetSpeed(speedKmh);
		Replication.BumpMe();
	}

	//! Fly through points (x, altitude above sea level, z), at a speed (km/h; 0 for the cruise speed). After the last
	//! point it starts again (loop), or orbits the last point.
	void EngageRoute(notnull array<vector> points, float speedKmh = 0, bool loop = false)
	{
		if (!IsAuthority() || points.IsEmpty())
			return;
		m_eMode = R3D_EAutopilotMode.ROUTE;
		m_aRoute.Copy(points);
		m_iRouteIndex = 0;
		m_iRouteSeq++;
		m_bLoop = loop;
		m_fAltitude = points[0][1];
		SetSpeed(speedKmh);
		Replication.BumpMe();
	}

	//! Circle a point (its y is ignored) at a radius (metres), to the right (clockwise seen from above) or left
	void EngageOrbit(vector centre, float radius, bool right, float altitude, float speedKmh = 0)
	{
		if (!IsAuthority())
			return;
		SetSpeed(speedKmh);
		m_eMode = R3D_EAutopilotMode.ORBIT;
		m_vOrbitCentre = centre;
		m_fOrbitRadius = Math.Max(radius, TurnRadius(m_fSpeed) * 1.1);
		m_bOrbitRight = right;
		m_fAltitude = altitude;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	// The landing profile: normal, or the assault landing for a short runway (steep, short, firm)
	//! Short runway: the assault landing (decided from the replicated runway length, so on every machine alike)
	bool IsAssaultLanding() { return m_fAssaultBelow > 0 && m_fRwyLength > 0 && m_fRwyLength < m_fAssaultBelow; }
	protected float GlideSlope()
	{
		if (IsAssaultLanding())
			return m_fAssaultGlideSlope;
		return m_fGlideSlope;
	}
	protected float LandingAimPoint()
	{
		if (IsAssaultLanding())
			return m_fAssaultAimPoint;
		return m_fAimPoint;
	}
	protected float FlareHeight()
	{
		if (IsAssaultLanding())
			return m_fAssaultFlareHeight;
		return m_fFlareHeight;
	}
	protected float TouchdownSink()
	{
		if (IsAssaultLanding())
			return m_fAssaultTouchdownSink;
		return m_fTouchdownSink;
	}
	protected float FlareTime()
	{
		if (IsAssaultLanding())
			return m_fAssaultFlareTime;
		return m_fFlareTime;
	}
	protected float MaxDescent()
	{
		if (IsAssaultLanding() && m_eMode == R3D_EAutopilotMode.LAND)
			return Math.Max(m_fMaxDescent, m_fAssaultMaxDescent);
		return m_fMaxDescent;
	}
	//! Seconds on the wheels before reverse thrust and brakes (at once in an assault landing)
	protected float ReverseDelay()
	{
		if (IsAssaultLanding())
			return 0.3;
		return 1.5;
	}

	//! Land on a runway: threshold is the start of the usable runway on its centreline (its y is the runway elevation;
	//! 0 or less: the ground there), heading the landing direction (degrees), length the usable metres from the
	//! threshold. Flies to a gate m_fFinalLength out on the extended centreline, lowers the gear and flaps, flies the
	//! glide path to the aim point, flares, touches down and stops on the runway. Then the autopilot disengages with the
	//! parking brake set.
	void EngageLanding(vector threshold, float heading, float length)
	{
		if (!IsAuthority())
			return;
		if (threshold[1] <= 0)
			threshold[1] = GetOwner().GetWorld().GetSurfaceY(threshold[0], threshold[2]);
		m_eMode = R3D_EAutopilotMode.LAND;
		m_vRwyThreshold = threshold;
		m_fRwyHeading = heading;
		m_fRwyLength = length;
		m_fSpeed = (m_fApproachSpeed + m_fApproachExtra) * WeightFactor();
		m_iLandingSeq++;
		m_fAltitude = GateAltitude();
		StartLandingLocal();
		Replication.BumpMe();
	}

	//! Landing state is kept where the aircraft is simulated: reset it there for every new landing command
	protected void StartLandingLocal()
	{
		m_iLandingSeqSeen = m_iLandingSeq;
		m_iGoArounds = 0;
		m_bLandingAborted = false;
		m_bStopSent = false;
		m_sGoAroundReason = "";
		ResetLanding();
	}

	protected void ResetLanding()
	{
		m_eLandPhase = R3D_ELandPhase.ENTRY;
		m_bGlideCaptured = false;
		m_fGroundSince = -1;
		m_fLineTrim = 0;
		m_bInFlare = false;
		m_fMarginSpeed = 0;
		m_fPredictedStop = 0;
		m_bDownwind = false;
	}

	//------------------------------------------------------------------------------------------------
	//! Where the aircraft would stop (metres past the threshold) if it touched down now or at the aim point, whichever
	//! is later: touchdown at m_fTouchdownSpeedShare of the speed now, then braking and reverse thrust.
	//! Brakes slow any weight about alike (their grip grows with the weight); reverse thrust is a fixed force, so it
	//! slows a heavy aircraft less.
	float PredictStop(float along, float groundSpeed)
	{
		// the flare bleeds the speed down to the touchdown speed: near the runway the speed now is nearly it
		float share = m_fTouchdownSpeedShare;
		if (m_bInFlare)
			share = 1 - (1 - m_fTouchdownSpeedShare) * Math.Clamp(m_fFlareFrac, 0, 1);
		if (m_eLandPhase == R3D_ELandPhase.ROLLOUT)
			share = 1;
		float v = groundSpeed * share;
		float decel = Math.Max(m_fBrakeDecel + m_fReverseForce / Math.Max(MassKg(), 1000), 0.5);
		// where the wheels will touch: on the approach, the flare starts where the glide path reaches the flare height
		// and floats m_fFlareTime at about this speed (a fast, heavy aircraft floats much further); in the flare, the
		// part of it still to come
		float touchdown = along;
		if (m_eLandPhase != R3D_ELandPhase.ROLLOUT)
		{
			float flareStart = LandingAimPoint() - FlareHeight() / Math.Max(Math.Tan(GlideSlope() * Math.DEG2RAD), 0.01);
			float floatTime = FlareTime();
			if (m_bInFlare)
				floatTime *= Math.Clamp(m_fFlareFrac, 0, 1);
			else
				along = Math.Max(along, flareStart);
			touchdown = along + groundSpeed * floatTime;
		}
		return touchdown + v * v / (2 * decel);
	}

	protected float MassKg()
	{
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return 1;
		return ph.GetMass();
	}

	//------------------------------------------------------------------------------------------------
	//! Simulating machine: full power, climb away, back to the gate for another try; after m_iLandingAttempts tries
	//! the landing is called off and the aircraft circles the airfield at the gate altitude
	protected void GoAround(string reason)
	{
		m_iGoArounds++;
		m_sGoAroundReason = reason;
		Print(string.Format("R3D_AutopilotComponent: go-around after landing attempt %1 of %2: %3", m_iGoArounds, m_iLandingAttempts, reason), LogLevel.NORMAL);
		ResetLanding();
		m_eLandPhase = R3D_ELandPhase.GOAROUND;
		m_fThrottle = 1;
		m_fThrottleTrim = 1;
		// the last attempt: called off once it has climbed away (GOAROUND phase)
		if (m_iGoArounds >= m_iLandingAttempts)
			m_bLandingAborted = true;
	}

	//------------------------------------------------------------------------------------------------
	//! Go around now, from the final approach or the flare (a pilot's or a mission's call, or a test): the same
	//! go-around the autopilot flies on its own, counted against m_iLandingAttempts. Call it on the authority or on the
	//! simulating owner; the authority passes it on to an owning client. True if flown here, or (authority, client
	//! owner) passed on: the owner still ignores it unless it is on final or in the flare of that same landing. False if
	//! not landing, or here not on final or in the flare.
	bool CommandGoAround(string reason)
	{
		if (m_eMode != R3D_EAutopilotMode.LAND)
			return false;
		if (m_Rpl && !m_Rpl.IsOwner())
		{
			if (!IsAuthority())
				return false;
			Rpc(RpcDo_GoAround, reason, m_iLandingSeq);
			return true;
		}
		return GoAroundOnFinal(reason);
	}

	//! Owning client: the authority's CommandGoAround, only for the landing it was given for
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_GoAround(string reason, int landingSeq)
	{
		// only once this machine flies that landing itself (its phase belongs to the landing it last started)
		if (landingSeq == m_iLandingSeq && landingSeq == m_iLandingSeqSeen)
			GoAroundOnFinal(reason);
	}

	protected bool GoAroundOnFinal(string reason)
	{
		if (m_eMode != R3D_EAutopilotMode.LAND)
			return false;
		if (m_eLandPhase != R3D_ELandPhase.FINAL && m_eLandPhase != R3D_ELandPhase.FLARE)
			return false;
		GoAround(reason);
		return true;
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AbortLanding()
	{
		AbortLanding();
	}

	//! Simulating owner (a client) reached waypoint index: the authority moves on (only if it is still that one)
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_NextRoutePoint(int index, int routeSeq)
	{
		// a late request from an earlier route does not move the new one on
		if (m_eMode == R3D_EAutopilotMode.ROUTE && routeSeq == m_iRouteSeq && index == m_iRouteIndex)
			NextRoutePoint();
	}

	//! Simulating owner (a client): the landing finished, stopped on the runway
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_LandingStopped(int landingSeq)
	{
		// a late report from an earlier landing does not end a new one
		if (landingSeq != m_iLandingSeq)
			return;
		Print(string.Format("R3D_AutopilotComponent: the simulating client reports the landing stopped (mode here %1)", typename.EnumToString(R3D_EAutopilotMode, m_eMode)), LogLevel.NORMAL);
		if (m_eMode == R3D_EAutopilotMode.LAND)
			Disengage();
	}

	//! Authority: landing called off, circle the airfield at the gate altitude
	protected void AbortLanding()
	{
		m_bLandingAborted = true;
		vector dir, right;
		RunwayAxes(dir, right);
		vector centre = m_vRwyThreshold + dir * (m_fRwyLength * 0.5);
		EngageOrbit(centre, 3000, true, GateAltitude() + 150, (m_fApproachSpeed + m_fApproachExtra) * WeightFactor() + 30);
	}

	//! The landing was called off after m_iLandingAttempts tries; the aircraft circles the airfield
	bool IsLandingAborted()
	{
		return m_bLandingAborted;
	}

	//! Why the last go-around was flown
	string GetGoAroundReason()
	{
		return m_sGoAroundReason;
	}

	//! Last predicted stop, metres past the threshold (0 before the short final)
	float GetPredictedStop()
	{
		return m_fPredictedStop;
	}

	//! Altitude the final approach starts at: the glide path m_fFinalLength out, above sea level
	protected float GateAltitude()
	{
		return m_vRwyThreshold[1] + m_fWheelHeight + (m_fFinalLength + LandingAimPoint()) * Math.Tan(GlideSlope() * Math.DEG2RAD);
	}

	//! Leave the controls where they are and stop flying
	void Disengage()
	{
		if (!IsAuthority())
			return;
		m_eMode = R3D_EAutopilotMode.OFF;
		Replication.BumpMe();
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

	//! Authority: start in the air: engines running, gear up, flying straight ahead at speedKmh, then hold the
	//! heading and present altitude (call another Engage* after this to fly something else)
	void HotStart(float speedKmh = 0)
	{
		if (!IsAuthority() || !m_Controller)
			return;
		IEntity owner = GetOwner();
		SetSpeed(speedKmh);
		m_Controller.HotStart(0.6, true);
		Physics ph = owner.GetPhysics();
		if (ph)
		{
			ph.SetVelocity(owner.GetTransformAxis(2) * (m_fSpeed / 3.6));
			ph.SetAngularVelocity(vector.Zero);
		}
		m_fThrottleTrim = 0.6;
		m_fPitchTrim = 2;
		m_bFlying = false;
		EngageHold(owner.GetYawPitchRoll()[0], owner.GetOrigin()[1], m_fSpeed);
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

	bool IsEngaged()
	{
		return m_eMode != R3D_EAutopilotMode.OFF;
	}

	//! Route point being flown to
	int GetRouteIndex()
	{
		return m_iRouteIndex;
	}

	//! Altitude the autopilot is flying to now (the commanded one, or higher over high ground), above sea level
	float GetWantedAltitude()
	{
		return m_fWantAltitude;
	}

	//! Lowest altitude the flight path keeps over the ground ahead, above sea level
	float GetTerrainFloor()
	{
		return m_fTerrainFloor;
	}

	//! LAND: where the landing has got to (on the machine flying it)
	R3D_ELandPhase GetLandPhase()
	{
		return m_eLandPhase;
	}

	//! LAND: metres past the threshold along the runway, and off the centreline (+ right)
	void GetRunwayPosition(out float along, out float off)
	{
		along = m_fAlongRunway;
		off = m_fOffCentreline;
	}

	//! LAND: flying the glide path (or below it: flare, rollout)
	bool IsGlideCaptured()
	{
		return m_bGlideCaptured;
	}

	//! LAND: missed approaches flown
	int GetGoArounds()
	{
		return m_iGoArounds;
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
		if (m_Input.IsControlActive())
			return false;
		if (m_Damage && m_Damage.GetState() == EDamageState.DESTROYED)
			return false;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!FliesHere())
		{
			m_bFlying = false;
			return;
		}
		if (timeSlice <= 0)
			return;

		Physics ph = owner.GetPhysics();
		if (!ph)
			return;
		vector pos = owner.GetOrigin();
		vector vel = ph.GetVelocity();
		float kmh = vel.Length() * 3.6;
		float pitch = Math.Asin(Math.Clamp(owner.GetTransformAxis(2)[1], -1, 1)) * Math.RAD2DEG;
		float roll = owner.GetYawPitchRoll()[2];
		float yaw = owner.GetYawPitchRoll()[0];
		if (!m_bFlying)
		{
			m_fLastPitch = pitch;
			m_fLastRoll = roll;
			m_fLastYaw = yaw;
			m_fPitchRate = 0;
			m_fRollRate = 0;
			m_fTurnRate = 0;
			m_fNextTerrain = 0;
			m_fClimbWant = vel[1];
			m_fPitchWant = pitch;
			m_fWantBank = roll;
			m_fThrottle = m_Input.GetThrustLever();
			m_fElevator = 0;
			m_fElevatorTrim = m_fElevatorTrimStart;
			m_fAileron = 0;
			m_fElevatorHand = 0;
			m_fAileronHand = 0;
			m_fRawFloor = 0;
			m_fTerrainFloor = 0;
		}
		m_bFlying = true;
		// rates for the damping, lightly filtered over a fixed time (a per-frame factor delays them more at a higher
		// frame rate, and late damping is what lets the pitch loop swing)
		float rateK = timeSlice / (RATE_FILTER_TIME + timeSlice);
		float dRoll = roll - m_fLastRoll;
		if (dRoll > 180)
			dRoll -= 360;
		else if (dRoll < -180)
			dRoll += 360;
		m_fPitchRate += ((pitch - m_fLastPitch) / timeSlice - m_fPitchRate) * rateK;
		m_fRollRate += (dRoll / timeSlice - m_fRollRate) * rateK;
		float dYaw = yaw - m_fLastYaw;
		if (dYaw > 180)
			dYaw -= 360;
		else if (dYaw < -180)
			dYaw += 360;
		m_fTurnRate = m_fTurnRate * 0.9 + 0.1 * dYaw / timeSlice;
		m_fLastPitch = pitch;
		m_fLastRoll = roll;
		m_fLastYaw = yaw;

		// terrain floor: rises at once over high ground ahead, falls away slowly once past it (no hunting over every crest)
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (now >= m_fNextTerrain)
		{
			m_fNextTerrain = now + 0.25;
			m_fRawFloor = TerrainFloor(owner, pos, vel);
		}
		if (m_fRawFloor > m_fTerrainFloor)
			m_fTerrainFloor = m_fRawFloor;
		else
			m_fTerrainFloor = Math.Max(m_fRawFloor, m_fTerrainFloor - m_fFloorDecay * timeSlice);

		// stall protection: closer than the warning margin, give up bank and pull in proportion, and add power
		float stallEase = 1;
		if (m_bStallProtection && m_Sim)
		{
			// the main wing's pitch-up stall: a tailplane or negative stall is made worse by easing the nose down
			m_fStallMargin = m_Sim.GetWingStallMargin();
			float warn = Math.Max(m_Sim.GetStallWarnMargin(), 0.5);
			if (m_fStallMargin < warn)
				stallEase = Math.Clamp(m_fStallMargin / warn, 0, 1);
		}

		// landing: phase, gear and flaps, speed and glide path; on the wheels it steers the rollout itself
		float wantKmh = m_fSpeed;
		float glideClimb;
		bool landing = m_eMode == R3D_EAutopilotMode.LAND;
		bool flare;
		bool goAround;
		if (landing)
		{
			if (UpdateLanding(owner, pos, vel, kmh, pitch, roll, timeSlice, wantKmh, glideClimb))
				return;
			flare = m_eLandPhase == R3D_ELandPhase.FLARE;
			goAround = m_eLandPhase == R3D_ELandPhase.GOAROUND;
			if (flare)
				stallEase = 1;	// at the flare the wing works close to its stall on purpose: the pitch cap guards the tail
		}

		// where to: a direction to fly, and a bank to hold in a steady turn (the orbit)
		float bankFF;
		vector dir = WantedDirection(owner, pos, vel, bankFF);
		if (landing && m_bGlideCaptured)
			m_fWantAltitude = m_fGlideAlt;
		else
			m_fWantAltitude = Math.Max(m_fAltitude, m_fTerrainFloor);

		// heading error -> bank, eased in and out at m_fBankSlew
		vector local = owner.VectorToLocal(dir);
		float hdgErr = Math.Atan2(local[0], local[2]) * Math.RAD2DEG;
		float bankLimit = m_fMaxBank * (0.3 + 0.7 * stallEase);
		if (landing && m_eLandPhase == R3D_ELandPhase.FINAL && m_bGlideCaptured)
			bankLimit = Math.Min(bankLimit, 20);
		else if (flare)
			bankLimit = Math.Min(bankLimit, 4);
		else if (landing && m_eLandPhase == R3D_ELandPhase.GOAROUND)
			bankLimit = Math.Min(bankLimit, 5);	// wings level until it has climbed away
		// a heavy aircraft turns gently while it is low and slow for the landing: the wing has little to spare for the
		// load factor of a steep bank (45 deg empty, about 26 at 59 t)
		if (landing)
		{
			float wf = WeightFactor();
			bankLimit = Math.Min(bankLimit, m_fMaxBank / Math.Max(wf * wf, 1));
		}
		// well below the wanted height: height first, the turn shallow until it is back (in a steep bank the wing has
		// little lift to spare for the climb, and a heavy aircraft sank hundreds of metres turning to catch up). Held
		// while climbing back too: let go at the first climb, the steep bank took the climb away again.
		else
		{
			float lowBy = m_fWantAltitude - pos[1];
			if (lowBy > LOW_BANK_START)
			{
				float lowFrac = Math.Clamp((lowBy - LOW_BANK_START) / LOW_BANK_SPAN, 0, 1);
				bankLimit = Math.Min(bankLimit, m_fMaxBank - (m_fMaxBank - LOW_BANK_MIN) * lowFrac);
			}
		}
		float bankTarget = Math.Clamp(bankFF + hdgErr * m_fHeadingGain, -bankLimit, bankLimit);
		m_fWantBank = Slew(m_fWantBank, bankTarget, m_fBankSlew * timeSlice);

		// altitude -> wanted climb rate (soft inside the deadband, rate-limited) -> pitch, with a slow trim term that
		// finds the level-flight pitch at any speed
		float vs = vel[1];
		float altErr = m_fWantAltitude - pos[1];
		float band = Math.Max(m_fAltitudeDeadband, 1);
		if (Math.AbsFloat(altErr) < band)
			altErr = altErr * Math.AbsFloat(altErr) / band;
		float climbTarget = Math.Clamp(altErr * m_fAltitudeGain, -MaxDescent(), m_fMaxClimb);
		// high ground close ahead and the floor well above: climb at once, not eased
		float slew = m_fClimbSlew;
		if (m_fTerrainFloor > pos[1] + 30 && !(landing && m_bGlideCaptured))
			slew *= 3;
		// on the glide path the landing sets the climb rate (the path's descent plus a correction)
		if (landing && m_bGlideCaptured)
		{
			climbTarget = glideClimb;
			if (flare)
				slew *= 2;
		}
		// a go-around from low on the approach: the sink stopped at once, not eased out over seconds onto the runway
		if (goAround)
			slew = Math.Max(slew, m_fClimbSlew * 3);
		m_fClimbWant = Slew(m_fClimbWant, climbTarget, slew * timeSlice);
		// in a bank the lift tilts: more pitch for the load factor 1 / cos(bank), so the turn holds its height
		float bankRad = Math.Min(Math.AbsFloat(roll), 70) * Math.DEG2RAD;
		float bankComp = (1 / Math.Cos(bankRad) - 1) * m_fBankPitch;
		// the terrain awareness fly-up has the stick: the trims are not learnt from a pull they did not make
		bool tawsHasStick = m_Taws && m_Taws.OverridesInput(ADM_InputType.Elevator);
		if (!tawsHasStick)
			m_fPitchTrim = Math.Clamp(m_fPitchTrim + (m_fClimbWant - vs) * m_fPitchTrimRate * timeSlice, -8, 10);
		float maxPitch = m_fMaxPitch;
		// near the stall the nose may not come up any more, and well into the warning it is eased down; not a fixed
		// amount below the attitude of the moment, which ratchets the nose down frame after frame into a dive
		if (stallEase < 1)
			maxPitch = Math.Min(maxPitch, pitch + 1 - (1 - stallEase) * 3);
		if (flare)
			maxPitch = Math.Min(maxPitch, m_fMaxFlarePitch);
		float pitchTarget = Math.Clamp(m_fPitchTrim + bankComp + (m_fClimbWant - vs) * m_fClimbGain, m_fMinPitch, maxPitch);
		float pitchSlew = m_fPitchSlew;
		if (flare)
		{
			// the flare: the nose comes up from the approach attitude to the landing attitude as the wheels near the
			// runway, reaching it a little above the ground, so the main wheels touch first. The sink rate term can
			// only add to it (a high sink rate pulls more), never take the nose back down.
			// the sink rate term rounds out the descent; the attitude comes in over the last half (the last few
			// metres) only: raised earlier, the aircraft levels off high, floats down the runway and stalls onto it
			float rise = Math.Clamp((0.5 - m_fFlareFrac) / 0.5, 0, 1);
			float attitude = m_fFlareEntryPitch + (m_fTouchdownPitch - m_fFlareEntryPitch) * rise;
			pitchTarget = Math.Clamp(Math.Max(pitchTarget, attitude), m_fMinPitch, maxPitch);
			pitchSlew = Math.Max(pitchSlew, 5);
		}
		// go-around: the nose straight up to the go-around attitude with full power (from the approach's nose-down glide
		// the climb terms alone took seconds to get there, sinking onto the runway meanwhile)
		if (goAround)
		{
			// wheels still on or close to the runway (a touch-and-go): no more than the flare's tail-safe attitude
			if (m_fWheelAGL < 3)
				maxPitch = Math.Min(maxPitch, m_fMaxFlarePitch);
			pitchTarget = Math.Clamp(Math.Max(pitchTarget, m_fGoAroundPitch), m_fMinPitch, maxPitch);
			pitchSlew = Math.Max(pitchSlew, 4);
		}
		m_fPitchWant = Slew(m_fPitchWant, pitchTarget, pitchSlew * timeSlice);
		if (stallEase < 1)
			m_fPitchWant = Math.Min(m_fPitchWant, maxPitch);

		float pitchGain = m_fPitchGain;
		float elevatorBoost = 0;
		if (flare)
		{
			// power at idle and the speed falling: the elevator a held attitude needs grows, so the flare pulls harder
			// and keeps pulling (integrator) until the landing attitude is reached
			pitchGain *= 2;
			m_fFlareElevator = Math.Clamp(m_fFlareElevator + (m_fPitchWant - pitch) * 0.2 * timeSlice, 0, 0.6);
			elevatorBoost = m_fFlareElevator;
		}
		else
			m_fFlareElevator = 0;
		// elevator trim: the steady elevator the held attitude needs (a nose-heavy aircraft holds up elevator all the
		// time). Without it the attitude settles short of the wanted one, the climb loop's pitch trim winds up against
		// its limit, the aircraft sinks in the turn and the stick swings from pull to push when it overshoots. Not
		// wound further into a stop the elevator is already at. Held through the flare (its own integrator pulls there)
		// and while the terrain awareness fly-up has the stick.
		float pitchErr = m_fPitchWant - pitch;
		// stick smoothing: a first-order lag on what the attitude asks for, so the surfaces move like a pilot's hands,
		// not a switch; held within the stick's travel. The rate damping goes on after it, undelayed: smoothed with the
		// rest it came a quarter of a swing late and the pitch rocked about a degree either way once a second. The
		// rates are smooth themselves.
		float k = 1;
		if (m_fStickSmoothing > 0)
			k = Math.Clamp(timeSlice / m_fStickSmoothing, 0, 1);
		m_fElevatorHand += (pitchErr * pitchGain + 0.05 + m_fElevatorTrim + elevatorBoost - m_fElevatorHand) * k;
		m_fElevatorHand = Math.Clamp(m_fElevatorHand, -0.6, 1);
		m_fAileronHand += ((m_fWantBank - roll) * m_fRollGain - m_fAileronHand) * k;
		m_fAileronHand = Math.Clamp(m_fAileronHand, -m_fMaxAileron, m_fMaxAileron);
		float elevCmd = m_fElevatorHand - m_fPitchRate * m_fPitchDamping;
		// elevator trim: not wound further into a stop the stick is already at
		if (!flare && !tawsHasStick && !((elevCmd >= 1 && pitchErr > 0) || (elevCmd <= -0.6 && pitchErr < 0)))
			m_fElevatorTrim = Math.Clamp(m_fElevatorTrim + pitchErr * m_fElevatorTrimRate * timeSlice, -0.4, 1);
		m_fElevator = Math.Clamp(elevCmd, -0.6, 1);
		m_fAileron = Math.Clamp(m_fAileronHand - m_fRollRate * m_fRollDamping, -m_fMaxAileron, m_fMaxAileron);

		// speed -> throttle, with a slow trim term and the power a climb needs, moved at m_fThrottleSlew
		float spdErr = wantKmh - kmh;
		// the power sets the total energy: height still to gain counts as speed still to gain (the speed a dive
		// back up to the wanted height would cost). Without it, the speed a sinking aircraft picks up cut the power
		// to idle and it sank further. Not on the glide path, where the landing manages its own speed.
		float powerErr = spdErr;
		if (!(landing && m_bGlideCaptured))
		{
			float v = kmh / 3.6;
			// height within the altitude deadband does not count: holding a few metres off would trim the speed off
			float heightErr = m_fWantAltitude - pos[1];
			float outside = Math.Max(Math.AbsFloat(heightErr) - Math.Max(m_fAltitudeDeadband, 1), 0);
			if (heightErr < 0)
				outside = -outside;
			float lowE = Math.Clamp(outside, -ENERGY_HEIGHT_MAX, ENERGY_HEIGHT_MAX);
			float vEnergy = Math.Sqrt(Math.Max(v * v + 2 * 9.81 * lowE, 1));
			powerErr = spdErr + (vEnergy - v) * 3.6;
		}
		m_fThrottleTrim = Math.Clamp(m_fThrottleTrim + powerErr * m_fThrottleTrimRate * timeSlice, m_fMinThrottle, 1);
		float throttleTarget = Math.Clamp(m_fThrottleTrim + powerErr * m_fSpeedGain + m_fClimbWant * m_fClimbThrottle, m_fMinThrottle, 1);
		// stall protection adds power: all of it, except on the glide path, where the landing adds speed and the power
		// grows with how deep into the warning it is
		if (stallEase < 1)
		{
			if (landing && m_bGlideCaptured)
				throttleTarget = Math.Max(throttleTarget, throttleTarget + (1 - stallEase) * 0.6);
			else
				throttleTarget = 1;
		}
		// well below the wanted speed (a heavy aircraft, a climb): full power until it catches up
		if (spdErr > 25 || (landing && m_eLandPhase == R3D_ELandPhase.GOAROUND))
			throttleTarget = 1;
		throttleTarget = Math.Min(throttleTarget, 1);
		if (flare)
			throttleTarget = 0;	// power to idle in the flare
		m_fThrottle = Slew(m_fThrottle, throttleTarget, m_fThrottleSlew * timeSlice);

		m_Input.SetPilotControls(m_fAileron * m_iRollRightSign, m_fElevator * m_iPullSign, 0);
		m_Input.SetPilotThrust(m_fThrottle);
		m_Input.SetPilotSteer(0);
	}

	//------------------------------------------------------------------------------------------------
	// Landing

	protected void RunwayAxes(out vector dir, out vector right)
	{
		float h = m_fRwyHeading * Math.DEG2RAD;
		dir = Vector(Math.Sin(h), 0, Math.Cos(h));
		right = Vector(dir[2], 0, -dir[0]);
	}

	//! Phase, gear, flaps, speed and the glide path climb rate. Returns true when it flew the frame itself (on the
	//! wheels: the rollout).
	protected bool UpdateLanding(IEntity owner, vector pos, vector vel, float kmh, float pitch, float roll, float timeSlice, out float wantKmh, out float glideClimb)
	{
		// a new landing command (replicated from the authority): start it afresh here
		if (m_iLandingSeqSeen != m_iLandingSeq)
			StartLandingLocal();
		vector dir, right;
		RunwayAxes(dir, right);
		vector rel = pos - m_vRwyThreshold;
		rel[1] = 0;
		float s = vector.Dot(rel, dir);
		float x = vector.Dot(rel, right);
		m_fAlongRunway = s;
		m_fOffCentreline = x;
		BaseWorld world = owner.GetWorld();
		m_fWheelAGL = pos[1] - Math.Max(world.GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
		float now = world.GetWorldTime() / 1000.0;
		float tanG = Math.Tan(GlideSlope() * Math.DEG2RAD);
		vector flat = vel;
		flat[1] = 0;
		float groundSpeed = flat.Length();
		wantKmh = (m_fApproachSpeed + m_fApproachExtra) * WeightFactor();
		glideClimb = 0;
		m_fGlideAlt = m_vRwyThreshold[1] + m_fWheelHeight + (LandingAimPoint() - s) * tanG;

		if (m_eLandPhase == R3D_ELandPhase.ROLLOUT || m_eLandPhase == R3D_ELandPhase.STOPPED)
		{
			Rollout(owner, pos, kmh, pitch, roll, s, x, now, timeSlice);
			return true;
		}

		// on the wheels (not in a go-around: a touch on the way up is a touch-and-go, full power carries on)
		if (m_fWheelAGL < 0.4 && m_eLandPhase != R3D_ELandPhase.ENTRY && m_eLandPhase != R3D_ELandPhase.GOAROUND)
		{
			if (m_fGroundSince < 0)
				m_fGroundSince = now;
			if (now - m_fGroundSince > 0.2)
			{
				m_eLandPhase = R3D_ELandPhase.ROLLOUT;
				m_fRolloutAt = now;
				m_fPitchWant = pitch;
				Rollout(owner, pos, kmh, pitch, roll, s, x, now, timeSlice);
				return true;
			}
		}
		else
			m_fGroundSince = -1;

		// go-around decision, until the wheels are on the runway: well off the centreline close in, past the aim point
		// still high, or a stop that would not fit in the runway left (airspeed, weight and remaining runway)
		// go-around: full power, climb straight ahead to a safe height, then back to the gate (or, after the last
		// attempt, call the landing off and circle the airfield)
		if (m_eLandPhase == R3D_ELandPhase.GOAROUND)
		{
			wantKmh = (m_fApproachSpeed + m_fApproachExtra) * WeightFactor();
			// the landing flaps stay out until it climbs (raised at the pull-up they took the lift the climb needed, and
			// a heavy aircraft sank through the stall margin); then half flaps for the climb-out
			// and only with lift to spare: height alone does not say the wing can lose the flaps' lift
			bool liftToSpare = !m_Sim || m_Sim.GetStallMargin() > 3;
			if ((vel[1] > 2 || m_fWheelAGL > 60) && liftToSpare)
				m_Input.SetPilotFlaps(Math.Min(0.5, m_fLandingFlaps));
			// positive rate of climb and clear of the runway: gear up
			if (vel[1] > 1.5 && m_fWheelAGL > 10)
				RetractGear();
			// done climbing at the go-around height, or lower if the gate itself is lower (a short final): the
			// commanded altitude is the gate altitude, so the climb would never get higher than that
			float gateAbove = GateAltitude() - m_vRwyThreshold[1];
			if (m_fWheelAGL > Math.Min(m_fGoAroundHeight, gateAbove * 0.8))
			{
				m_eLandPhase = R3D_ELandPhase.ENTRY;
				if (m_bLandingAborted)
				{
					if (IsAuthority())
						AbortLanding();
					else
						Rpc(RpcAsk_AbortLanding);
				}
			}
			return false;
		}

		// above the decision height only: below it the landing is committed (a go-around from the flare, sinking and
		// slow, would hit the runway out of control); the rollout then brakes as hard as the runway left needs
		if (m_eLandPhase != R3D_ELandPhase.ENTRY && m_fWheelAGL > m_fDecisionHeight)
		{
			string reason;
			if (s > -1500 && Math.AbsFloat(x) > 120 && m_fWheelAGL > 8)
				reason = string.Format("%1 m off the centreline", Math.Round(x));
			else if (s > LandingAimPoint() + 400 && m_fWheelAGL > 8)
				reason = string.Format("%1 m past the threshold still %2 m up", Math.Round(s), Math.Round(m_fWheelAGL));
			else if (m_bGlideCaptured && !m_bInFlare && s > -4000 && m_fGlideAlt - pos[1] > Math.Max(25, (m_fGlideAlt - m_vRwyThreshold[1]) * 0.3))
				reason = string.Format("unstable approach: %1 m below the glide path", Math.Round(m_fGlideAlt - pos[1]));
			else if (m_bGlideCaptured && !m_bInFlare && s > -4000 && m_Sim && m_Sim.GetStallMargin() < 1.5)
				reason = string.Format("unstable approach: stall margin %1 deg at %2 km/h", Math.Round(m_Sim.GetStallMargin() * 10) / 10, Math.Round(kmh));
			else if (s > -1500)
			{
				m_fPredictedStop = PredictStop(s, groundSpeed);
				if (m_fPredictedStop > m_fRwyLength - m_fStopMargin)
					reason = string.Format("the stop would need %1 m of the %2 m runway (%3 km/h, %4 t)", Math.Round(m_fPredictedStop), Math.Round(m_fRwyLength), Math.Round(kmh), Math.Round(MassKg() / 1000));
			}
			if (!reason.IsEmpty())
			{
				GoAround(reason);
				return false;
			}
		}

		m_Input.SetPilotBrakes(0, false);
		float throughGate = m_fFinalLength + 5000;
		if (m_eLandPhase == R3D_ELandPhase.ENTRY)
		{
			vector gate = m_vRwyThreshold - dir * m_fFinalLength;
			float toGate = vector.DistanceXZ(gate, pos);
			float trackDiff = 180;
			if (groundSpeed > 1)
				trackDiff = Math.Acos(Math.Clamp(vector.Dot(flat / groundSpeed, dir), -1, 1)) * Math.RAD2DEG;
			// inside the gate (after a go-around, or arriving over the airfield): a downwind leg first, out past the gate
			// two turn radii to one side of the centreline, so the turn back lines up on the final approach instead of
			// joining it head-on; abeam the gate the gate itself becomes the target again
			float radius = TurnRadius(kmh);
			if (m_bDownwind && s < -m_fFinalLength - radius * 0.5)
				m_bDownwind = false;
			else if (!m_bDownwind && s > -m_fFinalLength * 0.6 && trackDiff > 90)
			{
				m_bDownwind = true;
				m_fDownwindSide = 1;
				if (x < 0)
					m_fDownwindSide = -1;
			}
			bool joins = s < -m_fFinalLength * 0.6 && Math.AbsFloat(x) < m_fFinalLength * 0.15 && trackDiff < 70;
			bool atGate = !m_bDownwind && toGate < Math.Max(1500, radius * 1.2) && trackDiff < 120;
			if (joins || atGate)
			{
				m_eLandPhase = R3D_ELandPhase.FINAL;
				m_bDownwind = false;
			}
			// gear and half flaps on the way in; after a go-around (near the runway already) only once close to the gate
			bool configure = vector.DistanceXZ(m_vRwyThreshold, pos) < throughGate;
			if (m_iGoArounds > 0)
				configure = toGate < 4000;
			if (configure)
				LandingConfig(0.5);
			return false;
		}

		// final: gear down, half flaps, then full flaps and the approach speed on the glide path
		if (!m_bGlideCaptured && m_fGlideAlt <= pos[1] + 5 && s > -m_fFinalLength * 1.5)
			m_bGlideCaptured = true;
		if (!m_bGlideCaptured)
		{
			LandingConfig(0.5);
			return false;
		}
		LandingConfig(m_fLandingFlaps);
		// the approach speed, plus what keeps the stall margin (flaps and a slow approach bring the wing close)
		float marginShort = 0;
		if (m_Sim && !m_bInFlare)
			marginShort = Math.Max(m_fApproachMargin - m_Sim.GetStallMargin(), 0);
		m_fMarginSpeed = Slew(m_fMarginSpeed, Math.Min(marginShort * 15, 60), 5 * timeSlice);
		wantKmh = m_fApproachSpeed * WeightFactor() + m_fMarginSpeed;
		float pathClimb = -groundSpeed * tanG;
		glideClimb = Math.Clamp(pathClimb + (m_fGlideAlt - pos[1]) * 0.15, -MaxDescent(), 3);
		// a steady drift off the centreline (engine torque, a crosswind): move the aim the other way, slowly
		if (Math.AbsFloat(x) < 60)
			m_fLineTrim = Math.Clamp(m_fLineTrim + x * 0.05 * timeSlice, -40, 40);
		m_bInFlare = false;
		if (m_fWheelAGL < FlareHeight())
		{
			if (m_eLandPhase != R3D_ELandPhase.FLARE)
				m_fFlareEntryPitch = pitch;
			m_bInFlare = true;
			m_eLandPhase = R3D_ELandPhase.FLARE;
			// sink rate eased from the glide path's to the touchdown rate as the wheels come down; the nose is raised
			// to the landing attitude at the same time (EOnFrame)
			float frac = Math.Clamp(m_fWheelAGL / Math.Max(FlareHeight(), 1), 0, 1);
			m_fFlareFrac = frac;
			// runway getting tight (a heavy or fast aircraft floating): put it on firmly instead of floating, up to 1 m/s more
			float tight = Math.Clamp((m_fPredictedStop - (m_fRwyLength - m_fStopMargin - 200)) / 200, 0, 1);
			float tdSink = TouchdownSink() + tight;
			glideClimb = -(tdSink + (-pathClimb - tdSink) * frac);
		}
		return false;
	}

	//! Gear up (go-around), at most one gear command every 3 s
	protected void RetractGear()
	{
		if (!m_Controller || !m_Controller.IsGearDeployed())
			return;
		float now = GetOwner().GetWorld().GetWorldTime() / 1000.0;
		if (now - m_fGearCmdAt < 3)
			return;
		m_fGearCmdAt = now;
		if (IsAuthority())
			m_Controller.Rpc_Server_ToggleGear();
		else
			m_Controller.ToggleGear();
	}

	//! Gear down and the flap lever at flap (0..1)
	protected void LandingConfig(float flap)
	{
		m_Input.SetPilotFlaps(flap);
		if (!m_Controller || m_Controller.IsGearDeployed())
			return;
		float now = GetOwner().GetWorld().GetWorldTime() / 1000.0;
		if (now - m_fGearCmdAt < 3)
			return;
		m_fGearCmdAt = now;
		if (IsAuthority())
			m_Controller.Rpc_Server_ToggleGear();
		else
			m_Controller.ToggleGear();
	}

	//! On the wheels: nose down, wings level, reverse thrust, brakes, steer on the centreline; stop
	protected void Rollout(IEntity owner, vector pos, float kmh, float pitch, float roll, float s, float x, float now, float timeSlice)
	{
		float t = now - m_fRolloutAt;
		if (m_eLandPhase == R3D_ELandPhase.STOPPED || kmh < 2)
		{
			if (m_eLandPhase != R3D_ELandPhase.STOPPED)
			{
				m_eLandPhase = R3D_ELandPhase.STOPPED;
				m_Input.SetPilotFlaps(0);
			}
			m_Input.SetPilotControls(0, 0, 0);
			m_Input.SetPilotThrust(0);
			m_Input.SetPilotSteer(0);
			m_Input.SetPilotBrakes(1, true);
			if (IsAuthority())
				Disengage();
			else if (!m_bStopSent)
			{
				m_bStopSent = true;
				Print("R3D_AutopilotComponent: landing stopped; telling the server", LogLevel.NORMAL);
				Rpc(RpcAsk_LandingStopped, m_iLandingSeqSeen);
			}
			return;
		}

		// lower the nose onto its wheel, then hold it there
		float noseRate = 2;
		if (IsAssaultLanding())
			noseRate = 4;
		m_fPitchWant = Slew(m_fPitchWant, 0, noseRate * timeSlice);
		float elevator = Math.Clamp((m_fPitchWant - pitch) * m_fPitchGain - m_fPitchRate * m_fPitchDamping, -0.4, 0.3);
		float aileron = Math.Clamp(-roll * m_fRollGain - m_fRollRate * m_fRollDamping, -m_fMaxAileron, m_fMaxAileron);
		float k = 1;
		if (m_fStickSmoothing > 0)
			k = Math.Clamp(timeSlice / m_fStickSmoothing, 0, 1);
		m_fElevator += (elevator - m_fElevator) * k;
		m_fAileron += (aileron - m_fAileron) * k;
		// the flying stick carries on from here if it lifts off again (a go-around from the runway)
		m_fElevatorHand = Math.Clamp(m_fElevator + m_fPitchRate * m_fPitchDamping, -0.6, 1);	// flight takes the damping off again
		m_fAileronHand = Math.Clamp(m_fAileron + m_fRollRate * m_fRollDamping, -m_fMaxAileron, m_fMaxAileron);

		// steer at a point on the centreline ahead
		vector dir, right;
		RunwayAxes(dir, right);
		vector aim = m_vRwyThreshold + dir * (s + Math.Max(60, kmh / 3.6 * 3));
		vector aimLocal = owner.CoordToLocal(aim);
		float e = Math.Atan2(aimLocal[0], aimLocal[2]) * Math.RAD2DEG;
		float steerLim = 1;
		if (kmh > 60)
			steerLim = 0.25;
		float steer = Math.Clamp(e * 0.05, -steerLim, steerLim) * m_iYawRightSign;
		float rudder = Math.Clamp(e * 0.08, -1, 1) * m_iYawRightSign;

		// idle on touchdown, reverse once the nose is down, idle again when slow; brakes after the nose is down
		float throttleTarget = 0;
		float brake = 0;
		if (t > ReverseDelay() || pitch < 1.5)
		{
			if (kmh > 50)
				throttleTarget = -1;
			brake = 0.5;
			// full brakes when slow, or when the stop would not fit in the runway left
			// (assault landing: full brakes at once)
			if (IsAssaultLanding() || kmh < m_fBrakeSpeed || PredictStop(s, kmh / 3.6) > m_fRwyLength - m_fStopMargin * 0.5)
				brake = 1;
		}
		float spool = 0.6;
		if (IsAssaultLanding())
			spool = 2;
		m_fThrottle = Slew(m_fThrottle, throttleTarget, spool * timeSlice);

		m_Input.SetPilotControls(m_fAileron * m_iRollRightSign, m_fElevator * m_iPullSign, rudder);
		m_Input.SetPilotThrust(m_fThrottle);
		m_Input.SetPilotSteer(steer);
		m_Input.SetPilotBrakes(brake, false);
	}

	//! value moved toward target by at most step
	protected static float Slew(float value, float target, float step)
	{
		if (target > value)
			return Math.Min(value + step, target);
		return Math.Max(value - step, target);
	}

	//------------------------------------------------------------------------------------------------
	//! Direction to fly now (horizontal), and the bank angle a steady turn needs (orbit)
	protected vector WantedDirection(IEntity owner, vector pos, vector vel, out float bankFF)
	{
		bankFF = 0;
		switch (m_eMode)
		{
			case R3D_EAutopilotMode.HOLD:
			{
				float h = m_fHeading * Math.DEG2RAD;
				return Vector(Math.Sin(h), 0, Math.Cos(h));
			}
			case R3D_EAutopilotMode.ROUTE:
			{
				if (m_aRoute.IsEmpty())
					break;
				vector wp = m_aRoute[Math.Clamp(m_iRouteIndex, 0, m_aRoute.Count() - 1)];
				vector to = wp - pos;
				to[1] = 0;
				float dist = to.Length();
				vector flat = vel;
				flat[1] = 0;
				// heading turned while flying to this point: a full circle near it means it lies inside the turning
				// circle, where it can only be circled
				// a new route (replicated): forget the old one's waypoint state here
				if (m_iRouteSeqSeen != m_iRouteSeq)
				{
					m_iRouteSeqSeen = m_iRouteSeq;
					m_iRouteAsked = -1;
					m_iTurnPoint = -1;
				}
				if (m_iTurnPoint != m_iRouteIndex)
				{
					m_iTurnPoint = m_iRouteIndex;
					m_fTurnedOnPoint = 0;
					m_bApproached = false;
				}
				m_fTurnedOnPoint += Math.AbsFloat(m_fTurnRate) * owner.GetWorld().GetTimeSlice();
				// reached: close, passed close by after flying at it, or circled
				float radius = TurnRadius(flat.Length() * 3.6);
				float arrive = Math.Max(m_fArriveRadius, radius * 0.4);
				float passRadius = Math.Max(m_fArriveRadius * 2.5, radius);
				vector toLocal = owner.VectorToLocal(to);
				if (dist < passRadius && Math.AbsFloat(Math.Atan2(toLocal[0], toLocal[2]) * Math.RAD2DEG) < 45)
					m_bApproached = true;
				bool passed = m_bApproached && dist < passRadius && vector.Dot(flat, to) < 0;
				bool circled = m_fTurnedOnPoint > 330 && dist < radius * 2.5;
				if (dist < arrive || passed || circled)
					NextRoutePoint();
				if (m_eMode != R3D_EAutopilotMode.ROUTE)
					return WantedDirection(owner, pos, vel, bankFF);
				wp = m_aRoute[m_iRouteIndex];
				m_fAltitude = wp[1];
				to = wp - pos;
				to[1] = 0;
				return to.Normalized();
			}
			case R3D_EAutopilotMode.ORBIT:
			{
				vector radial = pos - m_vOrbitCentre;
				radial[1] = 0;
				float d = radial.Length();
				if (d < 1)
					return owner.GetTransformAxis(2);
				radial = radial / d;
				vector tangent = Vector(radial[2], 0, -radial[0]);	// up x radial: clockwise seen from above
				float side = 1;
				if (!m_bOrbitRight)
				{
					tangent = -tangent;
					side = -1;
				}
				// steer at a point on the circle a few seconds ahead (a carrot): from outside it leads onto the circle
				// at a tangent, on it the aim stays just ahead along it
				float v = vel.Length();
				float lead = Math.Clamp(v * 6, 200, m_fOrbitRadius * 1.5);
				float phi = lead / m_fOrbitRadius;
				vector carrot = m_vOrbitCentre + (radial * Math.Cos(phi) + tangent * Math.Sin(phi)) * m_fOrbitRadius;
				vector want = carrot - pos;
				want[1] = 0;
				float l1 = want.Length();
				if (l1 < 1)
					return tangent;
				// pursuit guidance: the turn that flies an arc through the carrot, lateral acceleration
				// 2 v^2 sin(eta) / L, which on the circle is exactly v^2 / r. It sets the whole bank, so the heading
				// error term is left out (the direction returned is straight ahead).
				vector wantLocal = owner.VectorToLocal(want);
				float eta = Math.Clamp(Math.Atan2(wantLocal[0], wantLocal[2]), -Math.PI_HALF, Math.PI_HALF);
				float lateral = 2 * v * v * Math.Sin(eta) / l1;
				bankFF = Math.Atan2(lateral, 9.81) * Math.RAD2DEG;
				vector ahead = owner.GetTransformAxis(2);
				ahead[1] = 0;
				return ahead.Normalized();
			}
			case R3D_EAutopilotMode.LAND:
			{
				vector rdir, rright;
				RunwayAxes(rdir, rright);
				if (m_eLandPhase == R3D_ELandPhase.GOAROUND)
					return rdir;	// straight ahead on the runway heading
				if (m_eLandPhase == R3D_ELandPhase.ENTRY)
				{
					vector gatePt = m_vRwyThreshold - rdir * m_fFinalLength;
					if (m_bDownwind)
						gatePt = m_vRwyThreshold - rdir * (m_fFinalLength + TurnRadius(vel.Length() * 3.6)) + rright * (m_fDownwindSide * 2 * TurnRadius(vel.Length() * 3.6));
					vector toGate = gatePt - pos;
					toGate[1] = 0;
					if (toGate.LengthSq() < 1)
						return rdir;
					return toGate.Normalized();
				}
				// final and flare: pursue a point on the extended centreline ahead, far enough out that the intercept
				// angle stays moderate when well off the line
				vector rel = pos - m_vRwyThreshold;
				rel[1] = 0;
				float along = vector.Dot(rel, rdir);
				float offLine = vector.Dot(rel, rright);
				float gs = vel.Length();
				float leadL = Math.Clamp(Math.Max(gs * 8, Math.AbsFloat(offLine) * 1.3), 250, 4000);
				vector aimPt = m_vRwyThreshold + rdir * (along + leadL) - rright * m_fLineTrim;
				vector toAim = aimPt - pos;
				toAim[1] = 0;
				float lAim = toAim.Length();
				if (lAim < 1)
					return rdir;
				vector aimLocal = owner.VectorToLocal(toAim);
				float etaA = Math.Clamp(Math.Atan2(aimLocal[0], aimLocal[2]), -Math.PI_HALF, Math.PI_HALF);
				bankFF = Math.Atan2(2 * gs * gs * Math.Sin(etaA) / lAim, 9.81) * Math.RAD2DEG;
				// facing well away from the line (just past the gate, heading out): turn back at full bank
				if (Math.AbsFloat(etaA) > 45 * Math.DEG2RAD)
				{
					bankFF = m_fMaxBank;
					if (etaA < 0)
						bankFF = -m_fMaxBank;
				}
				vector fwdL = owner.GetTransformAxis(2);
				fwdL[1] = 0;
				return fwdL.Normalized();
			}
		}
		vector fwd = owner.GetTransformAxis(2);
		fwd[1] = 0;
		return fwd.Normalized();
	}

	//------------------------------------------------------------------------------------------------
	//! Authority advances the route; other simulating machines follow the replicated index
	protected void NextRoutePoint()
	{
		// the simulating owner may be a client: it asks the authority, once per waypoint
		if (!IsAuthority())
		{
			// asked again after 3 s on the same waypoint: ownership may have moved away and back meanwhile (the
			// authority ignores a request for a waypoint it has already left)
			float askNow = GetOwner().GetWorld().GetWorldTime() / 1000.0;
			if (m_iRouteAsked != m_iRouteIndex || askNow - m_fRouteAskedAt > 3)
			{
				m_iRouteAsked = m_iRouteIndex;
				m_fRouteAskedAt = askNow;
				Rpc(RpcAsk_NextRoutePoint, m_iRouteIndex, m_iRouteSeqSeen);
			}
			return;
		}
		m_iRouteIndex++;
		if (m_iRouteIndex >= m_aRoute.Count())
		{
			if (m_bLoop)
				m_iRouteIndex = 0;
			else
			{
				vector last = m_aRoute[m_aRoute.Count() - 1];
				m_iRouteIndex = m_aRoute.Count() - 1;
				m_eMode = R3D_EAutopilotMode.ORBIT;
				m_vOrbitCentre = last;
				m_fOrbitRadius = Math.Max(m_fArriveRadius * 2, TurnRadius(m_fSpeed) * 1.2);
				m_bOrbitRight = true;
				m_fAltitude = last[1];
			}
		}
		Replication.BumpMe();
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
}
