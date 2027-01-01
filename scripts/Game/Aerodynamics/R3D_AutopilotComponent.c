[ComponentEditorProps(category: "R3D/Aircraft", description: "Autopilot for AI-flown aircraft: heading, route and orbit at a set altitude and speed, keeping clear of the ground")]
class R3D_AutopilotComponentClass : R3D_AutopilotLandingClass
{
}

//! Flies an ADM aircraft through ADM_AirplaneInput's pilot setters, the way a pilot's stick, pedals and throttle would.
//!
//! Multiplayer and single player: the commands (mode, route, orbit, altitude, speed) are set on the authority (the
//! server, or the single player game) and replicated, and whichever machine simulates the aircraft flies them: the
//! server for an aircraft without a player pilot, otherwise the machine that owns it. While a player in a pilot seat
//! has the controls on that machine the autopilot leaves the controls to them; it picks up again when they leave.
//! R3D_TerrainAwarenessComponent's automatic fly-up still overrides the stick (ADM_AirplaneInput.GetInput).
class R3D_AutopilotComponent : R3D_AutopilotLanding
{
	[Attribute("8", UIWidgets.EditBox, "Go-around: the nose comes straight up to at least this attitude, deg (the stall margin still caps it)", category: "Landing")]
	protected float m_fGoAroundPitch;

	[Attribute("0.1", desc: "Crosswind landing: rudder (0..1) per degree the nose is off the runway heading, below m_fDecrabHeight")]
	protected float m_fDecrabGain;

	[Attribute("4", UIWidgets.EditBox, "Landing attitude the flare raises the nose to, so the main wheels touch first, degrees", category: "Landing")]
	protected float m_fTouchdownPitch;

	[Attribute("7", UIWidgets.EditBox, "Highest pitch in the flare (tail strike), degrees", category: "Landing")]
	protected float m_fMaxFlarePitch;

	[Attribute("15", UIWidgets.EditBox, "Turning while well below the wanted height (e.g. climbing back after an attack's pull-out): the bank is eased down to this, degrees, so the climb is not lost in the turn. A heavy aircraft needs it shallow; one with thrust to spare can turn tighter. At most the max bank", category: "Gains")]
	protected float m_fLowBank;

	[Attribute("-10", UIWidgets.EditBox, "Lowest nose-down pitch, degrees", category: "Limits")]
	protected float m_fMinPitch;

	[Attribute("0.15", UIWidgets.EditBox, "Lowest throttle in flight", category: "Limits")]
	protected float m_fMinThrottle;

	[Attribute("1.5", UIWidgets.EditBox, "Bank angle per degree of heading error", category: "Navigation")]
	protected float m_fHeadingGain;

	[Attribute("0.07", UIWidgets.EditBox, "Wanted climb rate per metre of altitude error, 1/s", category: "Gains")]
	protected float m_fAltitudeGain;

	[Attribute("0.4", UIWidgets.EditBox, "Pitch per m/s of climb rate error, degrees", category: "Gains")]
	protected float m_fClimbGain;

	[Attribute("0.12", UIWidgets.EditBox, "Pitch trim found per m/s of climb rate error and second", category: "Gains")]
	protected float m_fPitchTrimRate;

	[Attribute("0", UIWidgets.EditBox, "As m_fGainRefSpeed, for the roll gain and damping in flight: above this speed they are scaled by (this / speed)^2, never below m_fGainMinScale (an aileron strong enough for the circuit rocks the wings from stop to stop at top speed). 0 = off", category: "Gains")]
	protected float m_fRollGainRefSpeed;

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

	[Attribute("10", UIWidgets.EditBox, "Fastest change of the wanted pitch while the nose is below the lowest pitch (m_fMinPitch), degrees a second: the pull out of a steep dive (after a stall recovery or an upset). At a slow m_fPitchSlew a jet took 15 s to come up from 65 degrees nose down", category: "Smoothing")]
	protected float m_fDiveRecoverySlew;

	[Attribute("10", UIWidgets.EditBox, "Fastest change of the wanted bank, degrees a second", category: "Smoothing")]
	protected float m_fBankSlew;

	[Attribute("0.3", UIWidgets.EditBox, "Fastest throttle movement, full travel a second", category: "Smoothing")]
	protected float m_fThrottleSlew;

	[Attribute("0", desc: "AIM dive: rudder (0..1) per degree of sideslip, to fly the nose along the flight path (no crab onto the target). 0: no rudder for this", category: "Aim")]
	protected float m_fAimRudderGain;

	[Attribute("3", UIWidgets.EditBox, "Fastest drop of the terrain floor once past high ground, m/s", category: "Terrain")]
	protected float m_fFloorDecay;
	protected float m_fAimDbgAt;
	protected float m_fFlareElevator;	// up elevator the flare has found it needs
	protected float m_fLastPitch;
	protected float m_fLastRoll;
	protected vector m_vLastUpAxis;
	protected float m_fNextTerrain;
	protected static const float RATE_FILTER_TIME = 0.03;	// seconds: the pitch and roll rates' filter
	protected static const float LOW_BANK_START = 30;	// metres below the wanted height where the bank starts to shallow
	protected static const float LOW_BANK_SPAN = 120;	// ... over this many metres more
	protected static const float ENERGY_HEIGHT_MAX = 150;	// metres: most height error the power counts as speed
	protected float m_fLastYaw;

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
	protected R3D_EAutopilotMode m_eReported = R3D_EAutopilotMode.OFF;	// the command reported finished
	protected int m_iReportedSeq;
	protected bool m_bReportedRejected;

