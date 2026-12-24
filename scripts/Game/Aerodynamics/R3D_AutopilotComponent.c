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

	[Attribute("7.5", UIWidgets.EditBox, "Flare: seconds from the flare height to touchdown, as measured in test landings", category: "Landing")]
	protected float m_fFlareTime;

	[Attribute("2.8", UIWidgets.EditBox, "Deceleration from the wheel brakes on the runway, m/s2 (about the same at any weight)", category: "Landing")]
	protected float m_fBrakeDecel;

	[Attribute("0", UIWidgets.EditBox, "Reverse thrust of all engines together, N (slows a light aircraft more than a heavy one). 0: no reverse thrust", category: "Landing")]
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

	[Attribute("40", UIWidgets.EditBox, "How far the flare carries the wheels past where the glide path meets the runway, metres: aiming at a runway's touchdown zone, the glide path meets the runway this far short of the zone", category: "Landing")]
	protected float m_fFlareFloat;

	[Attribute("60", UIWidgets.EditBox, "Closest the glide path may meet the runway to the threshold when aiming at a touchdown zone, metres", category: "Landing")]
	protected float m_fMinAimPoint;

	[Attribute("6000", UIWidgets.EditBox, "Length of the straight final approach, metres from the threshold", category: "Landing")]
	protected float m_fFinalLength;

	[Attribute("12", UIWidgets.EditBox, "Flare height: wheels above the runway, metres", category: "Landing")]
	protected float m_fFlareHeight;

	[Attribute("1", desc: "Part of the flare height below which the power goes to idle (1: from the start of the flare). Lower for an aircraft that loses speed quickly with the power off: it keeps its approach power until this close to the runway")]
	protected float m_fFlareIdleFrac;

	[Attribute("0", UIWidgets.CheckBox, "Flare: keep the speed added for the stall margin until the power comes off (m_fFlareIdleFrac). Off: it is taken away from the start of the flare, which cuts the power there; a heavy aircraft with a lot of drag then drops onto the runway", category: "Landing")]
	protected bool m_bFlareKeepSpeed;

	[Attribute("0", desc: "Crosswind landing: wheel height (m) below which the flare turns the nose onto the runway heading with the rudder, so the wheels touch pointing down the runway and not across it. 0: no rudder in the flare (the aircraft lands with whatever crab the wind gives it). Set per aircraft: a second or so before touchdown at its flare sink rate")]
	protected float m_fDecrabHeight;

	[Attribute("0.1", desc: "Crosswind landing: rudder (0..1) per degree the nose is off the runway heading, below m_fDecrabHeight")]
	protected float m_fDecrabGain;

	[Attribute("0", UIWidgets.CheckBox, "Crosswind landing: hold the centreline with the crab all the way down the flare, instead of letting the track follow the nose as the wheels come down (which drifts a heavy aircraft with a long flare downwind). Use with m_fDecrabHeight", category: "Landing")]
	protected bool m_bFlareHoldLine;

	[Attribute("0", desc: "Rudder (0..1) taken off per degree a second the nose is swinging, in the flare alignment and on the landing roll. 0: none. For an aircraft whose rudder swings the nose from side to side on the runway at speed (a strong crosswind)")]
	protected float m_fYawDamping;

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

	[Attribute("0", UIWidgets.EditBox, "Height of the entity origin above the ground when standing on its wheels, metres", category: "Landing")]
	protected float m_fWheelHeight;

	[Attribute("150", UIWidgets.EditBox, "Full wheel brakes below this speed on the rollout (half above it), km/h", category: "Landing")]
	protected float m_fBrakeSpeed;

	[Attribute("190", UIWidgets.EditBox, "Rotation speed at the reference weight, km/h (heavier rotates faster by sqrt(mass / reference))", category: "Takeoff")]
	protected float m_fRotateSpeed;

	[Attribute("0", UIWidgets.CheckBox, "Speeds are airspeeds: rotation, the takeoff reject check and the speed the throttle holds (with its height-for-speed term) use the equivalent airspeed (ground speed plus the flight model's wind, corrected for air density), so a headwind lifts off sooner, a tailwind and a high airfield later. Off: ground speed (the old behaviour)", category: "Takeoff")]
	protected bool m_bAirspeedSpeeds;

	[Attribute("6", UIWidgets.EditBox, "Rotation attitude, degrees: held until the wheels leave the runway (below the tail strike pitch)", category: "Takeoff")]
	protected float m_fRotatePitch;

	[Attribute("0.5", UIWidgets.EditBox, "Flap lever for the takeoff, 0..1", category: "Takeoff")]
	protected float m_fTakeoffFlaps;

	[Attribute("3", UIWidgets.EditBox, "Run-up: seconds on the brakes with the power coming up and the flaps going out before the brakes come off", category: "Takeoff")]
	protected float m_fRunupTime;

	[Attribute("0", UIWidgets.EditBox, "Cold start: seconds from the engines being switched on until the autopilot lets the aircraft move (taxi, line-up, run-up). It holds on the parking brake with the power off until then, and until every running engine has reached idle. Set per aircraft to its engine start time (the engines' m_fSpinUpTime, plus any wait wanted on top); 0: move as soon as the engines are at idle", category: "Takeoff")]
	protected float m_fEngineStartTime;

	[Attribute("280", UIWidgets.EditBox, "Climb-out speed at the reference weight, km/h", category: "Takeoff")]
	protected float m_fClimbOutSpeed;

	[Attribute("8", UIWidgets.EditBox, "Gear up once climbing with the wheels this high, metres", category: "Takeoff")]
	protected float m_fGearUpHeight;

	[Attribute("120", UIWidgets.EditBox, "Flaps up at this height above the runway, metres", category: "Takeoff")]
	protected float m_fFlapsUpHeight;

	[Attribute("0", UIWidgets.EditBox, "Flaps up from the takeoff setting only from this speed on, at the reference weight, km/h (heavier needs more by sqrt(mass / reference)). Set it above the clean wing's stall, or a heavy aircraft sinks as they come in. 0: by the wing's stall margin alone", category: "Takeoff")]
	protected float m_fFlapsUpSpeed;

	[Attribute("0", UIWidgets.EditBox, "Fastest climb above the flaps-up height while still gaining m_fFlapsUpSpeed, m/s (not with higher ground ahead). 0: m_fMaxClimb", category: "Takeoff")]
	protected float m_fFlapsUpClimb;

	[Attribute("300", UIWidgets.EditBox, "Climb straight ahead to this height above the runway, then hold the runway heading there, metres", category: "Takeoff")]
	protected float m_fTakeoffClearHeight;

	[Attribute("30", UIWidgets.EditBox, "After lift-off hold the initial climb pitch up to this height above the runway, then fly the climb-out, metres", category: "Takeoff")]
	protected float m_fInitialClimbHeight;

	[Attribute("9", UIWidgets.EditBox, "Pitch held from lift-off up to the initial climb height (the rotation pitch near the stall), degrees", category: "Takeoff")]
	protected float m_fInitialClimbPitch;

	protected static const float ROTATE_RATE = 3;	// how fast the nose comes up in the rotation, degrees a second
	protected static const float TURNOFF_DECEL = 1.5;	// braking a rollout can still do for a turnoff, m/s each second
	protected static const float FLARE_HANG = 1;	// m/s: sinking this much slower than wanted in the flare's lower half
	protected static const float FLARE_LONG = 250;	// m past the aim point, still in the flare
	protected static const float END_TURN_AHEAD = 150;	// m from where it slowed down to the centre of the turn back
	protected static const float END_TURN_SHIFT = 2.7;	// a tightened turn back is moved to the right: clearance x this x the share cut off its radius, at most the clearance itself
	protected static const float TAXI_DECEL = 0.8;	// braking a taxi plans for into a corner, m/s each second

	[Attribute("0.7", UIWidgets.EditBox, "Reject the takeoff below 80 % of the rotation speed past this share of the runway", category: "Takeoff")]
	protected float m_fRejectShare;

	[Attribute("25", UIWidgets.EditBox, "Taxi speed on straight taxiways, km/h", category: "Taxi")]
	protected float m_fTaxiSpeed;

	[Attribute("10", UIWidgets.EditBox, "Taxi speed through turns, km/h", category: "Taxi")]
	protected float m_fTaxiTurnSpeed;

	[Attribute("15", UIWidgets.EditBox, "Turning while well below the wanted height (e.g. climbing back after an attack's pull-out): the bank is eased down to this, degrees, so the climb is not lost in the turn. A heavy aircraft needs it shallow; one with thrust to spare can turn tighter. At most the max bank", category: "Gains")]
	protected float m_fLowBank;

	[Attribute("0", UIWidgets.EditBox, "Taxi after a landing: when the way off lies behind, roll on and turn round at the runway's end across its width on a circle of this radius, m (the nose wheel's tightest turn), instead of turning on the spot where it stopped. 0: off", category: "Taxi")]
	protected float m_fGroundTurnRadius;

	[Attribute("2.5", UIWidgets.EditBox, "Runway-end turn: half the distance across the outer main wheels, m, used only when no wheel is on the ground to measure (the turn measures each wheel's swept circle and tightens its radius to fit a narrow runway)", category: "Taxi")]
	protected float m_fGroundHalfTrack;

	[Attribute("0.6", UIWidgets.EditBox, "Runway-end turn on a runway too narrow for the full radius: the tightest radius tried, as a fraction of m_fGroundTurnRadius. Below that the turn is not attempted (straight on to the node)", category: "Taxi")]
	protected float m_fGroundMinRadiusFrac;

	[Attribute("1.5", UIWidgets.EditBox, "Runway-end turn: room kept between the outermost wheel's swept circle and the runway edge, m (the path is not followed exactly)", category: "Taxi")]
	protected float m_fGroundTurnClearance;

	[Attribute("0", UIWidgets.EditBox, "Landing roll: nose wheel steering learned against a steady pull to one side, per degree off and second (0.03 suits a heavy transport). 0: none; on a light aircraft it overshoots in a crosswind", category: "Landing")]
	protected float m_fRolloutSteerLearn;

	[Attribute("0", UIWidgets.EditBox, "Landing roll: nose wheel steering taken off per degree a second the nose is already turning, so it does not weave or swing round in a crosswind (0.02 to 0.05). 0: none", category: "Landing")]
	protected float m_fRolloutSteerDamping;

	[Attribute("0.08", UIWidgets.EditBox, "Landing roll: rudder per degree off the centreline aim point", category: "Landing")]
	protected float m_fRolloutRudderGain;

	[Attribute("0.6", UIWidgets.EditBox, "Most throttle used to taxi", category: "Taxi")]
	protected float m_fTaxiMaxThrottle;

	[Attribute("0.2", UIWidgets.EditBox, "Throttle it starts taxiing with (it learns what holds the taxi speed from there)", category: "Taxi")]
	protected float m_fTaxiThrottleStart;

	[Attribute("10", UIWidgets.EditBox, "Wheelbase, nose wheel to main wheels, metres (for the steering)", category: "Taxi")]
	protected float m_fWheelbase;

	[Attribute("1.5", UIWidgets.EditBox, "The taxi ends this close to the last point, metres", category: "Taxi")]
	protected float m_fTaxiStopRadius;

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

	[Attribute("0", UIWidgets.EditBox, "Speed the pitch gain, damping and elevator trim rate are set for, km/h. The elevator's power grows with the square of the speed, so away from it they are scaled by (this / speed)^2, within the two limits below; without it, gains that fly the approach well swing the nose at top speed. 0 = off (fixed gains, as before)", category: "Gains")]
	protected float m_fGainRefSpeed;

	[Attribute("0.2", UIWidgets.EditBox, "Pitch gain scaling never below this share (fast)", category: "Gains")]
	protected float m_fGainMinScale;

	[Attribute("1", UIWidgets.EditBox, "Pitch gain scaling never above this share (slow, below the reference speed)", category: "Gains")]
	protected float m_fGainMaxScale;

	[Attribute("0", UIWidgets.EditBox, "As m_fGainRefSpeed, for the roll gain and damping in flight: above this speed they are scaled by (this / speed)^2, never below m_fGainMinScale (an aileron strong enough for the circuit rocks the wings from stop to stop at top speed). 0 = off", category: "Gains")]
	protected float m_fRollGainRefSpeed;

	[Attribute("0.6", UIWidgets.EditBox, "Most push the autopilot puts on the elevator in normal flight (0..1)", category: "Gains")]
	protected float m_fMaxPush;

	[Attribute("1", UIWidgets.EditBox, "Most push once the main wing is stalled (stall protection on): stall recovery. Reached 3 degrees past the stall; at least m_fMaxPush", category: "Gains")]
	protected float m_fStallRecoveryPush;

	[Attribute("0.15", UIWidgets.EditBox, "Extra push per degree past the main wing's stall (stall protection on): the attitude loop alone, pitch eased a few degrees, held the elevator near neutral at a deep stall's high angle of attack", category: "Gains")]
	protected float m_fStallRecoveryGain;

	[Attribute("0.2", UIWidgets.EditBox, "Pull limit at the main wing's stall (stall protection on, not in the flare); full pull from the stall warning margin up. 1 = no limit (as before)", category: "Gains")]
	protected float m_fStallPullFloor;

	[Attribute("0.01", UIWidgets.EditBox, "Elevator trim found per degree of pitch error and second: the steady elevator the attitude needs at this speed, weight and balance, as a pilot trims it", category: "Gains")]
	protected float m_fElevatorTrimRate;

	[Attribute("0", UIWidgets.EditBox, "Elevator trim it starts flying with (the steady up elevator this aircraft usually needs in level flight); it learns from there", category: "Gains")]
	protected float m_fElevatorTrimStart;

	[Attribute("0.04", UIWidgets.EditBox, "Aileron per degree of bank error", category: "Gains")]
	protected float m_fRollGain;

	[Attribute("0.03", UIWidgets.EditBox, "Aileron per degree a second of roll rate (damping)", category: "Gains")]
	protected float m_fRollDamping;

	[Attribute("0", UIWidgets.EditBox, "Aileron trim learnt while the bank stays off the wanted one, per degree and second: holds the wings against an uneven load (try 0.004). Without it the heavy wing keeps the aircraft banked and it drifts off the approach. 0: none", category: "Gains")]
	protected float m_fAileronTrimRate;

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

	[Attribute("10", UIWidgets.EditBox, "Fastest change of the wanted pitch while the nose is below the lowest pitch (m_fMinPitch), degrees a second: the pull out of a steep dive (after a stall recovery or an upset). At a slow m_fPitchSlew a jet took 15 s to come up from 65 degrees nose down", category: "Smoothing")]
	protected float m_fDiveRecoverySlew;

	[Attribute("10", UIWidgets.EditBox, "Fastest change of the wanted bank, degrees a second", category: "Smoothing")]
	protected float m_fBankSlew;

	[Attribute("0.25", UIWidgets.EditBox, "Stick smoothing time, seconds", category: "Smoothing")]
	protected float m_fStickSmoothing;

	[Attribute("0.3", UIWidgets.EditBox, "Fastest throttle movement, full travel a second", category: "Smoothing")]
	protected float m_fThrottleSlew;

	[Attribute("30", UIWidgets.EditBox, "AIM: steepest dive, degrees. A point that needs a steeper line is flown at this angle; diving 10 degrees past it starts the pull-out", category: "Aim")]
	protected float m_fAimMaxDive;

	[Attribute("4", UIWidgets.EditBox, "AIM: pull-out load factor, g, for an aircraft without an R3D_AircraftOverstressComponent limit (with one: 0.8 of its limit)", category: "Aim")]
	protected float m_fAimPullG;

	[Attribute("4", UIWidgets.EditBox, "AIM: pull out when the straight flight path meets the ground within this many seconds", category: "Aim")]
	protected float m_fAimImpactTime;

	[Attribute("300", UIWidgets.EditBox, "AIM: after the pull-out, HOLD this many metres above the bottom of the pull-out", category: "Aim")]
	protected float m_fAimClimbAfter;

	[Attribute("0", desc: "AIM dive: rudder (0..1) per degree of sideslip, to fly the nose along the flight path (no crab onto the target). 0: no rudder", category: "Aim")]
	protected float m_fAimRudderGain;

	[Attribute("1", desc: "AIM dive: the speed brakes out to hold the speed given to EngageAim (in again for the pull-out)", category: "Aim")]
	protected bool m_bAimSpeedBrakes;

	[Attribute("3", UIWidgets.EditBox, "Fastest drop of the terrain floor once past high ground, m/s", category: "Terrain")]
	protected float m_fFloorDecay;

	[Attribute("1", UIWidgets.CheckBox, "Stall protection: ease the bank and the pull, add power, while the wing nears its stall (ADM_FixedWingSimulation StallMargin)", category: "Limits")]
	protected bool m_bStallProtection;

	// commands: set on the authority, flown by the machine simulating the aircraft
	// (where it is going is sent to that machine only: the others only need the mode)
	[RplProp()]
	protected R3D_EAutopilotMode m_eMode;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fAltitude;		// above sea level, metres
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fSpeed;			// km/h
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fHeading;			// HOLD: degrees
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected ref array<vector> m_aRoute = {};	// ROUTE: x, altitude above sea level, z
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected bool m_bLoop;				// ROUTE: start again after the last point; otherwise orbit it
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected int m_iRouteIndex;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected vector m_vOrbitCentre;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fOrbitRadius;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected bool m_bOrbitRight;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected vector m_vRwyThreshold;	// LAND: runway threshold on the centreline (y: runway elevation)
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fRwyHeading;		// LAND: landing direction, degrees
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fRwyLength;		// LAND, TAKEOFF: metres from the threshold
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fRwyTouchdown;	// LAND: where the wheels should touch, metres past the threshold (0: the aircraft's own aim point)
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected ref array<vector> m_aTaxiPath = {};	// TAXI: points to follow, the last one is where it stops
	[RplProp()]
	protected int m_iTaxiSeq;			// bumped by every taxi command: the simulating owner starts it afresh
	[RplProp()]
	protected bool m_bColdStart;		// the last taxi or takeoff command started the engines: wait m_fEngineStartTime
	[RplProp()]
	protected int m_iColdStartSeq;		// bumped by every cold start: each machine arms its wait once per start
	[RplProp()]
	protected int m_iTakeoffSeq;		// bumped by every takeoff command
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected vector m_vAimPoint;		// AIM: the point the flight path is put on
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fAimFloor;		// AIM: lowest wheel height above the ground, metres
	[RplProp()]
	protected int m_iAimSeq;			// bumped by every EngageAim
	[RplProp()]
	protected bool m_bAimPulling;		// AIM: the simulating machine started the pull-out (as the authority knows it)

	// aim (on the simulating machine)
	protected int m_iAimSeqSeen;
	protected bool m_bAimPullOut;
	protected float m_fAimBrake;			// speed brake share the AIM dive has out
	protected float m_fAimRudderTrim;		// rudder the AIM dive has learnt for a steady sideslip (wind, asymmetric stores)
	protected float m_fAimSlip;				// last sideslip the AIM dive measured, deg (flight path right of the nose)
	protected float m_fAimBrakeInAt = -1;	// when the speed brakes were last commanded in (the lever goes to 0 later)
	protected bool m_bAimBrakeOut;			// this autopilot has the speed brakes out
	protected float m_fAimAskedAt = -10;
	protected float m_fAimDbgAt;
	protected float m_fAimBankBias;		// AIM: learnt bank that holds the ground track on the point (a steady sideways pull, e.g. uneven stores)
	protected float m_fAimBias;			// learnt pitch offset that holds the flight path on the line (the pitch loop's own error)
	protected R3D_AircraftOverstressComponent m_Overstress;

	// taxi and takeoff (on the simulating machine)
	protected int m_iTaxiSeqSeen;
	protected vector m_vTaxiFrom;		// where the aircraft was when the taxi began (start of the path)
	protected int m_iTaxiSeg;
	protected bool m_bTaxiDone;
	protected bool m_bTaxiDoneSent;
	protected float m_fTaxiThrottleTrim;
	protected float m_fTaxiRemaining;
	protected float m_fTaxiWantKmh;
	protected int m_iTakeoffSeqSeen;
	protected R3D_ETakeoffPhase m_eTakeoffPhase;
	protected float m_fTakeoffPhaseAt;
	protected int m_iColdStartSeqSeen;
	protected float m_fEngineStartAt = -1;	//!< when this machine first saw the engines starting (-1: not starting)
	protected float m_fAirborneSince = -1;
	protected float m_fFlapsUpAt = -1;
	protected bool m_bTakeoffDoneSent;
	protected bool m_bTakeoffRejected;
	protected float m_fLiftoffAlong = -1;
	protected float m_fLiftoffKmh;
	protected bool m_bTakeoffFlapsUp;
	protected bool m_bTakeoffFlapsOut;	// takeoff flaps set and not yet taken up (an aircraft without m_fFlapsUpSpeed)
	protected bool m_bFlapsWait;		// flaps still out, but too low (or diving) to take them up: no shallow climb for them
	// queued next commands (authority only)
	protected ref R3D_AirfieldData m_NextTaxiAirfield;
	protected string m_sNextTaxiNode;
	protected bool m_bExitMissed;	// an exit it was too fast for: straight on until slow
	protected int m_iTaxiTurnSide;		// simulating machine: turning round at the start of the taxi to this side (1 right, -1 left, 0 the nearer)
	protected bool m_bTaxiTurnedRound;	// turned round at the start of the taxi and not yet back on the path
	protected float m_fRolloutSteerTrim;	// LAND, on the wheels: steering learned against a steady pull to one side
	protected bool m_bTaxiByTurnoff;	// authority: this taxi leaves the runway by a turnoff set on it
	protected ref R3D_AirfieldRunway m_NextTakeoffRunway;
	protected bool m_bUpset;			// rolling wings level before any pull (see the bank loop)
	protected float m_fRwyWidth;		// LAND (authority): runway width, m (0: not known; no turn at the runway's end)
	protected ref R3D_AirfieldData m_EndTurnAirfield;	// turning at the runway's end: then on to this node
	protected string m_sEndTurnNode;
	protected ref R3D_AirfieldRunway m_EndTurnTakeoff;	// and the takeoff queued behind that taxi
	static const float TAKEOFF_HANDOVER = 25;	//!< a queued takeoff takes over this far before the taxi's last point, metres
	protected bool m_bInitialClimb;		// lifted off, below the initial climb height: the attitude is held here
	protected float m_fInitialClimbTrim;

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
	[RplProp()]
	protected bool m_bNoBoarding;		// an AI-only flight (e.g. a supply flight): players cannot get in
	protected bool m_bDownwind;			// ENTRY from inside the gate: flying the downwind leg out past it
	protected float m_fDownwindSide = 1;	// which side of the centreline the downwind leg is on (1 right, -1 left)
	protected string m_sGoAroundReason;
	protected float m_fPredictedStop;
	protected bool m_bInFlare;
	protected bool m_bMarginLogged;	// the approach's stall-margin speed was logged (once a landing)
	protected bool m_bFlareIdle;	// the power came off early in this flare and stays off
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
	protected vector m_vLastNoseAxis;	// body axes last update (body rates in an upset)
	protected vector m_vLastUpAxis;
	protected float m_fRollBodySign;	// body roll rate to the Euler roll rate's sign (learnt in level flight)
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
	protected float m_fAileronTrim;	// steady aileron learnt against a pull to one side (m_fAileronTrimRate)
	protected static const float TRIM_CLIMB_RATE = 4;	// ... learnt this much faster right after lift-off: the pull comes all at once, and a wing left low drifts it off the runway line
	protected static const float RATE_FILTER_TIME = 0.03;	// seconds: the pitch and roll rates' filter
	protected static const float FLAPS_UP_WAIT = 150;	// seconds of climb-out after which a takeoff is done without the flaps-up speed
	protected static const float LOW_BANK_START = 30;	// metres below the wanted height where the bank starts to shallow
	protected static const float LINEUP_TIME = 120;			// s for lining up on the runway
	protected static const float LINEUP_MAX_HEADING = 10;	// deg off the runway: after that time it still takes off within these ...
	protected static const float LINEUP_MAX_OFFSET = 8;		// ... m off the centreline; farther off the takeoff is rejected
	protected static const float LOW_BANK_SPAN = 120;	// ... over this many metres more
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
		// test hooks: climb and descent limits for an aircraft without them set (-r3dApMaxClimb N, -r3dApMaxDescent N)
		string cliClimb;
		if (R3D_TestSwitch.Get("r3dApMaxClimb", cliClimb) && cliClimb.ToFloat() > 0)
			m_fMaxClimb = cliClimb.ToFloat();
		if (R3D_TestSwitch.Get("r3dApMaxDescent", cliClimb) && cliClimb.ToFloat() > 0)
			m_fMaxDescent = cliClimb.ToFloat();
		super.OnPostInit(owner);
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(owner.FindComponent(ADM_AirplaneInput));
		if (m_Input && m_fFlapsUpSpeed > 0)
			m_Input.TrackFlaps();
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_Damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		m_Taws = R3D_TerrainAwarenessComponent.Cast(owner.FindComponent(R3D_TerrainAwarenessComponent));
		m_Overstress = R3D_AircraftOverstressComponent.Cast(owner.FindComponent(R3D_AircraftOverstressComponent));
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
		ClearQueued();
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
		ClearQueued();
		m_eMode = R3D_EAutopilotMode.ROUTE;
		m_aRoute.Copy(points);
		m_iRouteIndex = 0;
		m_iRouteSeq++;
		m_bLoop = loop;
		m_fAltitude = points[0][1];
		SetSpeed(speedKmh);
		Replication.BumpMe();
	}

	//! Dive at a point (world position, its y is used) with the flight path on it, at a speed (km/h; 0 keeps the
	//! speed of the last command), no steeper than m_fAimMaxDive. Pulls out by itself, at AimPullG(), so the wheels stay above floorAglM
	//! and the path never meets the ground within m_fAimImpactTime; once climbing again it goes to HOLD on the heading
	//! of the moment, m_fAimClimbAfter above the bottom of the pull-out. Wings level through the pull-out.
	void EngageAim(vector aimPoint, float floorAglM, float speedKmh = 0)
	{
		if (!IsAuthority())
			return;
		ClearQueued();
		m_eMode = R3D_EAutopilotMode.AIM;
		m_vAimPoint = aimPoint;
		m_fAimFloor = Math.Max(floorAglM, 10);
		m_iAimSeq++;
		m_bAimPulling = false;
		SetSpeed(speedKmh);
		Replication.BumpMe();
	}

	//! Move the point of a dive already under way (a moving target, or another one picked); does not start a new dive
	void SetAimPoint(vector aimPoint)
	{
		if (!IsAuthority() || m_eMode != R3D_EAutopilotMode.AIM)
			return;
		m_vAimPoint = aimPoint;
		Replication.BumpMe();
	}

	//! In AIM, not pulling out, and the flight path within degTol degrees of the line to the point
	bool IsAimed(float degTol)
	{
		if (m_eMode != R3D_EAutopilotMode.AIM || IsAimPullingOut())
			return false;
		IEntity owner = GetOwner();
		Physics phys = owner.GetPhysics();
		if (!phys)
			return false;
		vector vel = phys.GetVelocity();
		vector to = m_vAimPoint - owner.GetOrigin();
		if (vel.LengthSq() < 1 || to.LengthSq() < 1)
			return false;
		float c = Math.Clamp(vector.Dot(vel.Normalized(), to.Normalized()), -1, 1);
		return Math.Acos(c) * Math.RAD2DEG <= degTol;
	}

	//! Metres from the aircraft to the aim point; -1 when not in AIM
	float AimSlantRange()
	{
		if (m_eMode != R3D_EAutopilotMode.AIM)
			return -1;
		return vector.Distance(GetOwner().GetOrigin(), m_vAimPoint);
	}

	//! The simulating machine's view: pulling out (its own decision for this dive, or the authority's)
	protected bool AimPullingLocal()
	{
		return m_bAimPulling || (m_bAimPullOut && m_iAimSeqSeen == m_iAimSeq);
	}

	//! In AIM and the pull-out has started (stop firing)
	//! AIM dive: the speed brake share out (0: in)
	float GetAimSpeedBrake()
	{
		return m_fAimBrake;
	}

	bool IsAimPullingOut()
	{
		return m_eMode == R3D_EAutopilotMode.AIM && (m_bAimPulling || (m_bAimPullOut && m_iAimSeqSeen == m_iAimSeq));
	}

	//! Load factor of the pull-out, g: 0.8 of the overstress limit where the aircraft has one, else m_fAimPullG
	float AimPullG()
	{
		if (m_Overstress && m_Overstress.GetGLimit() > 0)
			return 0.8 * m_Overstress.GetGLimit();
		return m_fAimPullG;
	}

	//! Circle a point (its y is ignored) at a radius (metres), to the right (clockwise seen from above) or left
	void EngageOrbit(vector centre, float radius, bool right, float altitude, float speedKmh = 0)
	{
		if (!IsAuthority())
			return;
		ClearQueued();
		SetSpeed(speedKmh);
		m_eMode = R3D_EAutopilotMode.ORBIT;
		m_vOrbitCentre = centre;
		m_fOrbitRadius = Math.Max(radius, TurnRadius(m_fSpeed / EasFactor()) * 1.1);	// the turn is flown at the true speed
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
		// the runway's touchdown zone (either profile): the glide path meets the runway the flare's float short of it,
		// never closer to the threshold than m_fMinAimPoint (the wheels must clear what lies before the runway)
		if (m_fRwyTouchdown > 0)
			return Math.Max(m_fRwyTouchdown - m_fFlareFloat, m_fMinAimPoint);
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
	//! touchdown: where the wheels should touch, metres past the threshold (0: the aircraft's own aim point)
	void EngageLanding(vector threshold, float heading, float length, float touchdown = 0)
	{
		if (!IsAuthority())
			return;
		if (threshold[1] <= 0)
			threshold[1] = GetOwner().GetWorld().GetSurfaceY(threshold[0], threshold[2]);
		ClearQueued();	// (SetTaxiAfterLanding is called after this)
		m_eMode = R3D_EAutopilotMode.LAND;
		m_vRwyThreshold = threshold;
		m_fRwyHeading = heading;
		m_fRwyLength = length;
		m_fRwyTouchdown = touchdown;
		m_fRwyWidth = 0;
		m_fSpeed = (m_fApproachSpeed + m_fApproachExtra) * WeightFactor();
		m_iLandingSeq++;
		m_fAltitude = GateAltitude();
		StartLandingLocal();
		Replication.BumpMe();
	}

	//! Landing state is kept where the aircraft is simulated: reset it there for every new landing command
	protected void StartLandingLocal()
	{
		m_bFlareIdle = false;
		m_bMarginLogged = false;
		m_fUnstableFor = 0;
		m_iLandingSeqSeen = m_iLandingSeq;
		m_iGoArounds = 0;
		m_bLandingAborted = false;
		m_bStopSent = false;
		m_sGoAroundReason = "";
		ResetLanding();
	}

	//! This machine takes over an aircraft that is landing (or flies it again after a pilot let go): its landing state
	//! is this machine's old one, or none. On the wheels it is the rollout; just above the runway it climbs away for another
	//! approach (the flare cannot be picked up half-way); otherwise the approach starts afresh from where it is.
	//! A landing commanded while already on the wheels or just above the runway is treated the same way on every machine.
	protected void ResumeLandingLocal(IEntity owner, float pitch)
	{
		StartLandingLocal();
		vector pos = owner.GetOrigin();
		BaseWorld world = owner.GetWorld();
		float wheelAGL = pos[1] - Math.Max(world.GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
		float now = world.GetWorldTime() / 1000.0;
		if (wheelAGL < 0.6)
		{
			m_eLandPhase = R3D_ELandPhase.ROLLOUT;
			m_fRolloutAt = now;
			m_fGroundSince = now;
			m_fPitchWant = pitch;
		}
		else if (wheelAGL < Math.Max(FlareHeight() * 2, 40))
			m_eLandPhase = R3D_ELandPhase.GOAROUND;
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
		m_bFlareIdle = false;
		m_fUnstableFor = 0;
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
	protected void RpcAsk_AbortLanding(int landingSeq)
	{
		// a late request from an earlier landing does not replace a newer command with an orbit
		if (m_ReportLimit.TakeNow() && landingSeq == m_iLandingSeq && m_eMode == R3D_EAutopilotMode.LAND)
			AbortLanding();
	}

	// Reports of the simulating owner (a client). The server takes one once the aircraft is, by what it knows itself, where
	// the report says; until then (the movement may still be on its way) it waits, and a newer command makes it void.
	protected ref R3D_CallLimit m_ReportLimit = new R3D_CallLimit(5, 20);
	protected R3D_EAutopilotMode m_eReported = R3D_EAutopilotMode.OFF;	// the command reported finished
	protected int m_iReportedSeq;
	protected bool m_bReportedRejected;

	protected void HoldReport(R3D_EAutopilotMode mode, int seq, bool rejected = false)
	{
		if (!m_ReportLimit.TakeNow() || mode != m_eMode || seq != SeqOf(mode))
			return;	// (late: a newer command runs, and its own report may be waiting)
		m_fReportedAt = Seconds();
		m_eReported = mode;
		m_iReportedSeq = seq;
		m_bReportedRejected = rejected;
		TryReport();
	}

	protected float m_fReportedAt;
	static const float REPORT_AGAIN = 3;	// s after which the simulating owner repeats a report nothing came of
	static const float TAXI_REACH = 100;	// m from the last point a taxi may end
	static const float REPORT_KEPT = 8;		// s a report that does not fit is kept (the owner repeats it)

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

	//! Server: where the finished command was to end, by its own record of it
	protected bool IsAtEndOf(R3D_EAutopilotMode mode, vector pos)
	{
		if (mode == R3D_EAutopilotMode.TAXI)
			return m_aTaxiPath.IsEmpty() || vector.DistanceXZ(pos, m_aTaxiPath[m_aTaxiPath.Count() - 1]) < TAXI_REACH;
		if (mode != R3D_EAutopilotMode.LAND)
			return true;
		// (well beside and past the runway too: a landing can run off it)
		vector dir, right;
		RunwayAxes(dir, right);
		vector to = pos - m_vRwyThreshold;
		float along = vector.Dot(to, dir);
		return along > -500 && along < m_fRwyLength + 500 && Math.AbsFloat(vector.Dot(to, right)) < 200;
	}

	//! Server: act on the report held, when it fits
	protected void TryReport()
	{
		if (m_eReported == R3D_EAutopilotMode.OFF)
			return;
		R3D_EAutopilotMode mode = m_eReported;
		if (m_eMode != mode || SeqOf(mode) != m_iReportedSeq || Seconds() - m_fReportedAt > REPORT_KEPT)
		{
			m_eReported = R3D_EAutopilotMode.OFF;	// late: a newer command runs
			return;
		}
		IEntity owner = GetOwner();
		Physics ph = owner.GetPhysics();
		if (!ph)
			return;
		vector pos = owner.GetOrigin();
		float height = pos[1] - Math.Max(owner.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
		bool stopped = ph.GetVelocity().Length() < 3 && height < 5;
		if (mode == R3D_EAutopilotMode.TAKEOFF && !m_bReportedRejected)
		{
			if (height < m_fTakeoffClearHeight * 0.5 && pos[1] < m_fAltitude - 50)
				return;
		}
		else if (!stopped)
			return;
		else if (!IsAtEndOf(mode, pos))
		{
			// its movement may still be on the way; then it did stop, but somewhere else: nothing queued follows
			if (Seconds() - m_fReportedAt < REPORT_AGAIN - 1)
				return;
			Print(string.Format("R3D_AutopilotComponent: %1 ended away from its place", typename.EnumToString(R3D_EAutopilotMode, mode)), LogLevel.WARNING);
			m_eReported = R3D_EAutopilotMode.OFF;
			m_NextTakeoffRunway = null;
			m_NextTaxiAirfield = null;
			Disengage();
			return;
		}
		m_eReported = R3D_EAutopilotMode.OFF;
		if (mode == R3D_EAutopilotMode.TAKEOFF)
			TakeoffDone(m_bReportedRejected);
		else if (mode == R3D_EAutopilotMode.TAXI)
		{
			if (!StartQueuedTakeoff())
				Disengage();
		}
		else if (!StartQueuedTaxi())
			Disengage();
	}

	//! Simulating owner (a client) reached waypoint index: the authority moves on (only if it is still that one)
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_NextRoutePoint(int index, int routeSeq)
	{
		// a late request from an earlier route does not move the new one on
		if (!m_ReportLimit.TakeNow() || m_eMode != R3D_EAutopilotMode.ROUTE || routeSeq != m_iRouteSeq || index != m_iRouteIndex || !m_aRoute.IsIndexValid(index))
			return;
		// near it, by the widest pass the flight code takes and three seconds of flight (it asks again after 3 s)
		float speed;
		if (GetOwner().GetPhysics())
			speed = GetOwner().GetPhysics().GetVelocity().Length();
		if (vector.DistanceXZ(GetOwner().GetOrigin(), m_aRoute[index]) < Math.Max(m_fArriveRadius * 2.5, TurnRadius(speed * 3.6) * 2.5) + speed * 3 + 100)
			NextRoutePoint();
	}

	//! Simulating owner (a client) started the pull-out of a dive
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AimPullOut(int aimSeq)
	{
		if (m_ReportLimit.TakeNow() && m_eMode == R3D_EAutopilotMode.AIM && aimSeq == m_iAimSeq && !m_bAimPulling)
		{
			m_bAimPulling = true;
			Replication.BumpMe();
		}
	}

	//! Simulating owner (a client) finished the pull-out: HOLD on this heading and altitude
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AimDone(int aimSeq, float heading, float altitude)
	{
		// only after a pull-out it was told of, and to a height near the aircraft's
		if (!m_ReportLimit.TakeNow() || m_eMode != R3D_EAutopilotMode.AIM || aimSeq != m_iAimSeq || !m_bAimPulling)
			return;
		// climbing here too (its movement may still be on the way: it asks again)
		if (GetOwner().GetPhysics() && GetOwner().GetPhysics().GetVelocity()[1] < 0)
			return;
		if (!R3D_OwnerMoveCheck.IsUsableNumber(heading) || !R3D_OwnerMoveCheck.IsUsableNumber(altitude))
			return;
		float y = GetOwner().GetOrigin()[1];
		EngageHold(Math.Repeat(heading, 360), Math.Clamp(altitude, y, y + Math.Max(m_fAimClimbAfter, 0) + 200), m_fSpeed);
	}

	//! Simulating owner (a client): the landing finished, stopped on the runway
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_LandingStopped(int landingSeq)
	{
		HoldReport(R3D_EAutopilotMode.LAND, landingSeq);
	}

	//! Authority: landing called off, circle the airfield at the gate altitude
	protected void AbortLanding()
	{
		m_bLandingAborted = true;
		m_NextTaxiAirfield = null;	// no landing, no taxi or takeoff after it
		m_NextTakeoffRunway = null;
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

	//------------------------------------------------------------------------------------------------
	// Taxi and takeoff

	//! On the ground: follow points (x, -, z) at taxi speed (km/h; 0 for m_fTaxiSpeed), slowing for the turns, and
	//! stop on the last point with the parking brake set. Then the autopilot disengages.
	void EngageTaxi(notnull array<vector> path, float speedKmh = 0)
	{
		if (!IsAuthority() || path.IsEmpty())
			return;
		ClearQueued();	// (SetTakeoffAfterTaxi is called after this)
		// a cold aircraft is started first; the taxi waits for the engines (see EnginesReady)
		if (m_Controller && (!m_Controller.IsEngineOn() || !m_Controller.IsAnyEngineOn()))
		{
			m_bColdStart = true;
			m_iColdStartSeq++;	// the wait runs afresh from this start, on whichever machine simulates
			m_Controller.StartEngines();
		}
		else if (m_fEngineStartAt < 0 || GetOwner().GetWorld().GetWorldTime() / 1000.0 - m_fEngineStartAt >= m_fEngineStartTime)
		{
			// warm (a wait still running is kept: a repeated command must not cut it short; by the clock, since with a
			// client simulating the aircraft nothing here clears the start time)
			m_bColdStart = false;
			m_fEngineStartAt = -1;
		}
		m_eMode = R3D_EAutopilotMode.TAXI;
		m_bTaxiByTurnoff = false;
		m_aTaxiPath.Copy(path);
		m_fSpeed = m_fTaxiSpeed;
		if (speedKmh > 0)
			m_fSpeed = speedKmh;
		m_iTaxiSeq++;
		StartTaxiLocal();
		Replication.BumpMe();
	}

	//! Taxi through an airfield's taxi network to one of its nodes. False if there is no way there.
	bool EngageTaxiTo(notnull R3D_AirfieldData airfield, string node, float speedKmh = 0)
	{
		if (!IsAuthority())
			return false;
		IEntity owner = GetOwner();
		array<vector> path = {};
		vector fwd = owner.GetTransformAxis(2);
		if (!airfield.FindTaxiPath(owner.GetOrigin(), fwd, node, path, GetSpan()))
			return false;
		// the way leads back past the tail and there is no paved room to turn round: the way round ahead, if there is
		// one (Arland dump, arrived by the runway's far turnoff)
		array<vector> ahead = {};
		if (m_fGroundTurnRadius > 0 && LeadsBack(path, owner.GetOrigin(), fwd) && !IsTurnPaved(airfield, 1) && !IsTurnPaved(airfield, -1) && airfield.FindTaxiPathAhead(owner.GetOrigin(), fwd, node, ahead, GetSpan()))
			path = ahead;
		// a turn round where it stands: rather roll on ahead, if that is not much further
		else if (LeadsBack(path, owner.GetOrigin(), fwd) && airfield.FindTaxiPathAhead(owner.GetOrigin(), fwd, node, ahead, GetSpan()) && PathLength(ahead) <= PathLength(path) + ROLL_ON_FURTHER)
			path = ahead;
		PreparePath(airfield, node, path);
		EngageTaxi(path, speedKmh);
		return true;
	}

	protected static const float HAIRPIN_REACH = 10;	// metres short of a hairpin corner where the next leg takes over
	protected float m_fNextExitLook;	// ms, world time: a search of the taxiways every frame is not needed for that
	protected static const float RETRY_EXIT_MS = 3;	// landing roll, m/s: above this a missed exit is tried again further on
	protected static const float PARK_STRAIGHT = 4;	// last metres onto a parking spot, straight
	protected static const float ROLL_ON_FURTHER = 300;	// metres further it taxies to save a turn on the spot
	protected static const float LINEUP_TURN_RADIUS = 12;	// line-up turn of an aircraft with no m_fGroundTurnRadius

	//! Metres along a taxi path from where the aircraft stands
	protected float PathLength(notnull array<vector> path)
	{
		float length = 0;
		vector at = GetOwner().GetOrigin();
		foreach (vector p : path)
		{
			length += vector.DistanceXZ(at, p);
			at = p;
		}
		return length;
	}

	//! Wing span, metres (from the model's bounds): which taxiways the aircraft fits
	float GetSpan()
	{
		vector mins, maxs;
		GetOwner().GetBounds(mins, maxs);
		return maxs[0] - mins[0];
	}

	//! Corners of a taxi path rounded as widely as the tarmac allows (see R3D_AirfieldData.RoundCorners)
	void RoundTaxiCorners(R3D_AirfieldData af, notnull array<vector> path)
	{
		vector pos = GetOwner().GetOrigin();
		// parked with the way out to the side: ahead first, then the turn
		vector nose = GetOwner().GetTransformAxis(2);
		nose[1] = 0;
		nose.Normalize();
		vector wayOut = path[0] - pos;
		wayOut[1] = 0;
		Physics ph = GetOwner().GetPhysics();
		if (wayOut.Length() > 20 && Math.AbsFloat(vector.Dot(wayOut.Normalized(), nose)) < 0.7 && (!ph || ph.GetVelocity().Length() < 1.5))
		{
			float r = m_fGroundTurnRadius;
			if (r <= 0)
				r = LINEUP_TURN_RADIUS;
			vector corner;
			// with the usual clearance beside the wheels, else with less
			array<float> clearances = {Math.Max(m_fGroundTurnClearance, 1.5), 1.5, 0.5};
			foreach (float clearance : clearances)
			{
				if (!af.FindTurnOut(pos, nose, path[0], r, m_fGroundHalfTrack + clearance, corner))
					continue;
				array<vector> turned = {};
				turned.Copy(path);
				turned.InsertAt(corner, 0);
				af.RoundCorners(pos, turned, m_fGroundHalfTrack + clearance);
				if (vector.DistanceXZ(turned[0], corner) < 0.5)
					continue;	// that corner does not round on the tarmac
				path.Copy(turned);
				return;
			}
		}
		af.RoundCorners(pos, path, m_fGroundHalfTrack + Math.Max(m_fGroundTurnClearance, 1.5), LeadsBack(path, pos, GetOwner().GetTransformAxis(2)));
	}

	//! The same for the part of a path that begins at another point than the aircraft's
	void RoundTaxiCornersFrom(R3D_AirfieldData af, vector start, notnull array<vector> path)
	{
		af.RoundCorners(start, path, m_fGroundHalfTrack + Math.Max(m_fGroundTurnClearance, 1.5));
	}

	//! What a route through the taxi network still needs before it is driven: the turn at its end and rounded corners
	protected void PreparePath(R3D_AirfieldData af, string node, notnull array<vector> path)
	{
		AddLineupTurn(af, node, path);
		AddParkingTurn(af, node, path);
		RoundTaxiCorners(af, path);
	}

	//! The path ends on a parking spot with a set heading, coming in across it: along the apron behind the spot, then a
	//! quarter turn onto the spot, so the aircraft stands with its nose to the way out
	protected void AddParkingTurn(R3D_AirfieldData af, string node, notnull array<vector> path)
	{
		R3D_AirfieldSpot spot = af.FindHeadingSpot(node);
		if (!spot || path.IsEmpty())
			return;
		vector p = path[path.Count() - 1];
		p[1] = 0;
		vector from = GetOwner().GetOrigin();
		if (path.Count() > 1)
			from = path[path.Count() - 2];
		from[1] = 0;
		vector h = Vector(Math.Sin(spot.m_fHeading * Math.DEG2RAD), 0, Math.Cos(spot.m_fHeading * Math.DEG2RAD));
		vector across = Vector(h[2], 0, -h[0]);
		if (vector.Dot(p - from, across) < 0)
			across = -across;
		float r = spot.m_fTurnRoom - PARK_STRAIGHT;
		if (r < R3D_AirfieldData.ROUND_MIN || vector.Dot(p - from, across) < r + 30)
			return;	// no room, or it comes from ahead or behind: it stops as it arrives
		vector s = p - h * PARK_STRAIGHT;
		vector c = s - across * r;
		array<vector> turn = {};
		turn.Insert(c - h * r - across * 15);
		int steps = Math.Ceil(r * Math.PI * 0.5 / 4);
		for (int i = 0; i <= steps; i++)
		{
			float ang = Math.PI * 0.5 * i / steps;
			turn.Insert(c - h * (r * Math.Cos(ang)) + across * (r * Math.Sin(ang)));
		}
		turn.Insert(p);
		vector at = from;
		foreach (vector t : turn)
		{
			if (af.HasPavedAreas() && !af.IsPavedStrip(at, t, m_fGroundHalfTrack))
				return;	// not enough tarmac for it: it stops as it arrives
			at = t;
		}
		path.RemoveOrdered(path.Count() - 1);
		path.InsertAll(turn);
	}

	//! The path ends on a runway's line-up node coming the wrong way along that runway: turn round there across its
	//! width, so the aircraft stands in the takeoff direction
	protected void AddLineupTurn(R3D_AirfieldData af, string node, notnull array<vector> path)
	{
		float turnR = m_fGroundTurnRadius;
		if (turnR <= 0)
			turnR = LINEUP_TURN_RADIUS;
		if (path.IsEmpty() || !af.m_aSpots)
			return;
		R3D_AirfieldRunway rwy;
		foreach (R3D_AirfieldSpot spot : af.m_aSpots)
		{
			if (spot.m_eType == R3D_EAirfieldSpot.RUNWAY_HOLD && spot.m_sNode == node)
				rwy = af.FindRunway(spot.m_sRunway);
		}
		if (!rwy)
			return;
		vector c = path[path.Count() - 1];
		c[1] = 0;
		vector from = GetOwner().GetOrigin();	// (one point only: straight from where it stands)
		if (path.Count() > 1)
			from = path[path.Count() - 2];
		from[1] = 0;
		vector dir = -rwy.GetDir();	// the way it comes in
		if (vector.Dot((c - from).Normalized(), dir) < 0.8 || vector.Distance(from, c) < 70 || !rwy.Contains(from))
			return;
		float r = Math.Min(turnR, EndTurnFitRadius(rwy.m_fWidth * 0.5 - m_fGroundTurnClearance));
		if (r < turnR * m_fGroundMinRadiusFrac)
			return;
		// and room beyond it along the runway
		if (!rwy.Contains(c + dir * (r + m_fWheelbase + m_fGroundTurnClearance)))
			return;
		path.RemoveOrdered(path.Count() - 1);
		AddHalfTurn(path, c, dir, r);
	}

	//! Over to the right edge of the runway, then a half circle to the left about c (on the centreline), back onto the
	//! centreline facing the other way. dir: the way it comes in
	protected void AddHalfTurn(notnull array<vector> path, vector c, vector dir, float r)
	{
		vector right = Vector(dir[2], 0, -dir[0]);
		path.Insert(c - dir * 60);
		path.Insert(c - dir * 30 + right * r * 0.6);
		vector start = c + right * r;
		path.Insert(start);
		vector rad = start - c;
		float a0 = Math.Atan2(rad[2], rad[0]);
		int steps = Math.Max(4, Math.Ceil(r * Math.PI / 5));
		for (int i = 1; i <= steps; i++)
		{
			float ang = a0 + Math.PI * i / steps;	// a left turn runs anticlockwise seen from above (x east, z north)
			path.Insert(Vector(c[0] + Math.Cos(ang) * r, 0, c[2] + Math.Sin(ang) * r));
		}
		path.Insert(c - dir * 30);
	}

	//! The path's first leg (of more than 5 m) runs back past the tail
	protected bool LeadsBack(notnull array<vector> path, vector pos, vector fwd)
	{
		fwd[1] = 0;
		fwd.Normalize();
		foreach (vector p : path)
		{
			vector d = p - pos;
			d[1] = 0;
			if (d.Length() > 5)
				return vector.Dot(d.Normalized(), fwd) < -0.5;
		}
		return false;
	}

	//! A half circle to this side (1 right, -1 left) from where the aircraft stands is paved under every wheel
	protected bool IsTurnPaved(R3D_AirfieldData af, float side)
	{
		if (!af || !af.HasPavedAreas())
			return false;
		vector here = GetOwner().GetOrigin();
		here[1] = 0;
		vector nose = GetOwner().GetTransformAxis(2);
		nose[1] = 0;
		nose.Normalize();
		vector toCentre = Vector(nose[2], 0, -nose[0]) * side;
		vector centre = here + toCentre * m_fGroundTurnRadius;
		// the widest wheel circle: the half track across, the wheelbase fore/aft (the nose wheel)
		float across = m_fGroundTurnRadius + m_fGroundHalfTrack;
		float outer = Math.Sqrt(across * across + m_fWheelbase * m_fWheelbase) + m_fGroundTurnClearance;
		float inner = Math.Max(m_fGroundTurnRadius - m_fGroundHalfTrack, 0);
		for (int deg = 0; deg <= 180; deg += 15)
		{
			float ang = deg * Math.DEG2RAD;
			vector spoke = nose * Math.Sin(ang) - toCentre * Math.Cos(ang);
			if (!af.IsPaved(centre + spoke * outer) || !af.IsPaved(centre + spoke * inner))
				return false;
		}
		return true;
	}

	//! Take off on a runway from where the aircraft stands on it (lined up, engines running or not: they are started).
	//! threshold is where the runway starts in the takeoff direction (on the centreline), heading that direction, length
	//! the usable metres from the threshold. Run-up on the brakes, roll, rotate, climb straight ahead, gear and flaps up,
	//! then HOLD the runway heading m_fTakeoffClearHeight above the runway.
	void EngageTakeoff(vector threshold, float heading, float length)
	{
		if (!IsAuthority())
			return;
		if (!m_Input)
		{
			Print("R3D_AutopilotComponent: no ADM_AirplaneInput on this aircraft, takeoff not started", LogLevel.ERROR);
			return;
		}
		ClearQueued();
		if (threshold[1] <= 0)
			threshold[1] = GetOwner().GetWorld().GetSurfaceY(threshold[0], threshold[2]);
		// a cold aircraft is started the way a pilot starts it: the engines spool up to idle with their start-up sound,
		// and the run-up waits for them (see the LINEUP to RUNUP step)
		if (m_Controller && (!m_Controller.IsEngineOn() || !m_Controller.IsAnyEngineOn()))
		{
			m_bColdStart = true;
			m_iColdStartSeq++;	// the wait runs afresh from this start, on whichever machine simulates
			m_Controller.StartEngines();
		}
		else if (m_fEngineStartAt < 0 || GetOwner().GetWorld().GetWorldTime() / 1000.0 - m_fEngineStartAt >= m_fEngineStartTime)
		{
			// warm (a wait still running is kept: a repeated command must not cut it short; by the clock, since with a
			// client simulating the aircraft nothing here clears the start time)
			m_bColdStart = false;
			m_fEngineStartAt = -1;
		}
		m_eMode = R3D_EAutopilotMode.TAKEOFF;
		m_vRwyThreshold = threshold;
		m_fRwyHeading = heading;
		m_fRwyLength = length;
		m_fHeading = heading;
		m_fAltitude = threshold[1] + m_fTakeoffClearHeight;
		m_fSpeed = m_fClimbOutSpeed * WeightFactor();
		m_iTakeoffSeq++;
		StartTakeoffLocal();
		Replication.BumpMe();
	}

	//! Take off on an airfield runway
	void EngageTakeoffRunway(notnull R3D_AirfieldRunway runway)
	{
		EngageTakeoff(runway.GetThreshold(GetOwner().GetWorld()), runway.m_fHeading, runway.m_fLength);
	}

	//! A fresh command: nothing queued behind the command it replaces is carried over (a landing replaced by one at
	//! another airfield went on to taxi toward the first airfield's node)
	protected void ClearQueued()
	{
		m_NextTaxiAirfield = null;
		m_NextTakeoffRunway = null;
		m_EndTurnAirfield = null;
		m_EndTurnTakeoff = null;
	}

	//! After the landing now flown: taxi on to an airfield node as the rollout slows to taxi speed, without stopping
	//! on the runway first (authority; null clears it)
	void SetTaxiAfterLanding(R3D_AirfieldData airfield, string node)
	{
		if (!IsAuthority())
			return;
		m_NextTaxiAirfield = airfield;
		m_sNextTaxiNode = node;
		m_bExitMissed = false;
	}

	//! After the taxi now driven: take off on this runway, turning onto it from the last stretch of the taxi without
	//! stopping before the line-up (authority; null clears it)
	void SetTakeoffAfterTaxi(R3D_AirfieldRunway runway)
	{
		if (!IsAuthority())
			return;
		if (m_EndTurnAirfield)
		{
			m_EndTurnTakeoff = runway;	// turning at the runway's end: for after the taxi that follows it
			return;
		}
		m_NextTakeoffRunway = runway;
	}

	//! Authority: start a queued taxi after the landing; false if there is none (or no way there)
	protected bool StartQueuedTaxi()
	{
		if (!m_NextTaxiAirfield)
			return false;
		R3D_AirfieldData af = m_NextTaxiAirfield;
		string node = m_sNextTaxiNode;
		R3D_AirfieldRunway thenTakeoff = m_NextTakeoffRunway;	// a takeoff queued behind this taxi stays queued
		m_NextTaxiAirfield = null;
		bool missed;
		if (TaxiByTurnoff(af, node, missed))
		{
			m_NextTakeoffRunway = thenTakeoff;
			return true;
		}
		if (RunwayEndTurnIfMissed(af, node, thenTakeoff, missed))
			return true;
		// an exit just ahead it is still too fast for: brake straight on and look again, no swerve into it
		// (also once it has rolled past that exit)
		if (missed)
			m_bExitMissed = true;
		// ... and before any way that leads back
		array<vector> way = {};
		vector here = GetOwner().GetOrigin();
		vector ahead = GetOwner().GetTransformAxis(2);
		if (m_eMode == R3D_EAutopilotMode.LAND && !m_bExitMissed && af.FindTaxiPath(here, ahead, node, way, GetSpan()) && LeadsBack(way, here, ahead))
			m_bExitMissed = true;
		if (m_bExitMissed && m_eMode == R3D_EAutopilotMode.LAND && GetOwner().GetPhysics().GetVelocity().Length() > RETRY_EXIT_MS)
		{
			m_fNextExitLook = GetOwner().GetWorld().GetWorldTime() + 250;
			m_NextTaxiAirfield = af;
			return true;
		}
		if (EngageTaxiTo(af, node))
		{
			m_NextTakeoffRunway = thenTakeoff;
			return true;
		}
		Print(string.Format("R3D_AutopilotComponent: no taxi path to %1 after the landing", node), LogLevel.WARNING);
		return false;
	}

	//! Authority: the taxi now driven leaves the runway by one of its set turnoffs (nothing to add to the way off)
	bool IsTaxiByTurnoff()
	{
		return m_eMode == R3D_EAutopilotMode.TAXI && m_bTaxiByTurnoff;
	}

	//! Authority: turning back on the runway after the landing, with the taxi to the queued node to follow by itself
	bool IsTurningBackOnRunway()
	{
		return m_eMode == R3D_EAutopilotMode.TAXI && m_EndTurnAirfield != null;
	}

	//! Authority, just landed with a taxi queued: leave the runway by its primary turnoff, or by the secondary one when
	//! the primary is behind or too close to slow down for. False if the runway has none set or none can be made
	//! (missed: one is too close or just passed: do not try it, carry on to the runway's end).
	protected bool TaxiByTurnoff(R3D_AirfieldData af, string node, out bool missed)
	{
		missed = false;
		R3D_AirfieldRunway rwy = af.FindRunwayAt(m_vRwyThreshold, m_fRwyHeading);
		if (!rwy)
			return false;
		IEntity owner = GetOwner();
		vector pos = owner.GetOrigin();
		float ms = owner.GetPhysics().GetVelocity().Length();
		float turnMs = TurnSpeed(90) / 3.6;
		float minAhead = 10 + Math.Max(ms * ms - turnMs * turnMs, 0) / (2 * TURNOFF_DECEL);
		array<string> turnoffs = {};
		turnoffs.Insert(rwy.m_sPrimaryTurnoff);
		turnoffs.Insert(rwy.m_sSecondaryTurnoff);
		array<vector> path = {};
		foreach (int i, string turnoff : turnoffs)
		{
			string miss;
			if (R3D_TestSwitch.IsOn("r3dMissTurnoff") && (i == 0 || (R3D_TestSwitch.Get("r3dMissTurnoff", miss) && miss == "2")))
			{
				missed = true;	// test hook: as if it had just rolled past the primary one (value 2: both)
				continue;
			}
			bool tooClose;
			if (!af.FindTurnoffPath(rwy, turnoff, pos, minAhead, node, path, tooClose, GetSpan()))
			{
				missed = missed || tooClose;
				continue;
			}
			PreparePath(af, node, path);
			EngageTaxi(path);
			m_bTaxiByTurnoff = true;
			string which = "primary";
			if (i > 0)
				which = "secondary";
			Print(string.Format("R3D_AutopilotComponent: leaving runway %1 by its %2 turnoff (%3), then to %4", rwy.m_sName, which, turnoff, node), LogLevel.NORMAL);
			return true;
		}
		// none set, or none that can be made: any other one ahead that leads there and fits, rather than turning back
		string exit;
		if (!R3D_TestSwitch.IsOn("r3dMissTurnoff") && af.FindExitPath(rwy, pos, minAhead, node, GetSpan(), path, exit))
		{
			PreparePath(af, node, path);
			EngageTaxi(path);
			m_bTaxiByTurnoff = true;
			Print(string.Format("R3D_AutopilotComponent: leaving runway %1 at %2, the best way ahead to %3 (span %4 m)", rwy.m_sName, exit, node, Math.Round(GetSpan() * 10) / 10), LogLevel.NORMAL);
			return true;
		}
		// one just ahead that it can no longer slow down for: on to the runway's end, not a late swerve into it
		array<vector> late = {};
		if (af.FindExitPath(rwy, pos, 0, node, GetSpan(), late, exit))
			missed = true;
		return false;
	}

	//! Authority, just landed with a taxi queued: if the way to the node lies behind (it rolled past the last turnoff),
	//! roll on along the centreline and turn round at the runway's end across its width, not on the spot where it
	//! stopped (a wheel on the grass on a narrow runway). The taxi to the node is a second path once that turn is done:
	//! one path doubling back along the runway would be picked up part-way. True if the roll-on was engaged.
	//! missed: a turnoff just ahead cannot be made any more, so turn at the end although the way seems to lie ahead.
	protected bool RunwayEndTurnIfMissed(R3D_AirfieldData af, string node, R3D_AirfieldRunway thenTakeoff, bool missed = false)
	{
		float turnR = m_fGroundTurnRadius;
		string cli;
		if (turnR <= 0 && R3D_TestSwitch.Get("r3dGroundTurnRadius", cli))
			turnR = cli.ToFloat();	// test hook: the radius for an aircraft that has none set
		if (turnR <= 0 || m_fRwyWidth <= 0 || !af)
		{
			if (turnR > 0)
				Print(string.Format("R3D_AutopilotComponent: taxi after the landing: runway width %1, no turn at its end", m_fRwyWidth), LogLevel.NORMAL);
			return false;
		}
		IEntity owner = GetOwner();
		vector pos = owner.GetOrigin();
		vector dir = Vector(Math.Sin(m_fRwyHeading * Math.DEG2RAD), 0, Math.Cos(m_fRwyHeading * Math.DEG2RAD));
		array<vector> way = {};
		if (!af.FindTaxiPath(pos, dir, node, way, GetSpan()))
			return false;
		// the way doubles back while still on the runway (it may first run ahead to a runway node and turn there, on
		// the spot)
		vector thr = m_vRwyThreshold;
		thr[1] = 0;
		vector rightR = Vector(dir[2], 0, -dir[0]);
		float worst = 1;
		vector at = pos;
		at[1] = 0;
		foreach (vector q : way)
		{
			vector qq = q;
			qq[1] = 0;
			vector d = qq - at;
			if (d.Length() > 5)
			{
				worst = Math.Min(worst, vector.Dot(d.Normalized(), dir));
				at = qq;
			}
			float qa = vector.Dot(qq - thr, dir);
			if (qa < 0 || qa > m_fRwyLength || Math.AbsFloat(vector.Dot(qq - thr, rightR)) > m_fRwyWidth * 0.5)
				break;	// off the runway: the rest is taxiways
		}
		if (worst > -0.3 && !missed)
		{
			Print(string.Format("R3D_AutopilotComponent: taxi after the landing: the way to %1 does not double back on the runway (%2)", node, worst), LogLevel.NORMAL);
			return false;	// the way off is ahead (a turnoff, or the far end's taxiway)
		}
		vector p0 = pos;
		p0[1] = 0;
		float along = vector.Dot(p0 - thr, dir);
		float r = turnR;
		float endRoom = Math.Max(m_fWheelbase + m_fGroundTurnClearance + 5, 15);	// past the circle, for the nose wheel
		float centreAlong = m_fRwyLength - endRoom - r;
		// the circle's path swings r either side of the centreline, and each wheel sweeps a circle of its own around the
		// same centre: sqrt((r + its offset across)^2 + its offset fore/aft^2). A runway narrower than the widest of
		// those plus the clearance gets a tighter circle (Everon: 40 m wide; a nominal 22 m radius, and then a
		// 16.5 m one sized on the half track alone, put a main wheel off the edge)
		float fitR = EndTurnFitRadius(m_fRwyWidth * 0.5 - m_fGroundTurnClearance);
		if (r > fitR && fitR >= turnR * m_fGroundMinRadiusFrac)
		{
			Print(string.Format("R3D_AutopilotComponent: taxi after the landing: runway %1 m wide, turn radius %2 m tightened to %3 m", m_fRwyWidth, r, Math.Round(fitR * 10) / 10), LogLevel.NORMAL);
			r = fitR;
			centreAlong = m_fRwyLength - endRoom - r;
		}
		// little runway left: as tight a circle as still brings its start 65 m ahead
		if (centreAlong < along + 65)
		{
			r = Math.Max(m_fRwyLength - endRoom - along - 65, turnR * m_fGroundMinRadiusFrac);
			centreAlong = m_fRwyLength - endRoom - r;
		}
		if (r > fitR || centreAlong < along + 65)	// 60 m before the circle's centre the path moves to the runway's side
		{
			Print(string.Format("R3D_AutopilotComponent: taxi after the landing: no turn at the runway's end (radius %1 m, %2 m along of %3)", r, Math.Round(along), m_fRwyLength), LogLevel.NORMAL);
			return false;	// the turning circle does not fit the runway, or too near the end already: straight to the node
		}
		// no need to roll on to the very end: turn as soon as there is room to slow down and move to the runway's side
		// (never short of a turnoff still ahead that it cannot take from here: the turn must come out before it, else it
		// overshoots that one too and turns round again)
		float turnAt = along + END_TURN_AHEAD;
		R3D_AirfieldRunway landRwy = af.FindRunwayAt(m_vRwyThreshold, m_fRwyHeading);
		if (landRwy)
		{
			array<string> exits = {landRwy.m_sPrimaryTurnoff, landRwy.m_sSecondaryTurnoff};
			foreach (string exit : exits)
			{
				if (af.FindNode(exit) < 0)
					continue;
				vector ep = af.GetNodePosition(exit);
				ep[1] = 0;
				float exitAlong = vector.Dot(ep - thr, dir);
				if (exitAlong > along)
					turnAt = Math.Max(turnAt, exitAlong + END_TURN_AHEAD);
			}
		}
		centreAlong = Math.Min(centreAlong, turnAt);
		// a circle tightened for a narrow runway is run wide on its far (left) side: move it to the right, into the
		// clearance there (none on a runway wide enough for the normal radius)
		vector c = thr + dir * centreAlong + rightR * (m_fGroundTurnClearance * Math.Min(END_TURN_SHIFT * Math.Max(turnR - r, 0) / turnR, 1));
		array<vector> path = {};
		for (float a = along + 40; a < centreAlong - 60; a += 40)
			path.Insert(thr + dir * a);
		AddHalfTurn(path, c, dir, r);
		EngageTaxi(path);	// (clears the queue)
		m_EndTurnAirfield = af;
		m_sEndTurnNode = node;
		m_EndTurnTakeoff = thenTakeoff;
		Print(string.Format("R3D_AutopilotComponent: rolled past the last turnoff (%1 m along the runway): turning at its end, radius %2 m, then to %3", Math.Round(along), r, node), LogLevel.NORMAL);
		return true;
	}

	//! The largest runway-end turn radius whose wheel circles all stay within halfRoom of the centreline: each wheel on
	//! the ground (offset x across, z fore/aft of the origin, which follows the path) sweeps sqrt((r + |x|)^2 + z^2).
	//! No wheels: m_fGroundHalfTrack across, none fore/aft. Below 0: no circle fits.
	protected float EndTurnFitRadius(float halfRoom)
	{
		IEntity owner = GetOwner();
		VehicleWheeledSimulation ws = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
		float best = halfRoom - m_fGroundHalfTrack;
		bool any;
		if (ws)
		{
			for (int w = 0; w < ws.WheelCount(); w++)
			{
				// on the ground: where it touches; in the air (a wheel still up just after touchdown): the wheel's own
				// position, which is good across and fore/aft (only its height is off, see ADM_FixedWingSimulation)
				vector l;
				if (ws.WheelHasContact(w))
					l = owner.CoordToLocal(ws.WheelGetContactPosition(w));
				else
					l = ws.WheelGetPosition(w);
				float x = Math.AbsFloat(l[0]);	// either side: the path crosses the runway both ways
				float z = l[2];
				if (z * z >= halfRoom * halfRoom)
					return -1;	// this wheel alone is wider than the room: no circle fits
				float rw = Math.Sqrt(halfRoom * halfRoom - z * z) - x;
				if (!any || rw < best)
					best = rw;
				any = true;
			}
		}
		return best;
	}

	//! Authority, the turn at the runway's end done: the taxi to the node, with the points behind the nose dropped (no
	//! turn back to a point it has just passed). False if there was no such turn.
	protected bool StartAfterEndTurn()
	{
		if (!m_EndTurnAirfield)
			return false;
		R3D_AirfieldData af = m_EndTurnAirfield;
		string node = m_sEndTurnNode;
		R3D_AirfieldRunway thenTakeoff = m_EndTurnTakeoff;
		m_EndTurnAirfield = null;
		m_EndTurnTakeoff = null;
		IEntity owner = GetOwner();
		vector pos = owner.GetOrigin();
		vector fwd = owner.GetTransformAxis(2);
		fwd[1] = 0;
		fwd.Normalize();
		array<vector> path = {};
		// a node ahead that it can reach on the paving; only without one the usual way, less the points behind the nose
		// (nor when it is all but standing on the node it wants: no tour of the airfield to come back to it)
		if (vector.DistanceXZ(af.GetNodePosition(node), pos) > 40 && af.FindTaxiPathFacing(pos, fwd, node, path, GetSpan()))
		{
			PreparePath(af, node, path);
			EngageTaxi(path);
			m_NextTakeoffRunway = thenTakeoff;
			return true;
		}
		if (!af.FindTaxiPath(pos, fwd, node, path, GetSpan()))
		{
			Print(string.Format("R3D_AutopilotComponent: no taxi path to %1 after the turn at the runway's end", node), LogLevel.WARNING);
			return false;
		}
		while (path.Count() > 1)
		{
			vector d = path[0] - pos;
			d[1] = 0;
			if (vector.Dot(d, fwd) >= 0)
				break;
			path.RemoveOrdered(0);
		}
		PreparePath(af, node, path);
		EngageTaxi(path);
		m_NextTakeoffRunway = thenTakeoff;
		return true;
	}

	//! Authority: start a queued takeoff after the taxi; false if there is none
	protected bool StartQueuedTakeoff()
	{
		if (StartAfterEndTurn())
			return true;
		if (!m_NextTakeoffRunway)
			return false;
		R3D_AirfieldRunway rwy = m_NextTakeoffRunway;
		m_NextTakeoffRunway = null;
		EngageTakeoffRunway(rwy);
		return true;
	}

	//! Authority, every frame (whichever machine flies): hand a landing rollout on to its queued taxi below taxi speed,
	//! and a taxi on to its queued takeoff on its last stretch
	protected void UpdateQueued(IEntity owner)
	{
		TryReport();
		if (m_eMode != R3D_EAutopilotMode.LAND && m_eMode != R3D_EAutopilotMode.TAXI)
			return;
		Physics ph = owner.GetPhysics();
		if (!ph)
			return;
		vector pos = owner.GetOrigin();
		float kmh = ph.GetVelocity().Length() * 3.6;
		if (m_eMode == R3D_EAutopilotMode.LAND && m_NextTaxiAirfield)
		{
			float wheelAGL = pos[1] - Math.Max(owner.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
			if (wheelAGL < 1.5 && kmh < m_fTaxiSpeed + 15 && owner.GetWorld().GetWorldTime() >= m_fNextExitLook)
				StartQueuedTaxi();
		}
		else if (m_eMode == R3D_EAutopilotMode.TAXI && m_NextTakeoffRunway && !m_aTaxiPath.IsEmpty())
		{
			// (not while still coming the wrong way along the runway, with the turn round ahead)
			if (vector.DistanceXZ(pos, m_aTaxiPath[m_aTaxiPath.Count() - 1]) < TAKEOFF_HANDOVER && vector.Dot(owner.GetTransformAxis(2), m_NextTakeoffRunway.GetDir()) > -0.5)
				StartQueuedTakeoff();
		}
	}

	//! Land on an airfield runway
	void EngageLandingRunway(notnull R3D_AirfieldRunway runway)
	{
		EngageLanding(runway.GetThreshold(GetOwner().GetWorld()), runway.m_fHeading, runway.m_fLength, runway.m_fTouchdownAlong);
		if (m_eMode == R3D_EAutopilotMode.LAND)
			m_fRwyWidth = runway.m_fWidth;
	}

	protected void StartTaxiLocal()
	{
		m_iTaxiSeqSeen = m_iTaxiSeq;
		vector here = GetOwner().GetOrigin();
		here[1] = 0;
		m_vTaxiFrom = here;
		m_iTaxiSeg = 0;
		// picked up part-way (another machine began it): carry on from the leg the aircraft is on, not back to the first
		// point. A leg counts when the aircraft is alongside it, within 30 m. Starting beside the path (a dump 29 m off
		// the taxiway, level with its first point) is not part-way: the leg must be at most half as far as that point,
		// or the aircraft skips the way out to the taxiway and cuts across the grass.
		float alongside = 30;
		if (!m_aTaxiPath.IsEmpty())
		{
			float toFirst = vector.DistanceXZ(here, TaxiPoint(0));
			if (toFirst > 15)
				alongside = Math.Min(alongside, toFirst * 0.5);
		}
		vector nose = GetOwner().GetTransformAxis(2);
		for (int i = 1; i < m_aTaxiPath.Count(); i++)
		{
			vector a = TaxiPoint(i - 1);
			vector b = TaxiPoint(i);
			if (vector.Dot(b - a, nose) < 0)
				continue;	// runs the other way: not the leg it is on (a path that turns round and comes back past here)
			float t = SegmentParam(here, a, b);
			if (t <= 0 || t >= 1 || vector.DistanceXZ(here, a + (b - a) * t) > alongside)
				continue;
			m_iTaxiSeg = i;
			m_vTaxiFrom = a;
		}
		// already past the last point (within 30 m): on the last leg, where the taxi stops, not back to the start
		int last = m_aTaxiPath.Count() - 1;
		if (last >= 1)
		{
			vector la = TaxiPoint(last - 1);
			vector lb = TaxiPoint(last);
			if (SegmentParam(here, la, lb) >= 1 && vector.DistanceXZ(here, lb) < 30)
			{
				m_iTaxiSeg = last;
				m_vTaxiFrom = la;
			}
		}
		m_iTaxiTurnSide = 0;
		if (m_iTaxiSeg == 0)
			m_iTaxiTurnSide = TurnRoundSide(here);
		m_bTaxiTurnedRound = m_iTaxiTurnSide != 0;
		m_bTaxiDone = false;
		m_bTaxiDoneSent = false;
		m_fTaxiThrottleTrim = m_fTaxiThrottleStart;
		m_fTaxiRemaining = 0;
		ArmEngineStartWait();
	}

	//! After turning round at the start of a taxi: the half circle ended a turning circle to the side of the first leg, so
	//! the corner onto the second leg is met from the side. Waiting for that corner swung a transport 28 m past the lane. The
	//! turn onto the second leg's line starts where an arc of m_fGroundTurnRadius from here would just end on it.
	//! True while on that arc, with its curvature (1/m, right positive)
	protected bool JoinSecondLeg(IEntity owner, vector here, out float curvature)
	{
		curvature = 0;
		if (m_aTaxiPath.Count() < 2 || m_iTaxiSeg > 1 || m_fGroundTurnRadius <= 0)
		{
			m_bTaxiTurnedRound = false;
			return false;
		}
		vector corner = TaxiPoint(0);
		vector d1 = corner - TaxiPoint(-1);
		vector d2 = TaxiPoint(1) - corner;
		d1[1] = 0;
		d2[1] = 0;
		float leg = d2.Length();
		if (d1.Length() < 5 || leg < 5)
		{
			m_bTaxiTurnedRound = false;
			return false;
		}
		d1.Normalize();
		d2.Normalize();
		vector rightOf2 = Vector(d2[2], 0, -d2[0]);
		int side = 1;	// the corner's: right 1
		if (vector.Dot(d2, Vector(d1[2], 0, -d1[0])) < 0)
			side = -1;
		vector nose = owner.GetTransformAxis(2);
		nose[1] = 0;
		nose.Normalize();
		float off = vector.Dot(here - corner, rightOf2) * side;	// metres still on the near side of the second leg's line
		float turn = Math.Acos(Math.Clamp(vector.Dot(nose, d2), -1, 1));	// still to turn
		float ahead = vector.Dot(here - corner, d2);
		// the arc would end too far down the second leg: the ordinary way, round the corner
		if (ahead + off > leg - 10)
		{
			m_bTaxiTurnedRound = false;
			return false;
		}
		// turning round the other way (the side known to be paved): not before that is done
		if (m_iTaxiTurnSide != 0 && m_iTaxiTurnSide != side)
			return false;
		// on the line and along it, or across it: ordinary path following from here, on the second leg
		if ((turn < 0.15 && off < 3) || off < 0.3)
		{
			m_bTaxiTurnedRound = false;
			m_iTaxiSeg = Math.Max(m_iTaxiSeg, 1);
			m_iTaxiTurnSide = 0;
			return false;
		}
		// only moving toward the line, and turning the corner's way
		if (vector.Dot(nose, rightOf2) * side >= 0)
			return false;
		float reach = 1 - Math.Cos(turn);
		if (off > m_fGroundTurnRadius * reach)
			return false;
		curvature = side * reach / off;
		m_iTaxiTurnSide = 0;
		return true;
	}

	//! Starting a taxi with its first point behind the nose and a corner there: turn round the same way as that corner,
	//! so the half circle ends before the corner. Round the other way it ends beyond it, and the aircraft has to loop
	//! back (Everon dump, arrived from the north: onto the grass). 0: the nearer side, as usual (no such corner, or
	//! that half circle is not known to be all paved).
	protected int TurnRoundSide(vector here)
	{
		if (m_fGroundTurnRadius <= 0 || m_aTaxiPath.Count() < 2)
			return 0;
		vector nose = GetOwner().GetTransformAxis(2);
		nose[1] = 0;
		nose.Normalize();
		vector d1 = TaxiPoint(0) - here;
		vector d2 = TaxiPoint(1) - TaxiPoint(0);
		d1[1] = 0;
		d2[1] = 0;
		if (d1.Length() < 5 || d2.Length() < 5)
			return 0;
		d1.Normalize();
		d2.Normalize();
		float corner = vector.Dot(d2, Vector(d1[2], 0, -d1[0]));	// right: positive
		if (vector.Dot(nose, d1) > -0.5)
			return 0;
		int side = 1;
		if (corner < 0)
			side = -1;
		if (Math.AbsFloat(corner) < 0.5)
		{
			// no corner to go by: the nearer side
			side = 1;
			if (vector.Dot(d1, Vector(nose[2], 0, -nose[0])) < 0)
				side = -1;
		}
		R3D_AirfieldData af = R3D_Airfields.FindNearest(here);
		if (IsTurnPaved(af, side))
			return side;
		if (IsTurnPaved(af, -side))
			return -side;
		return 0;
	}

	//! A taxi or takeoff begins on this machine: after a cold start the wait runs from now (in full again on a machine
	//! that takes the aircraft over while it still stands), not once the aircraft is moving
	protected void ArmEngineStartWait()
	{
		if (!m_bColdStart)
		{
			m_fEngineStartAt = -1;
			return;
		}
		if (m_iColdStartSeq == m_iColdStartSeqSeen)
			return;	// this start's wait is already running or done here: a repeated command does not restart or cut it
		m_iColdStartSeqSeen = m_iColdStartSeq;
		m_fEngineStartAt = -1;
		IEntity owner = GetOwner();
		if (owner.GetPhysics() && owner.GetPhysics().GetVelocity().Length() > 1)
			return;
		m_fEngineStartAt = owner.GetWorld().GetWorldTime() / 1000.0;
	}

	//! Seconds this aircraft stands still after a cold start before the autopilot moves it (the prefab's value):
	//! whatever times a taxi or takeoff from outside (a mission, a test) adds this to its own limit
	float GetEngineStartTime()
	{
		return m_fEngineStartTime;
	}

	//! True once the aircraft may move under its own power: every running engine at idle, and m_fEngineStartTime
	//! passed since this machine saw them starting. With no engine running it stays false (nothing to move with).
	protected bool EnginesReady(float now)
	{
		if (!m_Controller)
			return true;
		if (!m_Controller.AreEnginesAtIdle())
		{
			if (m_fEngineStartAt < 0)
				m_fEngineStartAt = now;
			return false;
		}
		if (m_fEngineStartAt < 0)
			return true;
		if (now - m_fEngineStartAt < m_fEngineStartTime)
			return false;
		m_fEngineStartAt = -1;
		return true;
	}

	protected void StartTakeoffLocal()
	{
		m_iTakeoffSeqSeen = m_iTakeoffSeq;
		m_eTakeoffPhase = R3D_ETakeoffPhase.LINEUP;
		m_fTakeoffPhaseAt = GetOwner().GetWorld().GetWorldTime() / 1000.0;
		ArmEngineStartWait();
		m_fAirborneSince = -1;
		m_fFlapsUpAt = -1;
		m_bTakeoffDoneSent = false;
		m_bTakeoffRejected = false;
		m_fLiftoffAlong = -1;
		m_bTakeoffFlapsUp = false;
		m_bInitialClimb = false;
		m_fThrottle = m_Input.GetThrustLever();
		// picked up in the air (another machine began it): carry on with the climb-out
		IEntity owner = GetOwner();
		vector pos = owner.GetOrigin();
		float wheelAGL = pos[1] - Math.Max(owner.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
		vector vel;
		if (owner.GetPhysics())
			vel = owner.GetPhysics().GetVelocity();
		// picked up on the takeoff roll (a pilot let go, or this machine took over): carry on rolling; the rotation
		// follows at its speed
		if (wheelAGL <= 0.6 && vel.Length() * 3.6 > 40)
			m_eTakeoffPhase = R3D_ETakeoffPhase.ROLL;
		if (wheelAGL > 3 || (wheelAGL > 0.6 && vel[1] > 0.3))
		{
			m_eTakeoffPhase = R3D_ETakeoffPhase.CLIMB;
			// still low: the initial climb's attitude hold first
			m_bInitialClimb = wheelAGL < m_fInitialClimbHeight;
			m_fInitialClimbTrim = 0.5;	// about the pull a climb near the lift-off speed needs; the rest is learnt
		}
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

	//! Simulating owner (a client): the taxi reached its last point
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_TaxiDone(int taxiSeq)
	{
		HoldReport(R3D_EAutopilotMode.TAXI, taxiSeq);
	}

	//! Simulating owner (a client): the takeoff climbed out (or was rejected and stopped)
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_TakeoffDone(int takeoffSeq, bool rejected)
	{
		HoldReport(R3D_EAutopilotMode.TAKEOFF, takeoffSeq, rejected);
	}

	//! Authority: climbed out, hold the runway heading at the clear height; or rejected, stopped on the runway
	protected void TakeoffDone(bool rejected)
	{
		m_bTakeoffRejected = rejected;
		if (rejected)
			Disengage();
		else
			EngageHold(m_fRwyHeading, m_fAltitude, m_fSpeed);
	}

	//! TAKEOFF: where it has got to (on the machine flying it)
	R3D_ETakeoffPhase GetTakeoffPhase()
	{
		return m_eTakeoffPhase;
	}

	//! The last takeoff was rejected (too slow for the runway left)
	bool IsTakeoffRejected()
	{
		return m_bTakeoffRejected;
	}

	//! The last takeoff's lift-off: metres past the threshold (-1 before) and speed, km/h
	float GetLiftoffAlong()
	{
		return m_fLiftoffAlong;
	}

	float GetLiftoffKmh()
	{
		return m_fLiftoffKmh;
	}

	//! TAXI: metres still to go along the path
	float GetTaxiRemaining()
	{
		return m_fTaxiRemaining;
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
			// a true airspeed (m_fSpeed may be equivalent) along the nose: the ground velocity less the wind
			vector airStart = owner.GetTransformAxis(2) * (m_fSpeed / 3.6 / EasFactor());
			if (m_Sim && m_bAirspeedSpeeds)
				airStart = airStart - m_Sim.GetWindVector();
			ph.SetVelocity(airStart);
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
		// (a player in the pilot seat does not stop it: ADM_AirplaneInput keeps their axes off it until they take
		// the controls, which switches it off. Letting go on the seating alone handed a climbing aircraft to whatever
		// the mouse did, and it broke up at 3.8 g)
		if (m_Damage && m_Damage.GetState() == EDamageState.DESTROYED)
			return false;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (IsAuthority())
			UpdateQueued(owner);
		if (!FliesHere())
		{
			// stopped and switched off (a taxi or landing ended): the stick, pedals and nose wheel to neutral, so the
			// last small steering or rudder command does not count as input and keep the parked aircraft awake
			if (m_bFlying && m_eMode == R3D_EAutopilotMode.OFF && m_Input && !m_Input.IsControlActive() && (!m_Rpl || m_Rpl.IsOwner()))
			{
				Physics phStop = owner.GetPhysics();
				if (!phStop || phStop.GetVelocity().LengthSq() < 4)
				{
					m_Input.SetPilotControls(0, 0, 0);
					m_Input.SetPilotSteer(0);
				}
			}
			// stopped flying with the speed brakes out (switched off or taken over in a dive): in, unless a player has
			// the controls and works the lever himself
			if ((m_bAimBrakeOut || m_fAimBrakeInAt >= 0) && m_Input && !m_Input.IsControlActive() && (!m_Rpl || m_Rpl.IsOwner()))
				UpdateAimBrakes(false, 0, 0, timeSlice);
			// whatever flies next (this machine later, or another owner) starts the dive's brake and rudder afresh
			m_fAimBrake = 0;
			m_fAimRudderTrim = 0;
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
			m_vLastNoseAxis = vector.Zero;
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
			m_fAileronTrim = 0;
			m_fRawFloor = 0;
			m_fTerrainFloor = 0;
			// (again) flown from here, e.g. this machine took the aircraft over or a pilot let go: a taxi or takeoff
			// carries on from where the aircraft is now, not from this machine's old state
			if (m_eMode == R3D_EAutopilotMode.TAXI)
				StartTaxiLocal();
			else if (m_eMode == R3D_EAutopilotMode.TAKEOFF)
				StartTakeoffLocal();
			else if (m_eMode == R3D_EAutopilotMode.LAND)
				ResumeLandingLocal(owner, pitch);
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
		// steep or far over (an upset, a dive) the Euler angles' rates are not the body's: the nose's elevation changes
		// as the turn swings it, and the roll angle is meaningless near the vertical. Damping on them drove the stick
		// from full pull to push about once a second in a jet's upset (+-100 deg/s) until it hit the ground. There
		// the rates come from the body axes themselves (the roll's sign learnt from the Euler one in level flight)
		float pitchRateNow = (pitch - m_fLastPitch) / timeSlice;
		float rollRateNow = dRoll / timeSlice;
		vector noseNow = owner.GetTransformAxis(2);
		vector upNow = owner.GetTransformAxis(1);
		if (m_vLastNoseAxis != vector.Zero)
		{
			float qBody = vector.Dot(noseNow - m_vLastNoseAxis, upNow) / timeSlice * Math.RAD2DEG;	// nose toward the canopy: up
			float pBody = vector.Dot(upNow - m_vLastUpAxis, owner.GetTransformAxis(0)) / timeSlice * Math.RAD2DEG;
			// which way the Euler roll counts: from the attitude itself (the right wing low against the roll angle's
			// sign), not from rates (a turn's heading change could outweigh the roll and teach the wrong sign)
			if (m_fRollBodySign == 0 && Math.AbsFloat(pitch) < 60 && Math.AbsFloat(roll) > 5 && Math.AbsFloat(roll) < 85)
			{
				if (-owner.GetTransformAxis(0)[1] * roll > 0)
					m_fRollBodySign = 1;
				else
					m_fRollBodySign = -1;
			}
			// blended in from 35 to 45 deg of pitch or 40 to 50 deg of bank (no step in the damping at the switch)
			float wBody = Math.Clamp(Math.Max((Math.AbsFloat(pitch) - 35) / 10, (Math.AbsFloat(roll) - 40) / 10), 0, 1);
			if (wBody > 0)
			{
				pitchRateNow += (qBody - pitchRateNow) * wBody;
				if (m_fRollBodySign != 0)
					rollRateNow += (pBody * m_fRollBodySign - rollRateNow) * wBody;
				else if (Math.AbsFloat(pitch) > 60)
					rollRateNow = 0;	// no sign yet, near the vertical: no Euler spike either
			}
		}
		m_vLastNoseAxis = noseNow;
		m_vLastUpAxis = upNow;
		m_fPitchRate += (pitchRateNow - m_fPitchRate) * rateK;
		m_fRollRate += (rollRateNow - m_fRollRate) * rateK;
		float dYaw = yaw - m_fLastYaw;
		if (dYaw > 180)
			dYaw -= 360;
		else if (dYaw < -180)
			dYaw += 360;
		m_fTurnRate += (dYaw / timeSlice - m_fTurnRate) * (1 - Math.Pow(0.9, timeSlice * 60));	// a tenth at 60 updates a second
		m_fLastPitch = pitch;
		m_fLastRoll = roll;
		m_fLastYaw = yaw;

		// speed brakes in before the ground modes and the landing roll take over (UpdateAimBrakes only acts when out)
		if (m_eMode != R3D_EAutopilotMode.AIM)
			UpdateAimBrakes(false, 0, 0, timeSlice);

		// on the ground: the taxi, and the takeoff's run-up, roll and rotation, set the controls themselves
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (m_eMode == R3D_EAutopilotMode.TAXI)
		{
			// the next flight starts from a fresh terrain floor, not the one left from before the taxi
			m_fNextTerrain = 0;
			m_fTerrainFloor = 0;
			m_fRawFloor = 0;
			TaxiFrame(owner, pos, kmh, roll, timeSlice);
			return;
		}

		// terrain floor: rises at once over high ground ahead, falls away slowly once past it (no hunting over every crest).
		// Not sampled on a taxi (no use there: 49-65 height queries four times a second); each aircraft at its own phase.
		if (now >= m_fNextTerrain)
		{
			if (m_fNextTerrain <= 0)
				m_fNextTerrain = now + Math.RandomFloat01() * 0.25;
			else
				m_fNextTerrain = now + 0.25;
			m_fRawFloor = TerrainFloor(owner, pos, vel);
		}
		if (m_fRawFloor > m_fTerrainFloor)
			m_fTerrainFloor = m_fRawFloor;
		else
			m_fTerrainFloor = Math.Max(m_fRawFloor, m_fTerrainFloor - m_fFloorDecay * timeSlice);
		bool takeoff = m_eMode == R3D_EAutopilotMode.TAKEOFF;
		if (takeoff && UpdateTakeoff(owner, pos, vel, kmh, pitch, roll, now, timeSlice))
			return;

		// stall protection: closer than the warning margin, give up bank and pull in proportion, and add power
		float stallEase = 1;
		if (m_bStallProtection && m_Sim)
		{
			// the main wing's pitch-up stall: a tailplane or negative stall is made worse by easing the nose down
			float warn = Math.Max(m_Sim.GetStallWarnMargin(), 0.5);
			m_fStallMargin = GustFilteredMargin(m_Sim.GetWingStallMargin(), warn, vel, now, timeSlice);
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
		// the takeoff climb-out flies like a go-around: full power, the nose held at least at the go-around attitude
		// (stall protection still eases it), the climb not eased in, until the flaps come up
		if (takeoff && m_fWheelAGL < m_fFlapsUpHeight)
			goAround = true;
		// a takeoff cut short by another command (a route, a hold) leaves its flaps out: up they come here
		// (a landing called off too, on an aircraft that sets m_fFlapsUpSpeed)
		if (!takeoff && !landing)
			wantKmh = CleanUpFlaps(owner, pos, vel, kmh, wantKmh);

		// where to: a direction to fly, and a bank to hold in a steady turn (the orbit)
		float bankFF;
		vector dir = WantedDirection(owner, pos, vel, bankFF);
		bool aim = m_eMode == R3D_EAutopilotMode.AIM;
		if (landing && m_bGlideCaptured)
			m_fWantAltitude = m_fGlideAlt;
		else if (aim)
			m_fWantAltitude = pos[1];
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
		else if (takeoff)
			bankLimit = Math.Min(bankLimit, 10);	// the climb-out: straight ahead, low and slow
		else if (aim && AimPullingLocal())
			bankLimit = Math.Min(bankLimit, 3);		// the pull-out: wings level, all the lift on the climb
		else if (aim)
			bankLimit = Math.Min(bankLimit, 30 + Math.Clamp((Math.AbsFloat(hdgErr) - 5) * 3, 0, 15));	// the dive: small corrections onto the point (up to 45 deg while well off it)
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
				bankLimit = Math.Min(bankLimit, m_fMaxBank - (m_fMaxBank - Math.Min(m_fLowBank, m_fMaxBank)) * lowFrac);
			}
		}
		// AIM dive: a slow integral on the track error, so a steady sideways pull does not leave the path a degree off
		// the point (the heading loop alone needs that error to hold the bank against it)
		if (aim && !AimPullingLocal() && Math.AbsFloat(hdgErr) < 5)
			m_fAimBankBias = Math.Clamp(m_fAimBankBias + hdgErr * m_fHeadingGain * 0.6 * timeSlice, -5, 5);
		else if (!aim || AimPullingLocal())
			m_fAimBankBias = 0;
		// AIM well off the point (a turn-in from a racetrack left it 20 deg off at 5 km): twice the heading gain, or the
		// pursuit only came onto the point a kilometre short and passes 2-4 never fired
		float hdgGain = m_fHeadingGain;
		if (aim && !AimPullingLocal())
			hdgGain *= 1 + Math.Clamp((Math.AbsFloat(hdgErr) - 3) / 5, 0, 1);
		float bankTarget = Math.Clamp(bankFF + hdgErr * hdgGain + m_fAimBankBias, -bankLimit, bankLimit);
		m_fWantBank = Slew(m_fWantBank, bankTarget, m_fBankSlew * timeSlice);
		if (aim && R3D_TestSwitch.IsOn("r3dApAimDebug") && GetGame().GetWorld().GetWorldTime() > m_fAimDbgAt)
		{
			m_fAimDbgAt = GetGame().GetWorld().GetWorldTime() + 1000;
			Print(string.Format("R3D_AutopilotComponent AIMDBG: hdgErr %1 bankFF %2 bias %3 target %4 limit %5 want %6 roll %7 stallEase %8 pull %9", hdgErr, bankFF, m_fAimBankBias, bankTarget, bankLimit, m_fWantBank, roll, stallEase, AimPullingLocal()), LogLevel.NORMAL);
		}
		// upset (taken over far past the bank limit, or banked in a steep dive): wings level first, with the elevator
		// unloaded; only then the attitude and climb loops pull. Pulling (or pushing) at 60-80 deg of bank turned the
		// aircraft and dug the nose in: a jet spun in from an 80 deg bank at 355 km/h
		if (landing || takeoff || aim)
			m_bUpset = false;
		else if (Math.AbsFloat(roll) > Math.Max(bankLimit + 20, 65) || (Math.AbsFloat(roll) > 35 && pitch < -25))
			m_bUpset = true;
		else if (Math.AbsFloat(roll) < 20)
			m_bUpset = false;	// held until the wings are nearly level
		if (m_bUpset)
			m_fWantBank = 0;
		if (aim && AimPullingLocal())
			m_fWantBank = Math.Clamp(m_fWantBank, -bankLimit, bankLimit);	// wings level at once, not eased over seconds

		// altitude -> wanted climb rate (soft inside the deadband, rate-limited) -> pitch, with a slow trim term that
		// finds the level-flight pitch at any speed
		float vs = vel[1];
		float altErr = m_fWantAltitude - pos[1];
		float band = Math.Max(m_fAltitudeDeadband, 1);
		if (Math.AbsFloat(altErr) < band)
			altErr = altErr * Math.AbsFloat(altErr) / band;
		float climbTarget = Math.Clamp(altErr * m_fAltitudeGain, -MaxDescent(), MaxClimb(landing || goAround, pos[1]));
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
		// still climbing (or sinking) away from the wanted height, e.g. taken over in a zoom: turned round quickly, not
		// eased (a 25 m/s zoom eased at the usual rate carried it hundreds of metres past the height)
		if (!(landing && m_bGlideCaptured) && altErr * m_fClimbWant < 0 && Math.AbsFloat(altErr) > band)
			slew = Math.Max(slew, m_fClimbSlew * 3);
		m_fClimbWant = Slew(m_fClimbWant, climbTarget, slew * timeSlice);
		// within the climb and descent the loop may ask for: after an upset in a steep dive the wanted climb was the dive's
		// own (-126 m/s) and eased back from there so slowly that a jet flew on down into the sea at 800 km/h
		if (!(landing && m_bGlideCaptured) && !aim)
			m_fClimbWant = Math.Clamp(m_fClimbWant, -MaxDescent(), m_fMaxClimb);
		// in a bank the lift tilts: more pitch for the load factor 1 / cos(bank), so the turn holds its height
		float bankRad = Math.Min(Math.AbsFloat(roll), 70) * Math.DEG2RAD;
		float bankComp = (1 / Math.Cos(bankRad) - 1) * m_fBankPitch;
		// the terrain awareness fly-up has the stick: the trims are not learnt from a pull they did not make
		bool tawsHasStick = m_Taws && m_Taws.OverridesInput(ADM_InputType.Elevator);
		if (!tawsHasStick && !aim && !m_bUpset)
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
		// (only with the wing well clear of its stall: faster than that, the pull stalled it again and it tumbled)
		if (m_fPitchWant < m_fMinPitch && pitchTarget > m_fPitchWant && stallEase >= 1 && m_bStallProtection && m_Sim)
			pitchSlew = Math.Max(pitchSlew, m_fDiveRecoverySlew * Math.Clamp((m_fStallMargin - 3) / 5, 0, 1));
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
		// AIM sets the wanted pitch itself (the climb loop's lowest pitch and its dive pull-out would hold the dive shallow)
		if (aim)
			AimPitch(owner, pos, vel, pitch, timeSlice);
		else
			m_fPitchWant = Slew(m_fPitchWant, pitchTarget, pitchSlew * timeSlice);
		if (stallEase < 1)
			m_fPitchWant = Math.Min(m_fPitchWant, maxPitch);

		// gains for this speed (the elevator's power grows with the square of the speed)
		// (airspeed, as the flight model's surfaces feel it: the ground speed plus the wind)
		// (equivalent airspeed with m_bAirspeedSpeeds: the surfaces' power follows the dynamic pressure)
		float airKmh = kmh;
		if (m_Sim)
			airKmh = (vel + m_Sim.GetWindVector()).Length() * 3.6;
		airKmh *= EasFactor();
		float gainScale = PitchGainScale(airKmh);
		float pitchGain = m_fPitchGain * gainScale;
		float pitchDamping = m_fPitchDamping * gainScale;
		float elevatorBoost = 0;
		// push limit, and stall recovery: past the main wing's stall the nose goes down whatever the attitude says
		float pushLimit = m_fMaxPush;
		// once stalled, recovered only 1 deg inside the stall again (with the stall lag's separation counted), so the
		// pull does not come back while the flow is still coming back
		// (just taken over, a new owner or freshly engaged: the latch is not known here, so inside the 1 deg band it
		// counts as on; the previous owner's recovery is not cut short by a handover)
		// (no new local here: this function is at Enforce's limit of 64)
		bool stalled = !flare && m_bStallProtection && m_Sim && (m_fStallMargin < 0 || ((m_bStallLatched || m_bMarginFresh) && m_fStallMargin < 1));
		m_bStallLatched = stalled;
		if (stalled)
		{
			float past = Math.Max(-m_fStallMargin, 0);
			pushLimit = m_fMaxPush + (Math.Max(m_fStallRecoveryPush, m_fMaxPush) - m_fMaxPush) * Math.Clamp(past / 3, 0, 1);
			elevatorBoost = -past * m_fStallRecoveryGain;
		}
		// pull limit near the stall: inside the warning margin the pull fades to m_fStallPullFloor at the stall. The
		// attitude and climb loops asked for full pull while the nose was low after an upset, and at 400 km/h that
		// threw the wing to 50 degrees angle of attack in a second (deep stall, then a spin)
		float pullLimit = 1;
		if (!flare && m_bStallProtection && m_Sim && m_fStallPullFloor < 1)
		{
			float warnMargin = Math.Max(m_Sim.GetStallWarnMargin(), 0.5);
			pullLimit = m_fStallPullFloor + (1 - m_fStallPullFloor) * Math.Clamp(m_fStallMargin / warnMargin, 0, 1);
		}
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
		if (m_bUpset && !stalled)
		{
			m_fPitchWant = pitch;	// no attitude demand while it rolls level
			m_fClimbWant = Math.Clamp(vs, -MaxDescent(), m_fMaxClimb);
		}
		float pitchErr = m_fPitchWant - pitch;
		// stick smoothing: a first-order lag on what the attitude asks for, so the surfaces move like a pilot's hands,
		// not a switch; held within the stick's travel. The rate damping goes on after it, undelayed: smoothed with the
		// rest it came a quarter of a swing late and the pitch rocked about a degree either way once a second. The
		// rates are smooth themselves.
		float k = 1;
		if (m_fStickSmoothing > 0)
			k = Math.Clamp(timeSlice / m_fStickSmoothing, 0, 1);
		m_fElevatorHand += (pitchErr * pitchGain + 0.05 + m_fElevatorTrim + elevatorBoost - m_fElevatorHand) * k;
		m_fElevatorHand = Math.Clamp(m_fElevatorHand, -pushLimit, pullLimit);
		float rollScale = 1;
		if (m_fRollGainRefSpeed > 0)
		{
			float rr = m_fRollGainRefSpeed / Math.Max(airKmh, 50);
			rollScale = Math.Clamp(rr * rr, m_fGainMinScale, 1);
		}
		UpdateAileronTrim(m_fWantBank - roll, rollScale, !flare && !tawsHasStick && !stalled && !m_bUpset, timeSlice);
		m_fAileronHand += ((m_fWantBank - roll) * m_fRollGain * rollScale + m_fAileronTrim - m_fAileronHand) * k;
		m_fAileronHand = Math.Clamp(m_fAileronHand, -m_fMaxAileron, m_fMaxAileron);
		float elevCmd = m_fElevatorHand - m_fPitchRate * pitchDamping;
		// elevator trim: not wound further into a stop the stick is already at, nor during a stall recovery
		bool atPull = elevCmd >= pullLimit || m_fElevatorHand >= pullLimit;
		bool atPush = elevCmd <= -pushLimit || m_fElevatorHand <= -pushLimit;
		if (!flare && !tawsHasStick && !stalled && !((atPull && pitchErr > 0) || (atPush && pitchErr < 0)))
			m_fElevatorTrim = Math.Clamp(m_fElevatorTrim + pitchErr * m_fElevatorTrimRate * gainScale * timeSlice, -Math.Max(0.4, m_fMaxPush - 0.2), 1);
		m_fElevator = Math.Clamp(elevCmd, -pushLimit, pullLimit);
		// stalled: never a pull, whatever trim the stick holds (the trim learnt in the climb could outweigh the
		// recovery push); ailerons neutral (rolling a stalled wing drops it further and starts a spin), wings level after
		if (stalled)
		{
			m_fElevator = Math.Min(m_fElevator, 0);
			m_fAileronHand = 0;
		}
		m_fAileron = Math.Clamp(m_fAileronHand - m_fRollRate * m_fRollDamping * rollScale, -m_fMaxAileron, m_fMaxAileron);
		if (stalled)
			m_fAileron = 0;

		// speed -> throttle, with a slow trim term and the power a climb needs, moved at m_fThrottleSlew
		float spdErr = wantKmh - FlownKmh(vel, kmh);
		// the power sets the total energy: height still to gain counts as speed still to gain (the speed a dive
		// back up to the wanted height would cost). Without it, the speed a sinking aircraft picks up cut the power
		// to idle and it sank further. Not on the glide path, where the landing manages its own speed.
		float powerErr = spdErr;
		if (!(landing && m_bGlideCaptured))
		{
			float v = FlownKmh(vel, kmh) / 3.6;
			// height within the altitude deadband does not count: holding a few metres off would trim the speed off
			float heightErr = m_fWantAltitude - pos[1];
			float outside = Math.Max(Math.AbsFloat(heightErr) - Math.Max(m_fAltitudeDeadband, 1), 0);
			if (heightErr < 0)
				outside = -outside;
			float lowE = Math.Clamp(outside, -ENERGY_HEIGHT_MAX, ENERGY_HEIGHT_MAX);
			// v is an equivalent airspeed with m_bAirspeedSpeeds: the height term scales with density as v^2 does
			// (one expression: this function is at Enforce's 64 local variable limit)
			powerErr = spdErr + (Math.Sqrt(Math.Max(v * v + 2 * 9.81 * lowE * EasFactor() * EasFactor(), 1)) - v) * 3.6;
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
		if (spdErr > 25 || (landing && m_eLandPhase == R3D_ELandPhase.GOAROUND) || takeoff)
			throttleTarget = 1;
		throttleTarget = Math.Min(throttleTarget, 1);
		if (flare && (m_bFlareIdle || m_fFlareFrac <= m_fFlareIdleFrac))
			throttleTarget = 0;	// power to idle in the flare
		m_fThrottle = Slew(m_fThrottle, throttleTarget, m_fThrottleSlew * timeSlice);

		// crosswind: just before the wheels touch, the nose onto the runway heading (m_fDecrabHeight, per aircraft)
		float rudder = 0;
		if (flare && m_fDecrabHeight > 0 && m_fWheelAGL < m_fDecrabHeight)
		{
			float rh = m_fRwyHeading * Math.DEG2RAD;
			vector rwyLocal = owner.VectorToLocal(Vector(Math.Sin(rh), 0, Math.Cos(rh)));
			float noseOff = Math.Atan2(rwyLocal[0], rwyLocal[2]) * Math.RAD2DEG;	// runway right of the nose: positive
			rudder = Math.Clamp(noseOff * m_fDecrabGain - m_fTurnRate * m_fYawDamping, -1, 1) * m_iYawRightSign;
		}
		// AIM dive: the nose along the flight path (rudder against the sideslip), and the speed brakes for the speed
		// (not while the TAWS fly-up or the stall protection has it: both want the energy the brakes would take)
		bool aimDive = m_eMode == R3D_EAutopilotMode.AIM && !IsAimPullingOut() && !tawsHasStick && stallEase >= 1;
		// (the ground path: the crab a crosswind gives is taken out as well, so the nose points where the dive goes)
		if (aimDive && m_fAimRudderGain > 0 && !flare)
		{
			vector velL = owner.VectorToLocal(vel);
			if (velL[2] > 20)
			{
				m_fAimSlip = Math.Atan2(velL[0], velL[2]) * Math.RAD2DEG;	// flight path right of the nose: positive
				m_fAimRudderTrim = Math.Clamp(m_fAimRudderTrim + m_fAimSlip * m_fAimRudderGain * 0.5 * timeSlice, -0.6, 0.6);
				rudder = Math.Clamp(m_fAimRudderTrim + m_fAimSlip * m_fAimRudderGain - m_fTurnRate * m_fYawDamping, -1, 1) * m_iYawRightSign;
			}
		}
		else
			m_fAimRudderTrim = 0;
		UpdateAimBrakes(aimDive, kmh, wantKmh, timeSlice);
		PitchProbe(owner, ph, landing, timeSlice);
		m_Input.SetPilotControls(m_fAileron * m_iRollRightSign, m_fElevator * m_iPullSign, rudder);
		m_Input.SetPilotThrust(m_fThrottle);
		m_Input.SetPilotSteer(0);
	}

	//! Speed brakes in the AIM dive: out in proportion to the speed over the wanted. In (-1) at the pull-out, the
	//! fly-up, out of AIM, on the ground and when the autopilot stops flying; the lever then back to 0 after 5 s (so it
	//! does not count as input on the ground). Nothing is commanded while it never had them out.
	protected void UpdateAimBrakes(bool aimDive, float kmh, float wantKmh, float timeSlice)
	{
		float now = GetOwner().GetWorld().GetWorldTime() / 1000.0;
		if (aimDive && m_bAimSpeedBrakes)
		{
			float want = Math.Clamp((kmh - wantKmh - 5) / 40, 0, 1);
			m_fAimBrake = Slew(m_fAimBrake, want, timeSlice);
			if (m_fAimBrake > 0.02)
			{
				m_Input.SetPilotSpeedBrake(m_fAimBrake);
				m_bAimBrakeOut = true;
				m_fAimBrakeInAt = -1;
				return;
			}
		}
		else
			m_fAimBrake = 0;
		if (m_bAimBrakeOut)
		{
			m_bAimBrakeOut = false;
			m_fAimBrakeInAt = now;
			m_Input.SetPilotSpeedBrake(-1);
		}
		else if (m_fAimBrakeInAt >= 0 && (now - m_fAimBrakeInAt > 5 || now < m_fAimBrakeInAt))
		{
			m_fAimBrakeInAt = -1;
			if (!m_Input.IsControlActive())
				m_Input.SetPilotSpeedBrake(0);
		}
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
		wantKmh = (m_fApproachSpeed + m_fApproachExtra) * WeightFactor() + GustSpeedAdd();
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
			wantKmh = (m_fApproachSpeed + m_fApproachExtra) * WeightFactor() + GustSpeedAdd();
			// the landing flaps stay out until it climbs (raised at the pull-up they took the lift the climb needed, and
			// a heavy aircraft sank through the stall margin); then half flaps for the climb-out
			// and only with lift to spare: height alone does not say the wing can lose the flaps' lift
			bool liftToSpare = !m_Sim || m_Sim.GetStallMargin() > 3;
			if ((vel[1] > 2 || m_fWheelAGL > 60) && liftToSpare)
				m_Input.SetPilotFlaps(Math.Min(0.5, m_fLandingFlaps), true);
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
						Rpc(RpcAsk_AbortLanding, m_iLandingSeqSeen);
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
			// (in turbulence only a low margin that lasts, or a stalled wing: a gust's short dip is no reason to go around)
			else if (m_bGlideCaptured && !m_bInFlare && s > -4000 && m_Sim && m_Sim.GetStallMargin() < 1.5 && (ApproachGust() < 1 || !m_bStallProtection || m_fStallLowFor > 0.5 || m_Sim.GetWingStallMargin() <= 0))
				reason = string.Format("unstable approach: stall margin %1 deg at %2 km/h", Math.Round(m_Sim.GetStallMargin() * 10) / 10, Math.Round(kmh));
			// stabilised approach, the last 150 m down: not well over the approach speed, not sinking much faster than
			// the glide path, not well above it (a transport started high dived onto it at 9 m/s and 240 km/h, 33 km/h fast,
			// and touched down short and hard: nothing called it off while the stop still fitted the runway). Held 1 s,
			// so one gust does not call it off
			else if (UnstableFor(StableReason(s, pos, vel, groundSpeed * tanG), timeSlice) > 1)
				reason = m_sUnstable;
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
		if (!m_bInFlare || !m_bFlareKeepSpeed)
			m_fMarginSpeed = Slew(m_fMarginSpeed, Math.Min(marginShort * 15, 60), 5 * timeSlice);
		wantKmh = m_fApproachSpeed * WeightFactor() + m_fMarginSpeed + GustSpeedAdd();
		// a big stall-margin allowance flies the whole approach fast and lands long: say what asks for it, once a landing
		if (m_fMarginSpeed > 20 && !m_bMarginLogged && m_Sim)
		{
			m_bMarginLogged = true;
			Print(string.Format("R3D_AutopilotComponent: approach %1 km/h faster for the stall margin (%2 deg, wanted %3; wing %4 deg)", Math.Round(m_fMarginSpeed), Math.Round(m_Sim.GetStallMargin() * 10) / 10, m_fApproachMargin, Math.Round(m_Sim.GetWingStallMargin() * 10) / 10), LogLevel.NORMAL);
		}
		float pathClimb = -groundSpeed * tanG;
		// the last 300 m down it may not dive onto the glide path from above faster than a stabilised approach sinks
		// (from 300 m: the full descent rate; by 150 m: StableSink), so a high start goes around instead of diving fast
		float maxDescent = MaxDescent();
		if (m_fWheelAGL < 300)
			maxDescent = Math.Min(maxDescent, StableSink(-pathClimb) + (maxDescent - StableSink(-pathClimb)) * Math.Clamp((m_fWheelAGL - 150) / 150, 0, 1));
		glideClimb = Math.Clamp(pathClimb + (m_fGlideAlt - pos[1]) * 0.15, -maxDescent, 3);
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
			// runway getting tight (a heavy or fast aircraft floating): put it on firmly instead of floating, up to 1 m/s more.
			// The stop is predicted again each step here: below the decision height it was no longer, so a float down a
			// short runway (632 m at Chernarus NE) went on with the stop worked out on short final, and the aircraft
			// rolled off the end. Floating 100 m past the aim point with the stop past the runway's end, less half the stop
			// margin, the power comes off too
			m_fPredictedStop = PredictStop(s, groundSpeed);
			// (the firmer touchdown only once past the aim point: before it the fresh prediction is still the float to come)
			float tight = 0;
			if (s > LandingAimPoint())
				tight = Math.Clamp((m_fPredictedStop - (m_fRwyLength - m_fStopMargin - 200)) / 200, 0, 1);
			if (m_fPredictedStop > m_fRwyLength - 0.5 * m_fStopMargin && s > LandingAimPoint() + 100 && !m_bFlareIdle)
			{
				m_bFlareIdle = true;
				Print(string.Format("R3D_AutopilotComponent: flare: power off, the stop would need %1 m of the %2 m runway", Math.Round(m_fPredictedStop), Math.Round(m_fRwyLength)), LogLevel.NORMAL);
			}
			float tdSink = TouchdownSink() + tight;
			glideClimb = -(tdSink + (-pathClimb - tdSink) * frac);
			// with the speed kept, a gust that stops the sink above the height where the power comes off would leave it
			// flying on down the runway under power: idle for the rest of the flare once it hangs there, or is long
			if (m_bFlareKeepSpeed && !m_bFlareIdle && ((frac < 0.5 && vel[1] > glideClimb + FLARE_HANG) || s > LandingAimPoint() + FLARE_LONG))
			{
				m_bFlareIdle = true;
				Print(string.Format("R3D_AutopilotComponent: flare: power off early, wheels %1 m up, climb %2 m/s (wanted %3), %4 m past the threshold", Math.Round(m_fWheelAGL * 10) / 10, Math.Round(vel[1] * 10) / 10, Math.Round(glideClimb * 10) / 10, Math.Round(s)), LogLevel.NORMAL);
			}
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
		m_Input.SetPilotFlaps(flap, true);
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
				m_Input.SetPilotFlaps(0, true);
			}
			m_Input.SetPilotControls(0, 0, 0);
			m_Input.SetPilotThrust(0);
			m_Input.SetPilotSteer(0);
			m_Input.SetPilotBrakes(1, true);
			if (IsAuthority())
			{
				if (!StartQueuedTaxi())
					Disengage();
			}
			else if (MayReport(m_bStopSent))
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
		m_fElevatorHand = Math.Clamp(m_fElevator + m_fPitchRate * m_fPitchDamping, -m_fMaxPush, 1);	// flight takes the damping off again
		m_fAileronHand = Math.Clamp(m_fAileron + m_fRollRate * m_fRollDamping, -m_fMaxAileron, m_fMaxAileron);
		m_fAileronTrim = 0;	// on the wheels: learnt afresh if it flies again

		// steer at a point on the centreline ahead
		vector dir, right;
		RunwayAxes(dir, right);
		vector aim = m_vRwyThreshold + dir * (s + Math.Max(60, kmh / 3.6 * 3));
		aim[1] = owner.GetOrigin()[1];	// level with the aircraft: only the direction along the ground counts
		vector aimLocal = owner.CoordToLocal(aim);
		float e = Math.Atan2(aimLocal[0], aimLocal[2]) * Math.RAD2DEG;
		// a steady pull to one side (it settles leaning on one main leg, so that side brakes harder: 14 to 42 m off the
		// centreline at 59 t): the steering learns it, instead of waiting for the error to grow
		if (t < 0.1)
			m_fRolloutSteerTrim = 0;
		m_fRolloutSteerTrim = Math.Clamp(m_fRolloutSteerTrim + e * m_fRolloutSteerLearn * timeSlice, -0.4, 0.4);
		// full nose wheel up to 60 km/h, less and less to a quarter at 200
		float steerLim = Math.Clamp(1 - (kmh - 60) / 140 * 0.75, 0.25, 1);
		float steer = Math.Clamp(e * 0.05 + m_fRolloutSteerTrim - m_fTurnRate * m_fRolloutSteerDamping, -steerLim, steerLim) * m_iYawRightSign;
		float rudder = Math.Clamp(e * m_fRolloutRudderGain + m_fRolloutSteerTrim * 2 - m_fTurnRate * m_fYawDamping, -1, 1) * m_iYawRightSign;

		// idle on touchdown, reverse once the nose is down, idle again when slow; brakes after the nose is down
		float throttleTarget = 0;
		float brake = 0;
		if (t > ReverseDelay() || pitch < 1.5)
		{
			// short runway: flaps up, so the weight goes onto the tyres for braking and steering (with full flap they
			// carried most of a transport for the first 350 m)
			if (IsAssaultLanding())
				m_Input.SetPilotFlaps(0, true);
			if (kmh > 50)
				throttleTarget = -1;
			brake = 0.5;
			// full brakes when slow, or when the stop would not fit in the runway left
			// (assault landing: full brakes at once)
			// early enough to leave room for the turn at the runway's end (RunwayEndTurnIfMissed)
			float keep = m_fStopMargin * 0.5;
			if (m_fGroundTurnRadius > 0)
				keep = Math.Max(keep, m_fGroundTurnRadius + 120);
			if (IsAssaultLanding() || kmh < m_fBrakeSpeed || PredictStop(s, kmh / 3.6) > m_fRwyLength - keep)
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

	//------------------------------------------------------------------------------------------------
	// Taxi

	//! Taxi: pure pursuit of a point ahead on the path with the nose wheel, throttle and brakes holding the taxi speed
	//! (slower into turns and toward the end), and a stop on the last point
	protected void TaxiFrame(IEntity owner, vector pos, float kmh, float roll, float timeSlice)
	{
		if (m_iTaxiSeqSeen != m_iTaxiSeq)
			StartTaxiLocal();
		int count = m_aTaxiPath.Count();
		if (count == 0)
			return;
		vector here = pos;
		here[1] = 0;

		// the segment being driven: from the previous point (or where the taxi began) to the next; passed its end, on
		// to the next one
		vector a, b;
		float t;
		while (true)
		{
			a = TaxiPoint(m_iTaxiSeg - 1);
			b = TaxiPoint(m_iTaxiSeg);
			t = SegmentParam(here, a, b);
			if (m_iTaxiSeg >= count - 1)
				break;
			// a hairpin counts as passed on reaching it: the aim point beyond it already lies back the other way, so the
			// aircraft turned round short of the corner's line and circled there for good
			if (t < 1 && (vector.DistanceXZ(here, b) > HAIRPIN_REACH || CornerAngle(m_iTaxiSeg) < 120))
				break;
			m_iTaxiSeg++;
		}
		vector onPath = a + (b - a) * Math.Clamp(t, 0, 1);
		// metres still to go: the rest of this segment, then the ones after it
		float remaining = vector.DistanceXZ(onPath, b);
		for (int i = m_iTaxiSeg + 1; i < count; i++)
			remaining += vector.DistanceXZ(TaxiPoint(i - 1), TaxiPoint(i));
		bool last = m_iTaxiSeg >= count - 1;
		bool past = last && t >= 1;
		if (past)
			remaining = vector.DistanceXZ(here, b);	// past the last point: how far from it (the stop reports this)
		m_fTaxiRemaining = remaining;

		// at the end (or past it): brakes, then hold with the parking brake and hand back
		if (m_bTaxiDone || remaining < m_fTaxiStopRadius || past)
		{
			m_Input.SetPilotControls(0, 0, 0);
			m_Input.SetPilotThrust(0);
			m_fThrottle = 0;
			if (kmh > 1)
			{
				m_Input.SetPilotBrakes(1, false);
				return;
			}
			m_bTaxiDone = true;
			m_Input.SetPilotSteer(0);
			m_Input.SetPilotBrakes(1, true);
			if (IsAuthority())
			{
				if (!IsAtEndOf(R3D_EAutopilotMode.TAXI, here))
				{
					// stopped past the end, far beside it: no takeoff from there
					Print("R3D_AutopilotComponent: TAXI ended away from its place", LogLevel.WARNING);
					m_NextTakeoffRunway = null;
					m_NextTaxiAirfield = null;
				}
				if (!StartQueuedTakeoff())
					Disengage();
			}
			else if (MayReport(m_bTaxiDoneSent))
			{
				m_bTaxiDoneSent = true;
				Rpc(RpcAsk_TaxiDone, m_iTaxiSeqSeen);
			}
			return;
		}

		// engines still starting: wait on the parking brake with the power off
		if (!EnginesReady(owner.GetWorld().GetWorldTime() / 1000.0))
		{
			m_fThrottle = 0;
			m_fTaxiThrottleTrim = m_fTaxiThrottleStart;
			m_Input.SetPilotControls(0, 0, 0);
			m_Input.SetPilotThrust(0);
			m_Input.SetPilotSteer(0);
			m_Input.SetPilotBrakes(1, true);
			return;
		}

		// look-ahead point: further ahead the faster it goes, along the path (around the corners), never past its end
		float speed = kmh / 3.6;
		// at least a good part of the turning circle: a large aircraft that starts turning at the corner swings wide of it
		float look = Math.Clamp(speed * 2.5, Math.Clamp(m_fGroundTurnRadius * 0.6, 8, 14), 20);
		vector aim = PathAhead(onPath, look);
		// level with the aircraft: the path's points have height 0, which on high ground (Chernarus NW Airfield, 340 m) lies
		// behind the nose of an aircraft standing a degree or two nose up or down, and it held full steering lock
		aim[1] = owner.GetOrigin()[1];
		vector aimLocal = owner.CoordToLocal(aim);
		float alpha = Math.Atan2(aimLocal[0], aimLocal[2]);	// right of the nose: positive
		float dist = Math.Max(Math.Sqrt(aimLocal[0] * aimLocal[0] + aimLocal[2] * aimLocal[2]), 1);
		// a circle through the aim point (pure pursuit), turned into a nose wheel angle for the wheelbase
		float curvature = 2 * Math.Sin(alpha) / dist;
		float wheelAngle = Math.Atan2(curvature * m_fWheelbase, 1) * Math.RAD2DEG;
		if (aimLocal[2] < 0)
		{
			// aim behind: full lock toward it
			wheelAngle = 90;
			if (aimLocal[0] < 0)
				wheelAngle = -90;
		}
		if (m_iTaxiTurnSide != 0)
		{
			// turning round to a chosen side, until the aim point has come round to the front on that side
			if (aimLocal[2] > 0 && aimLocal[0] * m_iTaxiTurnSide >= 0)
				m_iTaxiTurnSide = 0;
			else
				wheelAngle = 90 * m_iTaxiTurnSide;
		}
		float joinCurve;
		bool joining = m_bTaxiTurnedRound && JoinSecondLeg(owner, here, joinCurve);
		if (joining)
			wheelAngle = Math.Atan2(joinCurve * m_fWheelbase, 1) * Math.RAD2DEG;
		float maxAngle = 45;
		if (m_Controller && m_Controller.m_fMaxSteerAngle > 1)
			maxAngle = m_Controller.m_fMaxSteerAngle;
		float steer = Math.Clamp(wheelAngle / maxAngle, -1, 1);

		// speed: taxi speed on the straight, the turn speed into a corner, and slowing to stop on the last point
		// (scaled with the turn: a gentle bend at taxi speed, only a sharp corner at the turn speed)
		float want = Math.Min(m_fSpeed, TurnSpeed(Math.AbsFloat(alpha) * Math.RAD2DEG * 2));
		if (joining)
			want = Math.Min(want, TurnSpeed(90));
		if (!last)
		{
			// no faster than it can still brake to each corner ahead's speed in the path distance left to it (a taxi
			// taken over from a rollout at 35 km/h just before a turnoff cut its corner onto the grass); corners up to
			// 80 m ahead, past short segments too
			float toCorner = vector.DistanceXZ(onPath, b);
			for (int ci = m_iTaxiSeg; ci < m_aTaxiPath.Count() - 1 && toCorner < 80; ci++)
			{
				float cornerMs = TurnSpeed(CornerAngle(ci)) / 3.6;
				want = Math.Min(want, Math.Sqrt(cornerMs * cornerMs + 2 * TAXI_DECEL * Math.Max(toCorner - 10, 0)) * 3.6);
				toCorner += vector.DistanceXZ(TaxiPoint(ci), TaxiPoint(ci + 1));
			}
		}
		want = Math.Min(want, Math.Max(Math.Sqrt(2 * 0.6 * Math.Max(remaining - m_fTaxiStopRadius * 0.5, 0)) * 3.6, 3));
		m_fTaxiWantKmh = want;

		float err = want - kmh;
		float throttle = 0;
		float brake = 0;
		if (err > -2)
		{
			m_fTaxiThrottleTrim = Math.Clamp(m_fTaxiThrottleTrim + err * 0.01 * timeSlice, 0, m_fTaxiMaxThrottle);
			throttle = Math.Clamp(m_fTaxiThrottleTrim + err * 0.04, 0, m_fTaxiMaxThrottle);
		}
		else
			brake = Math.Clamp((-err - 2) * 0.12, 0.1, 0.9);	// firmer: a rollout handed over at 30 km/h close to a turnoff still cut its corner
		m_fThrottle = Slew(m_fThrottle, throttle, timeSlice);

		float aileron = Math.Clamp(-roll * m_fRollGain, -m_fMaxAileron, m_fMaxAileron);
		m_Input.SetPilotControls(aileron * m_iRollRightSign, 0, steer * m_iYawRightSign);
		m_Input.SetPilotThrust(m_fThrottle);
		m_Input.SetPilotSteer(steer * m_iYawRightSign);
		m_Input.SetPilotBrakes(brake, false);
		m_Input.SetPilotFlaps(0, true);
	}

	//! TAXI path point i; -1 is where the taxi began
	protected vector TaxiPoint(int i)
	{
		if (i < 0)
			return m_vTaxiFrom;
		vector p = m_aTaxiPath[Math.Min(i, m_aTaxiPath.Count() - 1)];
		p[1] = 0;
		return p;
	}

	//! Where p lies along a -> b: 0 at a, 1 at b
	protected static float SegmentParam(vector p, vector a, vector b)
	{
		vector ab = b - a;
		ab[1] = 0;
		float len2 = ab[0] * ab[0] + ab[2] * ab[2];
		if (len2 < 0.01)
			return 1;
		vector ap = p - a;
		return (ap[0] * ab[0] + ap[2] * ab[2]) / len2;
	}

	//! Speed for a turn of this many degrees: taxi speed up to 25, the turn speed from 90
	protected float TurnSpeed(float turnDeg)
	{
		float k = Math.Clamp((turnDeg - 25) / 65, 0, 1);
		return m_fSpeed + (m_fTaxiTurnSpeed - m_fSpeed) * k;
	}

	//! The turn at the end of path segment i (into segment i + 1), degrees
	protected float CornerAngle(int i)
	{
		if (i + 1 >= m_aTaxiPath.Count())
			return 0;
		vector d1 = TaxiPoint(i) - TaxiPoint(i - 1);
		vector d2 = TaxiPoint(i + 1) - TaxiPoint(i);
		d1.Normalize();
		d2.Normalize();
		return Math.Acos(Math.Clamp(vector.Dot(d1, d2), -1, 1)) * Math.RAD2DEG;
	}

	//! The point look metres further along the path from onPath (on the current segment), at most its last point
	protected vector PathAhead(vector onPath, float look)
	{
		vector from = onPath;
		for (int i = m_iTaxiSeg; i < m_aTaxiPath.Count(); i++)
		{
			vector to = TaxiPoint(i);
			float d = vector.DistanceXZ(from, to);
			if (d >= look)
			{
				vector dir = to - from;
				dir[1] = 0;
				dir.Normalize();
				return from + dir * look;
			}
			look -= d;
			from = to;
		}
		// beyond the end: carry on along the last segment, so the nose stays on its line while it stops
		vector lastDir = TaxiPoint(m_aTaxiPath.Count() - 1) - TaxiPoint(m_aTaxiPath.Count() - 2);
		lastDir[1] = 0;
		lastDir.Normalize();
		return from + lastDir * Math.Max(look, 5);
	}

	//------------------------------------------------------------------------------------------------
	// Takeoff

	//! The takeoff flaps may come up: the wing has lift to spare, and the speed is there if the aircraft sets one
	protected bool TakeoffFlapsMayComeUp(float kmh)
	{
		if (m_fFlapsUpSpeed > 0 && kmh < m_fFlapsUpSpeed * WeightFactor())
			return false;
		return !m_Sim || m_Sim.GetWingStallMargin() > 3;
	}

	//------------------------------------------------------------------------------------------------
	//! Flaps of a takeoff or landing still out while something else is flown: take them up. An aircraft that sets
	//! m_fFlapsUpSpeed gains that speed first, even when a slower one is commanded, and never does it below m_fFlapsUpHeight
	//! or in a dive on a point. Returns the speed to fly, km/h
	protected float CleanUpFlaps(IEntity owner, vector pos, vector vel, float kmh, float wantKmh)
	{
		m_bFlapsWait = false;
		if (m_fFlapsUpSpeed <= 0)
		{
			if (m_bTakeoffFlapsOut && TakeoffFlapsMayComeUp(kmh))
			{
				m_Input.SetPilotFlaps(0, true);
				m_bTakeoffFlapsOut = false;
			}
			return wantKmh;
		}
		if (!m_Input.AreFlapsClaimed())
			return wantKmh;
		float wheelAGL = pos[1] - Math.Max(owner.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
		m_bFlapsWait = m_eMode == R3D_EAutopilotMode.AIM || wheelAGL < m_fFlapsUpHeight;
		if (m_bFlapsWait)
		{
			m_Input.PauseFlapsUp();
			return wantKmh;
		}
		if (TakeoffFlapsMayComeUp(FlownKmh(vel, kmh)))
			m_Input.SetPilotFlaps(0, true);
		return Math.Max(wantKmh, m_fFlapsUpSpeed * WeightFactor() + 10);
	}

	//------------------------------------------------------------------------------------------------
	//! ORBIT: radius flown now, metres: wider while the aircraft is faster than commanded (it speeds up to take its
	//! flaps in), so that the turn stays within the bank limit
	protected float OrbitRadiusNow(vector vel)
	{
		if (m_fFlapsUpSpeed <= 0)
			return m_fOrbitRadius;
		vel[1] = 0;
		return Math.Max(m_fOrbitRadius, TurnRadius(vel.Length() * 3.6));
	}

	//------------------------------------------------------------------------------------------------
	//! TAKEOFF climb-out: the takeoff flaps up at m_fFlapsUpHeight with lift to spare. Returns true if the climb-out has to
	//! end with them out: the speed for it is not reached (an engine lost). They come up later, when it is
	protected bool ClimbOutFlaps(vector vel, float kmh, float phaseTime)
	{
		m_bFlapsWait = false;
		bool may = m_fWheelAGL > m_fFlapsUpHeight && TakeoffFlapsMayComeUp(FlownKmh(vel, kmh));
		if (m_fFlapsUpSpeed <= 0)
		{
			if (may)
			{
				m_Input.SetPilotFlaps(0, true);
				m_bTakeoffFlapsUp = true;
				m_bTakeoffFlapsOut = false;
			}
			return false;
		}
		if (may && m_Input.AreFlapsClaimed())
			m_Input.SetPilotFlaps(0, true);
		// clean once they are really in, not once they are told to; flaps the pilot set meanwhile stay the pilot's, and
		// only have to wait for the same speed
		m_bTakeoffFlapsUp = !m_Input.AreFlapsClaimed() && (may || !m_Input.AreFlapsOut());
		if (m_bTakeoffFlapsUp || m_Input.IsFlapLeverUp() || phaseTime < FLAPS_UP_WAIT)
			return false;
		if (m_fWheelAGL > m_fGearUpHeight)
			RetractGear();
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

	//------------------------------------------------------------------------------------------------
	//! Takeoff: run-up, roll, rotation and the rejected takeoff fly the frame here (returns true); the climb-out is
	//! flown by the normal flight code toward the runway heading at full power (returns false), with gear and flaps
	//! raised here and HOLD once at the clear height
	protected bool UpdateTakeoff(IEntity owner, vector pos, vector vel, float kmh, float pitch, float roll, float now, float timeSlice)
	{
		if (m_iTakeoffSeqSeen != m_iTakeoffSeq)
			StartTakeoffLocal();
		vector dir, right;
		RunwayAxes(dir, right);
		vector rel = pos - m_vRwyThreshold;
		rel[1] = 0;
		float s = vector.Dot(rel, dir);
		float x = vector.Dot(rel, right);
		m_fAlongRunway = s;
		m_fOffCentreline = x;
		m_fWheelAGL = pos[1] - Math.Max(owner.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
		float vr = m_fRotateSpeed * WeightFactor();
		float phaseTime = now - m_fTakeoffPhaseAt;

		if (m_eTakeoffPhase == R3D_ETakeoffPhase.CLIMB)
		{
			// positive climb and clear of the runway: gear up; high enough with lift to spare: flaps up
			if (vel[1] > 1.5 && m_fWheelAGL > m_fGearUpHeight)
				RetractGear();
			// (the wing's own margin: the tailplane's, with the elevator held over, is no measure of lift to spare
			// and kept the flaps out for the whole flight)
			bool slow = ClimbOutFlaps(vel, kmh, phaseTime);
			// done at the clear height, clean: gear and flaps up (it holds the height meanwhile, gaining speed)
			bool clean = (m_bTakeoffFlapsUp || slow) && m_Controller && !m_Controller.IsGearDeployed();
			if (clean && (slow || m_fWheelAGL > m_fTakeoffClearHeight * 0.9 || pos[1] > m_fAltitude - 10))
			{
				if (IsAuthority())
					TakeoffDone(false);
				else if (MayReport(m_bTakeoffDoneSent))
				{
					m_bTakeoffDoneSent = true;
					Rpc(RpcAsk_TakeoffDone, m_iTakeoffSeqSeen, false);
				}
			}
			if (m_bInitialClimb && m_fWheelAGL > m_fInitialClimbHeight)
			{
				// high enough: the flight code takes over from the attitude and climb of the moment
				m_bInitialClimb = false;
				m_fPitchWant = pitch;
				m_fPitchTrim = pitch;
				m_fClimbWant = vel[1];
				m_fWantBank = roll;
				m_fElevatorHand = Math.Clamp(m_fElevator + m_fPitchRate * m_fPitchDamping, -m_fMaxPush, 1);
				m_fAileronHand = Math.Clamp(m_fAileron + m_fRollRate * m_fRollDamping, -m_fMaxAileron, m_fMaxAileron);
				// the pull the climb needs, learnt here: the flight code's trim starts from it (its hand settles on
				// trim + 0.05 at no pitch error)
				m_fElevatorTrim = Math.Clamp(m_fInitialClimbTrim - 0.05, -0.4, 1);
				m_fThrottle = 1;
			}
			if (!m_bInitialClimb)
				return false;
		}

		// the phase changes on the runway
		// line-up: lined up on the centreline, facing the takeoff direction and stopped: run-up
		vector aimDir = m_vRwyThreshold + dir * (Math.Max(s, 0) + 40) - pos;
		aimDir[1] = 0;
		float alignErr = Math.Acos(Math.Clamp(vector.Dot(aimDir.Normalized(), dir), -1, 1)) * Math.RAD2DEG;
		vector nose = owner.GetTransformAxis(2);
		nose[1] = 0;	// heading only: a sloping runway must not count as misaligned
		float hdgErr = Math.Acos(Math.Clamp(vector.Dot(nose.Normalized(), dir), -1, 1)) * Math.RAD2DEG;
		bool aligned = hdgErr < 4 && Math.AbsFloat(x) < 4;
		// the run-up (flaps, power) starts only once the engines have reached idle
		// (and the line-up's own 120 s only count from when the aircraft may move: m_fEngineStartTime per aircraft)
		bool enginesReady = true;
		if (m_eTakeoffPhase == R3D_ETakeoffPhase.LINEUP)
		{
			enginesReady = EnginesReady(now);
			if (!enginesReady)
			{
				m_fTakeoffPhaseAt = now;
				phaseTime = 0;
			}
		}
		bool lineupOver = phaseTime > LINEUP_TIME;
		if (m_eTakeoffPhase == R3D_ETakeoffPhase.LINEUP && (aligned || lineupOver) && kmh < 2 && enginesReady)
		{
			bool nearly = hdgErr < LINEUP_MAX_HEADING && Math.AbsFloat(x) < LINEUP_MAX_OFFSET;
			if (aligned || nearly)
			{
				SetTakeoffPhase(R3D_ETakeoffPhase.RUNUP, now);
				phaseTime = 0;	// the run-up starts now (the flaps go out in it)
			}
			else
			{
				Print(string.Format("R3D_AutopilotComponent: takeoff rejected, line-up not finished in %1 s (heading off %2 deg, %3 m off the centreline)", LINEUP_TIME, hdgErr, x), LogLevel.WARNING);
				SetTakeoffPhase(R3D_ETakeoffPhase.REJECTED, now);
				phaseTime = 0;
			}
		}
		switch (m_eTakeoffPhase)
		{
			case R3D_ETakeoffPhase.RUNUP:
			{
				// brakes off once the power is up (or at once if it creeps on the brakes)
				if (phaseTime >= m_fRunupTime || kmh > 3)
					SetTakeoffPhase(R3D_ETakeoffPhase.ROLL, now);
				break;
			}
			case R3D_ETakeoffPhase.ROLL:
			{
				if (FlownKmh(vel, kmh) >= vr)
				{
					SetTakeoffPhase(R3D_ETakeoffPhase.ROTATE, now);
					m_fPitchWant = pitch;
					m_fInitialClimbTrim = 0.35;	// a firm pull to start the nose up; the rest is learnt
				}
				// too slow for the runway left: stop
				else if (s > m_fRwyLength * m_fRejectShare && FlownKmh(vel, kmh) < vr * 0.8)
				{
					Print(string.Format("R3D_AutopilotComponent: takeoff rejected at %1 km/h, %2 m down the runway", kmh, s), LogLevel.WARNING);
					SetTakeoffPhase(R3D_ETakeoffPhase.REJECTED, now);
				}
				break;
			}
			case R3D_ETakeoffPhase.ROTATE:
			{
				// the wheels left the runway: the initial climb holds the climb attitude (a climb-rate target this close to
				// the stall made the nose hunt: up, back onto the runway, up again)
				if (m_fWheelAGL > 0.6 && vel[1] > 0.3)
				{
					SetTakeoffPhase(R3D_ETakeoffPhase.CLIMB, now);
					m_fLiftoffAlong = s;
					m_fLiftoffKmh = kmh;
					m_bInitialClimb = true;	// (the rotation's learnt pull carries on into the climb)
				}
				break;
			}
		}

		// steer at a point on the centreline ahead
		vector aim = m_vRwyThreshold + dir * (s + Math.Max(60, kmh / 3.6 * 3));
		aim[1] = owner.GetOrigin()[1];	// level with the aircraft: only the direction along the ground counts
		vector aimLocal = owner.CoordToLocal(aim);
		float e = Math.Atan2(aimLocal[0], aimLocal[2]) * Math.RAD2DEG;
		float steerLim = 1;
		if (kmh > 60)
			steerLim = 0.25;
		float steer = Math.Clamp(e * 0.05, -steerLim, steerLim) * m_iYawRightSign;
		float rudder = Math.Clamp(e * 0.08, -1, 1) * m_iYawRightSign;

		float throttleTarget = 1;
		float brake = 0;
		bool parking = false;
		float elevator = 0;
		bool directStick = false;	// the elevator straight on the stick, not through the smoothing
		switch (m_eTakeoffPhase)
		{
			case R3D_ETakeoffPhase.LINEUP:
			{
				// slowly toward a point on the centreline ahead in the takeoff direction (full lock while it is behind),
				// then stop once lined up
				throttleTarget = 0;
				if (!enginesReady)
				{
					// engines still starting: wait on the parking brake with the power off
					brake = 1;
					parking = true;
				}
				else if (aligned || lineupOver)
					brake = 1;	// lined up (or given up on it): stop, then the run-up
				else if (kmh < m_fTaxiTurnSpeed * 0.8)
					throttleTarget = Math.Min(m_fTaxiThrottleStart + 0.1, m_fTaxiMaxThrottle);
				else if (kmh > m_fTaxiTurnSpeed * 1.3)
					brake = 0.4;
				if (alignErr > 60 || hdgErr > 60)
				{
					vector aimLocalL = owner.CoordToLocal(m_vRwyThreshold + dir * (Math.Max(s, 0) + 40));
					float side = 1;
					if (aimLocalL[0] < 0)
						side = -1;
					steer = side * m_iYawRightSign;
					rudder = steer;
				}
				break;
			}
			case R3D_ETakeoffPhase.RUNUP:
			{
				brake = 1;
				m_Input.SetPilotFlaps(m_fTakeoffFlaps, true);
				m_bTakeoffFlapsOut = true;
				break;
			}
			case R3D_ETakeoffPhase.ROLL:
			{
				m_Input.SetPilotFlaps(m_fTakeoffFlaps, true);	// (set in the run-up already; a short run-up may have missed it)
				break;
			}
			case R3D_ETakeoffPhase.ROTATE:
			{
				// full pull until the nose is close to the rotation attitude, then hold it there
				// (the nose raised at a steady rate, straight on the stick: pulling to an attitude, with the slow elevator,
				// swung the nose 0 - 9 - 0 deg and the aircraft hopped off the runway and back)
				elevator = RotateElevator(m_fRotatePitch, pitch, timeSlice);
				directStick = true;
				break;
			}
			case R3D_ETakeoffPhase.CLIMB:
			{
				// initial climb: hold the climb attitude (a degree above the rotation; less near the stall), wings level,
				// full power, with a slow trim for what the stick alone leaves short
				float climbPitch = m_fInitialClimbPitch;
				if (m_Sim && m_Sim.GetStallMargin() < 1.5)
					climbPitch = m_fRotatePitch;
				elevator = RotateElevator(climbPitch, pitch, timeSlice);
				directStick = true;
				steer = 0;
				break;
			}
			case R3D_ETakeoffPhase.REJECTED:
			{
				throttleTarget = 0;
				if (kmh > 50)
					throttleTarget = -1;
				brake = 1;
				if (kmh < 2)
				{
					throttleTarget = 0;
					parking = true;
					m_Input.SetPilotFlaps(0, true);
					if (IsAuthority())
					{
						m_Input.SetPilotControls(0, 0, 0);
						m_Input.SetPilotThrust(0);
						m_Input.SetPilotSteer(0);
						m_Input.SetPilotBrakes(1, true);
						TakeoffDone(true);
						return true;
					}
					if (MayReport(m_bTakeoffDoneSent))
					{
						m_bTakeoffDoneSent = true;
						Rpc(RpcAsk_TakeoffDone, m_iTakeoffSeqSeen, true);
					}
				}
				break;
			}
		}

		// the pull of an uneven load is learnt from lift-off on, and carried on into the flight code
		if (m_eTakeoffPhase == R3D_ETakeoffPhase.CLIMB)
			UpdateAileronTrim(-roll, TRIM_CLIMB_RATE, m_fWheelAGL > 0.3, timeSlice);	// (not while settled back on the wheels)
		else
			m_fAileronTrim = 0;
		float aileron = Math.Clamp(-roll * m_fRollGain + m_fAileronTrim - m_fRollRate * m_fRollDamping, -m_fMaxAileron, m_fMaxAileron);
		float k = 1;
		if (m_fStickSmoothing > 0)
			k = Math.Clamp(timeSlice / m_fStickSmoothing, 0, 1);
		if (directStick)
			m_fElevator = elevator;
		else
			m_fElevator += (elevator - m_fElevator) * k;
		m_fAileron += (aileron - m_fAileron) * k;
		float spool = 0.5;
		if (m_eTakeoffPhase == R3D_ETakeoffPhase.REJECTED || m_eTakeoffPhase == R3D_ETakeoffPhase.LINEUP)
			spool = 2;
		m_fThrottle = Slew(m_fThrottle, throttleTarget, spool * timeSlice);

		m_Input.SetPilotControls(m_fAileron * m_iRollRightSign, m_fElevator * m_iPullSign, rudder);
		m_Input.SetPilotThrust(m_fThrottle);
		m_Input.SetPilotSteer(steer);
		m_Input.SetPilotBrakes(brake, parking);
		return true;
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
		float sigma = ADM_InternationalStandardAtmosphere.GetValue(m_Sim.GetAltitude(), ADM_ISAProperties.Density) / 1.225;
		return Math.Sqrt(Math.Max(sigma, 0.01));
	}

	protected bool m_bStallLatched;	// stall recovery on (released 1 deg inside the stall)
	[Attribute("35", desc: "Stabilised approach: km/h over the approach speed (with its stall-margin and gust allowances) that calls off the landing in the last 150 m down. 0: no check", category: "Landing")]
	protected float m_fFastApproach;

	//! Stabilised approach: the most a final may sink near the ground, m/s, for the glide path's own sink rate (pathSink):
	//! half again as much, and at least 2 m/s more
	protected float StableSink(float pathSink)
	{
		return Math.Max(pathSink * 1.5, pathSink + 2);
	}

	//! Airspeed for the approach checks, km/h (the ground speed plus the wind, as the flight model's surfaces feel it;
	//! equivalent airspeed with m_bAirspeedSpeeds, as the speeds it is checked against)
	protected float ApproachAirKmh(vector vel)
	{
		if (!m_Sim)
			return vel.Length() * 3.6 * EasFactor();
		return (vel + m_Sim.GetWindVector()).Length() * 3.6 * EasFactor();
	}
	protected float m_fUnstableFor;	// how long the approach has been unstable (StableReason), s
	protected string m_sUnstable;	// why, the last time it was

	//! Stabilised approach, the last 150 m down a captured glide path: why it is not ("" when it is)
	protected string StableReason(float s, vector pos, vector vel, float pathSink)
	{
		if (!m_bGlideCaptured || m_bInFlare || s < -4000 || m_fWheelAGL >= 150)
			return "";
		float want = m_fApproachSpeed * WeightFactor() + m_fMarginSpeed + GustSpeedAdd();
		float air = ApproachAirKmh(vel);
		if (m_fFastApproach > 0 && air > want + m_fFastApproach)
			return string.Format("unstable approach: %1 km/h, %2 over the approach speed", Math.Round(air), Math.Round(air - want));
		if (-vel[1] > StableSink(pathSink) + 1.5)
			return string.Format("unstable approach: sinking %1 m/s %2 m up", Math.Round(-vel[1] * 10) / 10, Math.Round(m_fWheelAGL));
		float high = pos[1] - m_fGlideAlt;
		if (high > Math.Max(25, (m_fGlideAlt - m_vRwyThreshold[1]) * 0.3))
			return string.Format("unstable approach: %1 m above the glide path", Math.Round(high));
		return "";
	}

	//! How long StableReason has said unstable without a break, s
	protected float UnstableFor(string reason, float timeSlice)
	{
		if (reason.IsEmpty())
		{
			m_fUnstableFor = 0;
			return 0;
		}
		m_sUnstable = reason;
		m_fUnstableFor += timeSlice;
		return m_fUnstableFor;
	}
	protected float m_fApproachGust;	// the vertical gust strength last seen 20 m or more above the ground, m/s

	//! The vertical gust strength on the approach, m/s: held through the last 20 m (the gusts fade out below 15 m), so the speed allowance
	//! and the go-around check stay put as the wheels come down
	protected float ApproachGust()
	{
		if (!m_Sim)
			return 0;
		if (m_fWheelAGL >= 20 || m_fWheelAGL < 0)
			m_fApproachGust = m_Sim.GetGustSigma();
		return m_fApproachGust;
	}
	protected float m_fStallMarginSmooth;	// the wing stall margin through 0.5 s, deg
	protected float m_fStallMarginAt = -1;	// when that was last updated, world s (-1: never)
	protected float m_fStallLowFor;
	protected bool m_bMarginFresh;	// this step's stall margin is the first after a break (engaged, or a new owner)	// how long the margin has been inside the warning margin, s

	//! Turbulence of 1 m/s or more: the extra speed a pilot carries on the approach, half the gust strength (a quarter of the gust peaks), km/h
	protected float GustSpeedAdd()
	{
		float sigma = ApproachGust();
		if (sigma < 1)
			return 0;	// light air: the approach as it was
		return Math.Clamp(sigma * 0.5 * 3.6, 0, 20);
	}

	//! Turbulence: the stall margin the protection acts on. A gust's angle-of-attack jab (up to twice the gust strength
	//! over the airspeed) dips the margin for a moment; that dip is let pass. The margin as it is: below 1 m/s of gusts,
	//! once the wing is past the stall (margin 0 or less), once it has stayed inside the warning margin for 0.5 s, and
	//! on the first step after a break (engaged, or a new owner)
	protected float GustFilteredMargin(float raw, float warn, vector vel, float now, float timeSlice)
	{
		bool fresh = m_fStallMarginAt < 0 || now - m_fStallMarginAt > 0.5;
		m_bMarginFresh = fresh;
		m_fStallMarginAt = now;
		if (raw < warn)
			m_fStallLowFor += timeSlice;
		else
			m_fStallLowFor = 0;
		if (fresh)
			m_fStallMarginSmooth = raw;
		else
			m_fStallMarginSmooth += (raw - m_fStallMarginSmooth) * Math.Clamp(timeSlice / 0.5, 0, 1);
		if (!m_Sim || raw <= 0 || m_fStallLowFor > 0.5)
			return raw;
		float sigma = m_Sim.GetGustSigma();
		if (sigma < 1)
			return raw;
		float air = (vel + m_Sim.GetWindVector()).Length();
		float jab = Math.Atan2(2 * sigma, Math.Max(air, 20)) * Math.RAD2DEG;
		return Math.Max(raw, Math.Min(m_fStallMarginSmooth, raw + jab));
	}

	// -r3dPitchProbe <s> (tests): pitch response measurement, see PitchProbe
	protected float m_fProbeAt = -2;	// world time to start, s (-2: not read yet, -1: none)
	protected float m_fProbeStart = -1;	// world time it started, s
	protected float m_fProbeElevator;	// the elevator then (held, plus the pulse)

	//! -r3dPitchProbe <s>: from that world time, the first moment flying level and clear of the ground (not landing),
	//! the elevator is held where it is for 8 s, with +0.1 for the first 0.5 s (a pulse); each step logs time, angle of
	//! attack, pitch rate, normal-force coefficient (body axis), elevator and speed (R3D PROBE lines),
	//! for fitting static margin and the short-period frequency and damping offline. Then the autopilot carries on
	protected void PitchProbe(IEntity owner, Physics ph, bool landing, float timeSlice)
	{
		if (m_fProbeAt == -2)
		{
			m_fProbeAt = -1;
			string v;
			if (R3D_TestSwitch.Get("r3dPitchProbe", v) && v.ToFloat() > 0)
				m_fProbeAt = v.ToFloat();
		}
		if (m_fProbeAt < 0 || !m_Sim || !ph)
			return;
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (m_fProbeStart < 0)
		{
			vector v0 = ph.GetVelocity();
			if (now < m_fProbeAt || landing || !m_bFlying || m_fWheelAGL < 150 || Math.AbsFloat(v0[1]) > 4 || Math.AbsFloat(owner.GetYawPitchRoll()[2]) > 5)
				return;
			m_fProbeStart = now;
			m_fProbeElevator = m_fElevator;
			Print(string.Format("R3D PROBE start: elevator %1, mass %2 kg", m_fElevator, ph.GetMass()), LogLevel.NORMAL);
		}
		float t = now - m_fProbeStart;
		// ends early when the autopilot has to act: landing, or near the stall
		if (t > 8 || landing || m_fStallMargin < 2)
		{
			Print("R3D PROBE end", LogLevel.NORMAL);
			m_fProbeAt = -1;
			return;
		}
		m_fElevator = m_fProbeElevator;
		if (t < 0.5)
			m_fElevator = m_fProbeElevator + 0.1;
		float area, chord;
		if (!m_Sim.GetMainWingRef(area, chord))
			return;
		vector flow = ph.GetVelocity() + m_Sim.GetWindVector();
		vector fl = owner.VectorToLocal(flow);
		float speed = flow.Length();
		if (speed < 20)
			return;
		float aoa = Math.Atan2(-fl[1], fl[2]) * Math.RAD2DEG;
		float rho = ADM_InternationalStandardAtmosphere.GetValue(m_Sim.GetAltitude(), ADM_ISAProperties.Density);
		float qdyn = 0.5 * rho * speed * speed;
		float cl = m_Sim.GetLoadFactor() * ph.GetMass() * 9.81 / (qdyn * area);
		float rate = vector.Dot(ph.GetAngularVelocity(), owner.GetTransformAxis(0)) * Math.RAD2DEG;
		Print(string.Format("R3D PROBE %1 aoa %2 q %3 cl %4 elev %5 v %6 c %7", t.ToString(-1, 3), aoa.ToString(-1, 3), rate.ToString(-1, 3), cl.ToString(-1, 4), m_fElevator.ToString(-1, 3), speed.ToString(-1, 1), chord.ToString(-1, 2)), LogLevel.NORMAL);
	}

	float PitchGainScale(float kmh)
	{
		if (m_fGainRefSpeed <= 0)
			return 1;
		float r = m_fGainRefSpeed / Math.Max(kmh, 50);
		return Math.Clamp(r * r, m_fGainMinScale, m_fGainMaxScale);
	}

	//! Rotation and initial climb: the nose moved toward the target pitch at a steady rate (at most ROTATE_RATE deg/s),
	//! the elevator that holds it learnt as it goes (m_fInitialClimbTrim) and carried on from the rotation into the
	//! climb, so nothing is let go as the wheels leave the runway
	protected float RotateElevator(float targetPitch, float pitch, float timeSlice)
	{
		float wantRate = Math.Clamp((targetPitch - pitch) * 1.5, -2, ROTATE_RATE);
		float rateErr = wantRate - m_fPitchRate;
		// (0.08 / 0.15 raised the nose smoothly but at 1.7 deg/s: a transport lifted off 1040 m down 1140)
		float elevator = m_fInitialClimbTrim + rateErr * 0.1;
		// not wound further into a stop the stick is already at, and never past a firm 0.8 pull (a nose held down by
		// the gear below the rotation speed must not store a full pull that throws it up once it comes free)
		if (!((elevator >= 1 && rateErr > 0) || (elevator <= -0.6 && rateErr < 0)))
			m_fInitialClimbTrim = Math.Clamp(m_fInitialClimbTrim + rateErr * 0.3 * timeSlice, -0.3, 0.8);
		return Math.Clamp(m_fInitialClimbTrim + rateErr * 0.1, -0.6, 1);
	}

	protected void SetTakeoffPhase(R3D_ETakeoffPhase phase, float now)
	{
		m_eTakeoffPhase = phase;
		m_fTakeoffPhaseAt = now;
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
	//! AIM on the simulating machine: the wanted pitch that puts the flight path on the point (the angle of attack of
	//! the moment plus the wanted path angle), and the pull-out: the nose raised at the pitch rate of AimPullG(),
	//! corrected by the measured load factor. The climb loop is held where it is meanwhile (no trim learnt from it).
	protected void AimPitch(IEntity owner, vector pos, vector vel, float pitch, float timeSlice)
	{
		if (m_iAimSeqSeen != m_iAimSeq)
		{
			m_iAimSeqSeen = m_iAimSeq;
			m_bAimPullOut = m_bAimPulling;	// a new simulating owner carries on a pull-out the authority knows of
			m_fAimBrake = 0;	// a new dive: its brake demand and rudder trim from nothing
			m_fAimRudderTrim = 0;
			m_fAimAskedAt = -10;
			m_fAimBias = 0;
			m_fAimBankBias = 0;
		}
		if (m_bAimPulling)
			m_bAimPullOut = true;
		m_fWheelAGL = pos[1] - Math.Max(owner.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
		float hs = Math.Sqrt(vel[0] * vel[0] + vel[2] * vel[2]);
		float gamma = Math.Atan2(vel[1], Math.Max(hs, 1)) * Math.RAD2DEG;
		float aoa = pitch - gamma;
		vector to = m_vAimPoint - pos;
		float hd = Math.Sqrt(to[0] * to[0] + to[2] * to[2]);
		float gammaWant = Math.Clamp(Math.Atan2(to[1], Math.Max(hd, 1)) * Math.RAD2DEG, -m_fAimMaxDive, 0);
		if (!m_bAimPullOut && AimNeedsPullOut(owner, pos, vel, gamma, to))
		{
			m_bAimPullOut = true;
			m_fPitchWant = Math.Max(m_fPitchWant, pitch);	// the pull starts from the nose where it is, not below it
			if (IsAuthority())
			{
				m_bAimPulling = true;
				Replication.BumpMe();
			}
			else
				Rpc(RpcAsk_AimPullOut, m_iAimSeqSeen);
		}
		if (!m_bAimPullOut)
		{
			float pathErr = gammaWant - gamma;
			if (!m_Taws || !m_Taws.OverridesInput(ADM_InputType.Elevator))
				m_fAimBias = Math.Clamp(m_fAimBias + pathErr * 0.3 * timeSlice, -8, 8);
			float target = Math.Clamp(aoa + gammaWant + pathErr * 0.5 + m_fAimBias, -m_fAimMaxDive - 10, m_fMaxPitch);
			m_fPitchWant = Slew(m_fPitchWant, target, Math.Max(m_fPitchSlew, 6) * timeSlice);
		}
		else
		{
			float nWant = AimPullG();
			float n = nWant;
			if (m_Sim)
				n = m_Sim.GetLoadFactor();
			float v = Math.Max(vel.Length(), 30);
			float qDeg = (nWant - Math.Cos(gamma * Math.DEG2RAD)) * 9.81 / v * Math.RAD2DEG;
			qDeg *= Math.Clamp(1 + (nWant - n) * 0.5, 0.3, 1.5);
			m_fPitchWant = Slew(m_fPitchWant, Math.Min(aoa + 15, m_fMaxPitch + 10), Math.Max(qDeg, 1) * timeSlice);
			// climbing again: HOLD on this heading, above the bottom of the pull-out
			if (gamma > 2)
			{
				float heading = Math.Atan2(vel[0], vel[2]) * Math.RAD2DEG;
				if (heading < 0)
					heading += 360;
				float altitude = pos[1] + m_fAimClimbAfter;
				// HOLD takes over from the attitude of the moment (not the pull's lead, which zoomed it high)
				m_fPitchWant = pitch;
				if (IsAuthority())
					EngageHold(heading, altitude, m_fSpeed);
				else
				{
					float now = owner.GetWorld().GetWorldTime() / 1000.0;
					if (now - m_fAimAskedAt > 3)
					{
						m_fAimAskedAt = now;
						if (!m_bAimPulling)
							Rpc(RpcAsk_AimPullOut, m_iAimSeqSeen);	// the first one did not get through
						Rpc(RpcAsk_AimDone, m_iAimSeqSeen, heading, altitude);
					}
				}
			}
		}
		m_fClimbWant = vel[1];
	}

	//! Time to pull out of the dive: below the floor, past the point, too steep, the pull-out's height loss would
	//! take the wheels below the floor over the ground ahead, or the straight path meets the ground soon
	protected bool AimNeedsPullOut(IEntity owner, vector pos, vector vel, float gamma, vector to)
	{
		if (m_fWheelAGL < m_fAimFloor)
			return true;
		if (to[0] * vel[0] + to[2] * vel[2] <= 0)
			return true;
		if (gamma < -(m_fAimMaxDive + 10))
			return true;
		BaseWorld world = owner.GetWorld();
		bool descending = vel[1] < -1;
		float n = AimPullG();
		float v = vel.Length();
		// the arc of the pull-out at n g, plus 2 s of the sink while the pull builds up (1 s took a jet 23 m below)
		float loss = v * v / (9.81 * Math.Max(n - 1, 0.5)) * (1 - Math.Cos(gamma * Math.DEG2RAD)) - vel[1] * 2;
		int steps = Math.Ceil(m_fAimImpactTime * 2);
		for (int i = 0; i <= steps; i++)
		{
			float ti = Math.Min(i * 0.5, m_fAimImpactTime);
			vector p = pos + vel * ti;
			float ground = Math.Max(world.GetSurfaceY(p[0], p[2]), 0);
			if (p[1] - m_fWheelHeight < ground + m_fAimFloor * 0.5)
				return true;
			if (descending && pos[1] - m_fWheelHeight - ground - loss < m_fAimFloor)
				return true;
		}
		return false;
	}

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
			case R3D_EAutopilotMode.AIM:
			{
				// the ground track (not the nose) onto the point: the wanted heading is turned by the crab angle;
				// in the pull-out straight ahead, wings level
				vector fwdA = owner.GetTransformAxis(2);
				fwdA[1] = 0;
				vector trk = vel;
				trk[1] = 0;
				vector toPt = m_vAimPoint - pos;
				toPt[1] = 0;
				if (AimPullingLocal() || trk.LengthSq() < 400 || toPt.LengthSq() < 1 || fwdA.LengthSq() < 0.01)
					return fwdA.Normalized();
				float wantYaw = Math.Atan2(toPt[0], toPt[2]) + Math.Atan2(fwdA[0], fwdA[2]) - Math.Atan2(trk[0], trk[2]);
				return Vector(Math.Sin(wantYaw), 0, Math.Cos(wantYaw));
			}
			case R3D_EAutopilotMode.TAKEOFF:
			{
				vector tdir, tright;
				RunwayAxes(tdir, tright);
				return tdir;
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
				float radius = OrbitRadiusNow(vel);
				float lead = Math.Clamp(v * 6, 200, radius * 1.5);
				float phi = lead / radius;
				vector carrot = m_vOrbitCentre + (radial * Math.Cos(phi) + tangent * Math.Sin(phi)) * radius;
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
				// the angle from the ground track (not the nose) to the aim point: in a crosswind the nose points
				// into the wind, and pursuing the point with the nose left the track drifting a steady 15 m downwind
				float trackAngle = 0;
				vector velFlat = vel;
				velFlat[1] = 0;
				if (velFlat.LengthSq() > 400)
				{
					vector velLocal = owner.VectorToLocal(velFlat);
					trackAngle = Math.Atan2(velLocal[0], velLocal[2]);
					// through the flare back to the nose, in step with the wheels coming down: touching down on the
					// track with the nose still crabbed into the wind, the wheels turned it off the runway on the rollout
					if (m_bInFlare && !m_bFlareHoldLine)
						trackAngle *= Math.Clamp(m_fFlareFrac, 0, 1);
				}
				float etaA = Math.Atan2(aimLocal[0], aimLocal[2]) - trackAngle;
				if (etaA > Math.PI)
					etaA -= Math.PI2;
				else if (etaA < -Math.PI)
					etaA += Math.PI2;
				etaA = Math.Clamp(etaA, -Math.PI_HALF, Math.PI_HALF);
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
				m_fOrbitRadius = Math.Max(m_fArriveRadius * 2, TurnRadius(m_fSpeed / EasFactor()) * 1.2);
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