	override protected void HoldReport(R3D_EAutopilotMode mode, int seq, bool rejected = false)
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
	static const float REPORT_KEPT = 8;		// s a report that does not fit is kept (the owner repeats it)

	//! Server: act on the report held, when it fits
	override protected void TryReport()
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

	//------------------------------------------------------------------------------------------------
	protected ref R3D_AutopilotFrame m_Frame = new R3D_AutopilotFrame();

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		R3D_AutopilotFrame f = m_Frame;
		if (IsAuthority())
			UpdateQueued(owner);

		if (!FliesHere())
		{
			StopFlying(owner, timeSlice);
			return;
		}
		if (timeSlice <= 0)
			return;

		Physics ph = owner.GetPhysics();
		if (!ph)
			return;
		f.m_vPos = owner.GetOrigin();
		f.m_vVel = ph.GetVelocity();
		f.m_fKmh = f.m_vVel.Length() * 3.6;
		f.m_fPitch = Math.Asin(Math.Clamp(owner.GetTransformAxis(2)[1], -1, 1)) * Math.RAD2DEG;
		f.m_fRoll = owner.GetYawPitchRoll()[2];
		f.m_fYaw = owner.GetYawPitchRoll()[0];

		if (!m_bFlying)
			StartFlying(owner, f);
		else if (owner.GetWorld().GetWorldTime() - m_fFlownAt > 2000)
			SeedRudder();	// (another machine flew it meanwhile and this one had no frames)
		m_fFlownAt = owner.GetWorld().GetWorldTime();
		m_bFlying = true;

		MeasureRates(owner, f, timeSlice);
		// speed brakes in before the ground modes and the landing roll take over (UpdateAimBrakes only acts when out)
		if (m_eMode != R3D_EAutopilotMode.AIM)
			UpdateAimBrakes(false, 0, 0, timeSlice);

		// on the ground: the taxi, and the takeoff's run-up, roll and rotation, set the controls themselves
		f.m_fNow = owner.GetWorld().GetWorldTime() / 1000.0;
		if (m_eMode == R3D_EAutopilotMode.TAXI)
		{
			// the next flight starts from a fresh terrain floor, not the one left from before the taxi
			m_fNextTerrain = 0;
			m_fTerrainFloor = 0;
			m_fRawFloor = 0;
			TaxiFrame(owner, f.m_vPos, f.m_fKmh, f.m_fRoll, timeSlice);
			return;
		}

		FollowTerrain(owner, f, timeSlice);
		f.m_bTakeoff = m_eMode == R3D_EAutopilotMode.TAKEOFF;
		if (f.m_bTakeoff && UpdateTakeoff(owner, f.m_vPos, f.m_vVel, f.m_fKmh, f.m_fPitch, f.m_fRoll, f.m_fNow, timeSlice))
			return;

		EaseForStall(owner, f, timeSlice);
		// landing: phase, gear and flaps, speed and glide path; on the wheels it steers the rollout itself
		float wantKmh = m_fSpeed;
		float glideClimb;
		f.m_bLanding = m_eMode == R3D_EAutopilotMode.LAND;
		f.m_bFlare = false;
		f.m_bGoAround = false;
		if (f.m_bLanding)
		{
			if (UpdateLanding(owner, f.m_vPos, f.m_vVel, f.m_fKmh, f.m_fPitch, f.m_fRoll, timeSlice, wantKmh, glideClimb))
				return;
			f.m_bFlare = m_eLandPhase == R3D_ELandPhase.FLARE;
			f.m_bGoAround = m_eLandPhase == R3D_ELandPhase.GOAROUND;
			if (f.m_bFlare)
				f.m_fStallEase = 1;	// at the flare the wing works close to its stall on purpose: the pitch cap guards the tail
		}
		// the takeoff climb-out flies like a go-around: full power, the nose held at least at the go-around attitude
		// (stall protection still eases it), the climb not eased in, until the flaps come up
		if (f.m_bTakeoff && m_fWheelAGL < m_fFlapsUpHeight)
			f.m_bGoAround = true;
		// a takeoff cut short by another command (a route, a hold) leaves its flaps out: up they come here
		// (a landing called off too, on an aircraft that sets m_fFlapsUpSpeed)
		if (!f.m_bTakeoff && !f.m_bLanding)
			wantKmh = CleanUpFlaps(owner, f.m_vPos, f.m_vVel, f.m_fKmh, wantKmh);
		f.m_fWantKmh = wantKmh;
		f.m_fGlideClimb = glideClimb;

		SteerBank(owner, f, timeSlice);
		ClimbToPitch(owner, f, timeSlice);
		MoveStick(owner, f, timeSlice);
		SetPower(owner, f, timeSlice);
		MovePedalsAndSend(owner, ph, f, timeSlice);
	}

	//! Not flown here: what is left of the last flight is put away
	protected void StopFlying(IEntity owner, float timeSlice)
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
	}

	//! The rudder starts from the pedals as they are now: a pilot's rudder trim, or what the last machine to fly it had learnt
	protected void SeedRudder()
	{
		m_fRudderTrim = 0;
		if (m_fRudderTrimRate > 0)
			m_fRudderTrim = Math.Clamp(m_Input.GetRudderShare() * m_iYawRightSign, -RUDDER_TRIM_MAX, RUDDER_TRIM_MAX);
		m_fRudderNow = m_fRudderTrim;
	}
	protected float m_fFlownAt;	// world time, ms

	//! The first frame flown here: everything starts from how the aircraft moves now
	protected void StartFlying(IEntity owner, R3D_AutopilotFrame f)
	{
		m_fLastPitch = f.m_fPitch;
		m_fLastRoll = f.m_fRoll;
		m_fLastYaw = f.m_fYaw;
		m_vLastNoseAxis = vector.Zero;
		m_fPitchRate = 0;
		m_fRollRate = 0;
		m_fTurnRate = 0;
		m_fNextTerrain = 0;
		m_fClimbWant = f.m_vVel[1];
		m_fPitchWant = f.m_fPitch;
		m_fWantBank = f.m_fRoll;
		m_fThrottle = m_Input.GetThrustLever();
		m_fElevator = 0;
		m_fElevatorTrim = m_fElevatorTrimStart;
		m_fAileron = 0;
		m_fElevatorHand = 0;
		m_fAileronHand = 0;
		m_fAileronTrim = 0;
		SeedRudder();
		m_fHeldFor = 0;
		m_fRawFloor = 0;
		m_fTerrainFloor = 0;
		// (again) flown from here, e.g. this machine took the aircraft over or a pilot let go: a taxi or takeoff
		// carries on from where the aircraft is now, not from this machine's old state
		if (m_eMode == R3D_EAutopilotMode.TAXI)
			StartTaxiLocal();
		else if (m_eMode == R3D_EAutopilotMode.TAKEOFF)
			StartTakeoffLocal();
		else if (m_eMode == R3D_EAutopilotMode.LAND)
			ResumeLandingLocal(owner, f.m_fPitch);
	}

	//! How fast it pitches, rolls and turns
	protected void MeasureRates(IEntity owner, R3D_AutopilotFrame f, float timeSlice)
	{
		// rates for the damping, lightly filtered over a fixed time (a per-frame factor delays them more at a higher
		// frame rate, and late damping is what lets the pitch loop swing)
		float rateK = timeSlice / (RATE_FILTER_TIME + timeSlice);
		float dRoll = f.m_fRoll - m_fLastRoll;
		if (dRoll > 180)
			dRoll -= 360;
		else if (dRoll < -180)
			dRoll += 360;
		// steep or far over (an upset, a dive) the Euler angles' rates are not the body's: the nose's elevation changes
		// as the turn swings it, and the roll angle is meaningless near the vertical. Damping on them drove the stick
		// from full pull to push about once a second in a jet's upset (+-100 deg/s) until it hit the ground. There
		// the rates come from the body axes themselves (the roll's sign learnt from the Euler one in level flight)
		float pitchRateNow = (f.m_fPitch - m_fLastPitch) / timeSlice;
		float rollRateNow = dRoll / timeSlice;
		vector noseNow = owner.GetTransformAxis(2);
		vector upNow = owner.GetTransformAxis(1);
		if (m_vLastNoseAxis != vector.Zero)
		{
			float qBody = vector.Dot(noseNow - m_vLastNoseAxis, upNow) / timeSlice * Math.RAD2DEG;	// nose toward the canopy: up
			float pBody = vector.Dot(upNow - m_vLastUpAxis, owner.GetTransformAxis(0)) / timeSlice * Math.RAD2DEG;
			// which way the Euler roll counts: from the attitude itself (the right wing low against the roll angle's
			// sign), not from rates (a turn's heading change could outweigh the roll and teach the wrong sign)
			if (m_fRollBodySign == 0 && Math.AbsFloat(f.m_fPitch) < 60 && Math.AbsFloat(f.m_fRoll) > 5 && Math.AbsFloat(f.m_fRoll) < 85)
			{
				if (-owner.GetTransformAxis(0)[1] * f.m_fRoll > 0)
					m_fRollBodySign = 1;
				else
					m_fRollBodySign = -1;
			}
			// blended in from 35 to 45 deg of pitch or 40 to 50 deg of bank (no step in the damping at the switch)
			float wBody = Math.Clamp(Math.Max((Math.AbsFloat(f.m_fPitch) - 35) / 10, (Math.AbsFloat(f.m_fRoll) - 40) / 10), 0, 1);
			if (wBody > 0)
			{
				pitchRateNow += (qBody - pitchRateNow) * wBody;
				if (m_fRollBodySign != 0)
					rollRateNow += (pBody * m_fRollBodySign - rollRateNow) * wBody;
				else if (Math.AbsFloat(f.m_fPitch) > 60)
					rollRateNow = 0;	// no sign yet, near the vertical: no Euler spike either
			}
		}
		m_vLastNoseAxis = noseNow;
		m_vLastUpAxis = upNow;
		m_fPitchRate += (pitchRateNow - m_fPitchRate) * rateK;
		m_fRollRate += (rollRateNow - m_fRollRate) * rateK;
		float dYaw = f.m_fYaw - m_fLastYaw;
		if (dYaw > 180)
			dYaw -= 360;
		else if (dYaw < -180)
			dYaw += 360;
		m_fTurnRate += (dYaw / timeSlice - m_fTurnRate) * (1 - Math.Pow(0.9, timeSlice * 60));	// a tenth at 60 updates a second
		m_fLastPitch = f.m_fPitch;
		m_fLastRoll = f.m_fRoll;
		m_fLastYaw = f.m_fYaw;
	}

	//! The lowest height the ground ahead allows
	protected void FollowTerrain(IEntity owner, R3D_AutopilotFrame f, float timeSlice)
	{
		// terrain floor: rises at once over high ground ahead, falls away slowly once past it (no hunting over every crest).
		// Not sampled on a taxi (no use there: 49-65 height queries four times a second); each aircraft at its own phase.
		if (f.m_fNow >= m_fNextTerrain)
		{
			if (m_fNextTerrain <= 0)
				m_fNextTerrain = f.m_fNow + Math.RandomFloat01() * 0.25;
			else
				m_fNextTerrain = f.m_fNow + 0.25;
			m_fRawFloor = TerrainFloor(owner, f.m_vPos, f.m_vVel);
		}
		if (m_fRawFloor > m_fTerrainFloor)
			m_fTerrainFloor = m_fRawFloor;
		else
			m_fTerrainFloor = Math.Max(m_fRawFloor, m_fTerrainFloor - m_fFloorDecay * timeSlice);
	}

	//! How much of bank and pull the wing still has to give
	protected void EaseForStall(IEntity owner, R3D_AutopilotFrame f, float timeSlice)
	{
		// stall protection: closer than the warning margin, give up bank and pull in proportion, and add power
		f.m_fStallEase = 1;
		if (m_bStallProtection && m_Sim)
		{
			// the main wing's pitch-up stall: a tailplane or negative stall is made worse by easing the nose down
			float warn = Math.Max(m_Sim.GetStallWarnMargin(), 0.5);
			m_fStallMargin = GustFilteredMargin(m_Sim.GetWingStallMargin(), warn, f.m_vVel, f.m_fNow, timeSlice);
			if (m_fStallMargin < warn)
				f.m_fStallEase = Math.Clamp(m_fStallMargin / warn, 0, 1);
		}
	}

	//! Arma Reforger Patrol plans a level turn, even if ordered during a landing.
	//! Use the clean climb-out setting, the flaps-up gate and a weight-adjusted
	//! approach speed scaled for the lift needed at full bank, whichever is higher.
	void PatrolLimits(out float floorKmh, out float rollSeconds, out float radiusFactor)
	{
		float bank = Math.Clamp(m_fMaxBank, 5, 80);
		float weight = WeightFactor();
		floorKmh = Math.Max(m_fClimbOutSpeed, m_fApproachSpeed * weight / Math.Sqrt(Math.Cos(bank * Math.DEG2RAD)));
		floorKmh = Math.Max(floorKmh, m_fFlapsUpSpeed * weight + 10);
		rollSeconds = bank / Math.Max(m_fBankSlew, 1);
		radiusFactor = 1 / (9.81 * Math.Tan(bank * Math.DEG2RAD));
	}

	//! Where to, and the bank that takes it there
	protected void SteerBank(IEntity owner, R3D_AutopilotFrame f, float timeSlice)
	{
		// where to: a direction to fly, and a bank to hold in a steady turn (the orbit)
		float bankFF;
		vector dir = WantedDirection(owner, f.m_vPos, f.m_vVel, bankFF);
		f.m_bAim = m_eMode == R3D_EAutopilotMode.AIM;
		if (f.m_bLanding && m_bGlideCaptured)
			m_fWantAltitude = m_fGlideAlt;
		else if (f.m_bAim)
			m_fWantAltitude = f.m_vPos[1];
		else
			m_fWantAltitude = Math.Max(m_fAltitude, m_fTerrainFloor);

		// heading error -> bank, eased in and out at m_fBankSlew
		vector local = owner.VectorToLocal(dir);
		float hdgErr = Math.Atan2(local[0], local[2]) * Math.RAD2DEG;
		float bankLimit = m_fMaxBank * (0.3 + 0.7 * f.m_fStallEase);
		if (f.m_bLanding && m_eLandPhase == R3D_ELandPhase.FINAL && m_bGlideCaptured)
			bankLimit = Math.Min(bankLimit, 20);
		else if (f.m_bFlare)
			bankLimit = Math.Min(bankLimit, 4);
		else if (f.m_bLanding && m_eLandPhase == R3D_ELandPhase.GOAROUND)
			bankLimit = Math.Min(bankLimit, 5);	// wings level until it has climbed away
		else if (f.m_bTakeoff)
			bankLimit = Math.Min(bankLimit, 10);	// the climb-out: straight ahead, low and slow
		else if (f.m_bAim && AimPullingLocal())
			bankLimit = Math.Min(bankLimit, 3);		// the pull-out: wings level, all the lift on the climb
		else if (f.m_bAim)
			bankLimit = Math.Min(bankLimit, 30 + Math.Clamp((Math.AbsFloat(hdgErr) - 5) * 3, 0, 15));	// the dive: small corrections onto the point (up to 45 deg while well off it)
		// a heavy aircraft turns gently while it is low and slow for the landing: the wing has little to spare for the
		// load factor of a steep bank (45 deg empty, about 26 at 59 t)
		if (f.m_bLanding)
		{
			float wf = WeightFactor();
			bankLimit = Math.Min(bankLimit, m_fMaxBank / Math.Max(wf * wf, 1));
		}
		// well below the wanted height: height first, the turn shallow until it is back (in a steep bank the wing has
		// little lift to spare for the climb, and a heavy aircraft sank hundreds of metres turning to catch up). Held
		// while climbing back too: let go at the first climb, the steep bank took the climb away again.
		else
		{
			float lowBy = m_fWantAltitude - f.m_vPos[1];
			if (lowBy > LOW_BANK_START)
			{
				float lowFrac = Math.Clamp((lowBy - LOW_BANK_START) / LOW_BANK_SPAN, 0, 1);
				bankLimit = Math.Min(bankLimit, m_fMaxBank - (m_fMaxBank - Math.Min(m_fLowBank, m_fMaxBank)) * lowFrac);
			}
		}
		// AIM dive: a slow integral on the track error, so a steady sideways pull does not leave the path a degree off
		// the point (the heading loop alone needs that error to hold the bank against it)
		if (f.m_bAim && !AimPullingLocal() && Math.AbsFloat(hdgErr) < 5)
			m_fAimBankBias = Math.Clamp(m_fAimBankBias + hdgErr * m_fHeadingGain * 0.6 * timeSlice, -5, 5);
		else if (!f.m_bAim || AimPullingLocal())
			m_fAimBankBias = 0;
		// AIM well off the point (a turn-in from a racetrack left it 20 deg off at 5 km): twice the heading gain, or the
		// pursuit only came onto the point a kilometre short and passes 2-4 never fired
		float hdgGain = m_fHeadingGain;
		if (f.m_bAim && !AimPullingLocal())
			hdgGain *= 1 + Math.Clamp((Math.AbsFloat(hdgErr) - 3) / 5, 0, 1);
		float bankTarget = Math.Clamp(bankFF + hdgErr * hdgGain + m_fAimBankBias, -bankLimit, bankLimit);
		m_fWantBank = Slew(m_fWantBank, bankTarget, m_fBankSlew * timeSlice);
		if (f.m_bAim && R3D_TestSwitch.IsOn("r3dApAimDebug") && GetGame().GetWorld().GetWorldTime() > m_fAimDbgAt)
		{
			m_fAimDbgAt = GetGame().GetWorld().GetWorldTime() + 1000;
			Print(string.Format("R3D_AutopilotComponent AIMDBG: hdgErr %1 bankFF %2 bias %3 target %4 limit %5 want %6 roll %7 stallEase %8 pull %9", hdgErr, bankFF, m_fAimBankBias, bankTarget, bankLimit, m_fWantBank, f.m_fRoll, f.m_fStallEase, AimPullingLocal()), LogLevel.NORMAL);
		}
		// upset (taken over far past the bank limit, or banked in a steep dive): wings level first, with the elevator
		// unloaded; only then the attitude and climb loops pull. Pulling (or pushing) at 60-80 deg of bank turned the
		// aircraft and dug the nose in: a jet spun in from an 80 deg bank at 355 km/h
		if (f.m_bLanding || f.m_bTakeoff || f.m_bAim)
			m_bUpset = false;
		else if (Math.AbsFloat(f.m_fRoll) > Math.Max(bankLimit + 20, 65) || (Math.AbsFloat(f.m_fRoll) > 35 && f.m_fPitch < -25))
			m_bUpset = true;
		else if (Math.AbsFloat(f.m_fRoll) < 20)
			m_bUpset = false;	// held until the wings are nearly level
		if (m_bUpset)
			m_fWantBank = 0;
		if (f.m_bAim && AimPullingLocal())
			m_fWantBank = Math.Clamp(m_fWantBank, -bankLimit, bankLimit);	// wings level at once, not eased over seconds
	}

	//! The height wanted, the climb rate for it, and the pitch for that
	protected void ClimbToPitch(IEntity owner, R3D_AutopilotFrame f, float timeSlice)
	{
		// altitude -> wanted climb rate (soft inside the deadband, rate-limited) -> pitch, with a slow trim term that
		// finds the level-flight pitch at any speed
		f.m_fVs = f.m_vVel[1];
		float altErr = m_fWantAltitude - f.m_vPos[1];
		float band = Math.Max(m_fAltitudeDeadband, 1);
		if (Math.AbsFloat(altErr) < band)
			altErr = altErr * Math.AbsFloat(altErr) / band;
		float climbTarget = Math.Clamp(altErr * m_fAltitudeGain, -MaxDescent(), MaxClimb(f.m_bLanding || f.m_bGoAround, f.m_vPos[1]));
		// high ground close ahead and the floor well above: climb at once, not eased
		float slew = m_fClimbSlew;
		if (m_fTerrainFloor > f.m_vPos[1] + 30 && !(f.m_bLanding && m_bGlideCaptured))
			slew *= 3;
		// on the glide path the landing sets the climb rate (the path's descent plus a correction)
		if (f.m_bLanding && m_bGlideCaptured)
		{
			climbTarget = f.m_fGlideClimb;
			if (f.m_bFlare)
				slew *= 2;
		}
		// a go-around from low on the approach: the sink stopped at once, not eased out over seconds onto the runway
		if (f.m_bGoAround)
			slew = Math.Max(slew, m_fClimbSlew * 3);
		// still climbing (or sinking) away from the wanted height, e.g. taken over in a zoom: turned round quickly, not
		// eased (a 25 m/s zoom eased at the usual rate carried it hundreds of metres past the height)
		if (!(f.m_bLanding && m_bGlideCaptured) && altErr * m_fClimbWant < 0 && Math.AbsFloat(altErr) > band)
			slew = Math.Max(slew, m_fClimbSlew * 3);
		m_fClimbWant = Slew(m_fClimbWant, climbTarget, slew * timeSlice);
		// within the climb and descent the loop may ask for: after an upset in a steep dive the wanted climb was the dive's
		// own (-126 m/s) and eased back from there so slowly that a jet flew on down into the sea at 800 km/h
		if (!(f.m_bLanding && m_bGlideCaptured) && !f.m_bAim)
			m_fClimbWant = Math.Clamp(m_fClimbWant, -MaxDescent(), m_fMaxClimb);
		// in a bank the lift tilts: more pitch for the load factor 1 / cos(bank), so the turn holds its height
		float bankRad = Math.Min(Math.AbsFloat(f.m_fRoll), 70) * Math.DEG2RAD;
		float bankComp = (1 / Math.Cos(bankRad) - 1) * m_fBankPitch;
		// the terrain awareness fly-up has the stick: the trims are not learnt from a pull they did not make
		f.m_bTawsHasStick = m_Taws && m_Taws.OverridesInput(ADM_InputType.Elevator);
		if (!f.m_bTawsHasStick && !f.m_bAim && !m_bUpset)
			m_fPitchTrim = Math.Clamp(m_fPitchTrim + (m_fClimbWant - f.m_fVs) * m_fPitchTrimRate * timeSlice, -8, 10);
		float maxPitch = m_fMaxPitch;
		// near the stall the nose may not come up any more, and well into the warning it is eased down; not a fixed
		// amount below the attitude of the moment, which ratchets the nose down frame after frame into a dive
		if (f.m_fStallEase < 1)
			maxPitch = Math.Min(maxPitch, f.m_fPitch + 1 - (1 - f.m_fStallEase) * 3);
		if (f.m_bFlare)
			maxPitch = Math.Min(maxPitch, m_fMaxFlarePitch);
		float pitchTarget = Math.Clamp(m_fPitchTrim + bankComp + (m_fClimbWant - f.m_fVs) * m_fClimbGain, m_fMinPitch, maxPitch);
		float pitchSlew = m_fPitchSlew;
		// (only with the wing well clear of its stall: faster than that, the pull stalled it again and it tumbled)
		if (m_fPitchWant < m_fMinPitch && pitchTarget > m_fPitchWant && f.m_fStallEase >= 1 && m_bStallProtection && m_Sim)
			pitchSlew = Math.Max(pitchSlew, m_fDiveRecoverySlew * Math.Clamp((m_fStallMargin - 3) / 5, 0, 1));
		if (f.m_bFlare)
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
		if (f.m_bGoAround)
		{
			// wheels still on or close to the runway (a touch-and-go): no more than the flare's tail-safe attitude
			if (m_fWheelAGL < 3)
				maxPitch = Math.Min(maxPitch, m_fMaxFlarePitch);
			pitchTarget = Math.Clamp(Math.Max(pitchTarget, m_fGoAroundPitch), m_fMinPitch, maxPitch);
			pitchSlew = Math.Max(pitchSlew, 4);
		}
		// AIM sets the wanted pitch itself (the climb loop's lowest pitch and its dive pull-out would hold the dive shallow)
		if (f.m_bAim)
			AimPitch(owner, f.m_vPos, f.m_vVel, f.m_fPitch, timeSlice);
		else
			m_fPitchWant = Slew(m_fPitchWant, pitchTarget, pitchSlew * timeSlice);
		if (f.m_fStallEase < 1)
			m_fPitchWant = Math.Min(m_fPitchWant, maxPitch);
	}

	//! Elevator and ailerons for the pitch and bank wanted
	protected void MoveStick(IEntity owner, R3D_AutopilotFrame f, float timeSlice)
	{
		// gains for this speed (the elevator's power grows with the square of the speed)
		// (airspeed, as the flight model's surfaces feel it: the ground speed plus the wind)
		// (equivalent airspeed with m_bAirspeedSpeeds: the surfaces' power follows the dynamic pressure)
		float airKmh = f.m_fKmh;
		if (m_Sim)
			airKmh = (f.m_vVel + m_Sim.GetWindVector()).Length() * 3.6;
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
		bool stalled = !f.m_bFlare && m_bStallProtection && m_Sim && (m_fStallMargin < 0 || ((m_bStallLatched || m_bMarginFresh) && m_fStallMargin < 1));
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
		if (!f.m_bFlare && m_bStallProtection && m_Sim && m_fStallPullFloor < 1)
		{
			float warnMargin = Math.Max(m_Sim.GetStallWarnMargin(), 0.5);
			pullLimit = m_fStallPullFloor + (1 - m_fStallPullFloor) * Math.Clamp(m_fStallMargin / warnMargin, 0, 1);
		}
		if (f.m_bFlare)
		{
			// power at idle and the speed falling: the elevator a held attitude needs grows, so the flare pulls harder
			// and keeps pulling (integrator) until the landing attitude is reached
			pitchGain *= 2;
			m_fFlareElevator = Math.Clamp(m_fFlareElevator + (m_fPitchWant - f.m_fPitch) * 0.2 * timeSlice, 0, 0.6);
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
			m_fPitchWant = f.m_fPitch;	// no attitude demand while it rolls level
			m_fClimbWant = Math.Clamp(f.m_fVs, -MaxDescent(), m_fMaxClimb);
		}
		float pitchErr = m_fPitchWant - f.m_fPitch;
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
		UpdateAileronTrim(m_fWantBank - f.m_fRoll, rollScale, !f.m_bFlare && !f.m_bTawsHasStick && !stalled && !m_bUpset, timeSlice);
		m_fAileronHand += ((m_fWantBank - f.m_fRoll) * m_fRollGain * rollScale + m_fAileronTrim - m_fAileronHand) * k;
		m_fAileronHand = Math.Clamp(m_fAileronHand, -m_fMaxAileron, m_fMaxAileron);
		float elevCmd = m_fElevatorHand - m_fPitchRate * pitchDamping;
		// elevator trim: not wound further into a stop the stick is already at, nor during a stall recovery
		bool atPull = elevCmd >= pullLimit || m_fElevatorHand >= pullLimit;
		bool atPush = elevCmd <= -pushLimit || m_fElevatorHand <= -pushLimit;
		if (!f.m_bFlare && !f.m_bTawsHasStick && !stalled && !((atPull && pitchErr > 0) || (atPush && pitchErr < 0)))
			m_fElevatorTrim = Math.Clamp(m_fElevatorTrim + pitchErr * m_fElevatorTrimRate * gainScale * timeSlice, -Math.Max(0.4, m_fMaxPush - 0.2), 1);
		m_fElevator = Math.Clamp(elevCmd, -pushLimit, pullLimit);
		bool level = Math.AbsFloat(f.m_fRoll) < 10 && Math.AbsFloat(m_fWantBank) < 10 && Math.AbsFloat(pitchErr) < 3 && Math.AbsFloat(m_fPitchRate) < 2;
		NoteHeldTrim(level && !f.m_bFlare && !f.m_bTawsHasStick && !stalled && !m_bUpset && f.m_fStallEase >= 1, timeSlice);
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
	}

	// elevator and aileron it holds in straight, steady flight, for the player who takes over (see GetHeldTrim)
	protected static const float HELD_TIME = 1.5;	// s: smoothing, and how long it has to be steady before the value counts
	protected static const float HELD_PULL = 0.5;	// limits of what is handed over, share of the full stick
	protected static const float HELD_PUSH = 0.3;
	protected static const float HELD_AILERON = 0.3;
	protected float m_fHeldElevator;	// + pull
	protected float m_fHeldAileron;		// + right
	protected float m_fHeldFor;			// s of steady flight behind them

	//! Steady elevator and aileron of the last straight flight, -1..1 like the pilot's stick: a trim for whoever takes over.
	//! False if it has not flown straight for long enough to know
	bool GetHeldTrim(out float elevator, out float aileron)
	{
		if (m_fHeldFor < HELD_TIME)
			return false;
		elevator = Math.Clamp(m_fHeldElevator, -HELD_PUSH, HELD_PULL) * m_iPullSign;
		aileron = Math.Clamp(m_fHeldAileron, -HELD_AILERON, HELD_AILERON) * m_iRollRightSign;
		return true;
	}

	//! The rudder it learnt, for the pilot taking over. False when it flies without one: the pilot's own trim stays.
	bool GetHeldRudder(out float rudder)
	{
		rudder = m_fRudderTrim * m_iYawRightSign;
		return m_fRudderTrimRate > 0;
	}

	//! Each frame it flies. Not steady (a turn, a flare, close to the stall): the last steady values stay
	protected void NoteHeldTrim(bool steady, float timeSlice)
	{
		if (!steady)
			return;
		float k = 1;
		if (m_fHeldFor > 0)
			k = Math.Clamp(timeSlice / HELD_TIME, 0, 1);
		m_fHeldElevator += (m_fElevatorHand - m_fHeldElevator) * k;
		m_fHeldAileron += (m_fAileronHand - m_fHeldAileron) * k;
		m_fHeldFor += timeSlice;
	}

	//! Throttle for the speed wanted
	protected void SetPower(IEntity owner, R3D_AutopilotFrame f, float timeSlice)
	{
		// speed -> throttle, with a slow trim term and the power a climb needs, moved at m_fThrottleSlew
		float spdErr = f.m_fWantKmh - FlownKmh(f.m_vVel, f.m_fKmh);
		// the power sets the total energy: height still to gain counts as speed still to gain (the speed a dive
		// back up to the wanted height would cost). Without it, the speed a sinking aircraft picks up cut the power
		// to idle and it sank further. Not on the glide path, where the landing manages its own speed.
		float powerErr = spdErr;
		if (!(f.m_bLanding && m_bGlideCaptured))
		{
			float v = FlownKmh(f.m_vVel, f.m_fKmh) / 3.6;
			// height within the altitude deadband does not count: holding a few metres off would trim the speed off
			float heightErr = m_fWantAltitude - f.m_vPos[1];
			float outside = Math.Max(Math.AbsFloat(heightErr) - Math.Max(m_fAltitudeDeadband, 1), 0);
			if (heightErr < 0)
				outside = -outside;
			float lowE = Math.Clamp(outside, -ENERGY_HEIGHT_MAX, ENERGY_HEIGHT_MAX);
			// v is an equivalent airspeed with m_bAirspeedSpeeds: the height term scales with density as v^2 does
			powerErr = spdErr + (Math.Sqrt(Math.Max(v * v + 2 * 9.81 * lowE * EasFactor() * EasFactor(), 1)) - v) * 3.6;
		}
		m_fThrottleTrim = Math.Clamp(m_fThrottleTrim + powerErr * m_fThrottleTrimRate * timeSlice, m_fMinThrottle, 1);
		float throttleTarget = Math.Clamp(m_fThrottleTrim + powerErr * m_fSpeedGain + m_fClimbWant * m_fClimbThrottle, m_fMinThrottle, 1);
		// stall protection adds power: all of it, except on the glide path, where the landing adds speed and the power
		// grows with how deep into the warning it is
		if (f.m_fStallEase < 1)
		{
			if (f.m_bLanding && m_bGlideCaptured)
				throttleTarget = Math.Max(throttleTarget, throttleTarget + (1 - f.m_fStallEase) * 0.6);
			else
				throttleTarget = 1;
		}
		// well below the wanted speed (a heavy aircraft, a climb): full power until it catches up
		if (spdErr > 25 || (f.m_bLanding && m_eLandPhase == R3D_ELandPhase.GOAROUND) || f.m_bTakeoff)
			throttleTarget = 1;
		throttleTarget = Math.Min(throttleTarget, 1);
		if (f.m_bFlare && (m_bFlareIdle || m_fFlareFrac <= m_fFlareIdleFrac))
			throttleTarget = 0;	// power to idle in the flare
		m_fThrottle = Slew(m_fThrottle, throttleTarget, m_fThrottleSlew * timeSlice);
	}

	//! Rudder for the nose into the airflow, the steady part learnt. Not learnt in the flare, where the nose is swung on
	//! purpose, in a dive, which learns its own (m_fAimRudderTrim), nor in a recovery from the ground, a stall or an upset.
	protected float SlipRudder(IEntity owner, R3D_AutopilotFrame f, float timeSlice)
	{
		if (f.m_bFlare || m_eMode == R3D_EAutopilotMode.AIM)
			return m_fRudderTrim * m_iYawRightSign;
		float swing = SwingNow(owner, f.m_vVel, f.m_fRoll);
		if (!f.m_bTawsHasStick && f.m_fStallEase >= 1 && !m_bUpset && Math.AbsFloat(f.m_fRoll) < 45 && (!m_Sim || m_Sim.GetStallMargin() > 1.5))
			UpdateRudderTrim(swing, m_fRudderNow, timeSlice);
		return Math.Clamp(m_fRudderTrim + swing * SLIP_RUDDER, -1, 1) * m_iYawRightSign;
	}

	//! Rudder and speed brakes; then all controls go to the aircraft
	protected void MovePedalsAndSend(IEntity owner, Physics ph, R3D_AutopilotFrame f, float timeSlice)
	{
		// crosswind: just before the wheels touch, the nose onto the runway heading (m_fDecrabHeight, per aircraft)
		float rudder = 0;
		if (m_fRudderTrimRate > 0)
			rudder = SlipRudder(owner, f, timeSlice);
		if (f.m_bFlare && m_fDecrabHeight > 0 && m_fWheelAGL < m_fDecrabHeight)
		{
			float rh = m_fRwyHeading * Math.DEG2RAD;
			vector rwyLocal = owner.VectorToLocal(Vector(Math.Sin(rh), 0, Math.Cos(rh)));
			float noseOff = Math.Atan2(rwyLocal[0], rwyLocal[2]) * Math.RAD2DEG;	// runway right of the nose: positive
			rudder = Math.Clamp(noseOff * m_fDecrabGain + m_fRudderTrim - m_fTurnRate * m_fYawDamping, -1, 1) * m_iYawRightSign;
		}
		// AIM dive: the nose along the flight path (rudder against the sideslip), and the speed brakes for the speed
		// (not while the TAWS fly-up or the stall protection has it: both want the energy the brakes would take)
		bool aimDive = m_eMode == R3D_EAutopilotMode.AIM && !IsAimPullingOut() && !f.m_bTawsHasStick && f.m_fStallEase >= 1;
		// (the ground path: the crab a crosswind gives is taken out as well, so the nose points where the dive goes)
		if (aimDive && m_fAimRudderGain > 0 && !f.m_bFlare)
		{
			vector velL = owner.VectorToLocal(f.m_vVel);
			if (velL[2] > 20)
			{
				m_fAimSlip = Math.Atan2(velL[0], velL[2]) * Math.RAD2DEG;	// flight path right of the nose: positive
				m_fAimRudderTrim = Math.Clamp(m_fAimRudderTrim + m_fAimSlip * m_fAimRudderGain * 0.5 * timeSlice, -0.6, 0.6);
				rudder = Math.Clamp(m_fAimRudderTrim + m_fAimSlip * m_fAimRudderGain - m_fTurnRate * m_fYawDamping, -1, 1) * m_iYawRightSign;
			}
		}
		else
			m_fAimRudderTrim = 0;
		UpdateAimBrakes(aimDive, f.m_fKmh, f.m_fWantKmh, timeSlice);
		PitchProbe(owner, ph, f.m_bLanding, timeSlice);
		if (m_fRudderTrimRate > 0)
		{
			// no jumps between takeoff, flight and flare
			m_fRudderNow = Slew(m_fRudderNow, rudder * m_iYawRightSign, timeSlice);
			rudder = m_fRudderNow * m_iYawRightSign;
		}
		m_Input.SetPilotControls(m_fAileron * m_iRollRightSign, m_fElevator * m_iPullSign, rudder);
		m_Input.SetPilotThrust(m_fThrottle);
		m_Input.SetPilotSteer(0);
	}

	// -r3dPitchProbe <s> (tests): pitch response measurement, see PitchProbe
	protected float m_fProbeAt = -2;	// world time to start, s (-2: not read yet, -1: none)
	protected float m_fProbeStart = -1;	// world time it started, s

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
}

//! What the steps of one frame hand on to each other
class R3D_AutopilotFrame
{
	vector m_vPos;
	vector m_vVel;
	float m_fKmh;
	float m_fPitch;
	float m_fRoll;
	float m_fYaw;
	float m_fNow;
	bool m_bTakeoff;
	float m_fStallEase;
	float m_fWantKmh;
	float m_fGlideClimb;
	bool m_bLanding;
	bool m_bFlare;
	bool m_bGoAround;
	bool m_bAim;
	float m_fVs;
	bool m_bTawsHasStick;
}
