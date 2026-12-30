class R3D_AutopilotTakeoffClass : R3D_AutopilotRouteClass
{
}

//! The autopilot's takeoff: engine start, line-up, roll, rotation, climb-out, a rejected takeoff
class R3D_AutopilotTakeoff : R3D_AutopilotRoute
{
	[Attribute("1", UIWidgets.ComboBox, "Elevator input that raises the nose: 1 or -1", "", ParamEnumArray.FromEnum(R3D_ETAWSSign), category: "Controls")]
	protected int m_iPullSign;

	[Attribute("1", UIWidgets.ComboBox, "Aileron input that rolls right: 1 or -1", "", ParamEnumArray.FromEnum(R3D_ETAWSSign), category: "Controls")]
	protected int m_iRollRightSign;

	[Attribute("1", UIWidgets.ComboBox, "Rudder and nose wheel steering input that turns right: 1 or -1", "", ParamEnumArray.FromEnum(R3D_ETAWSSign), category: "Controls")]
	protected int m_iYawRightSign;

	[Attribute("190", UIWidgets.EditBox, "Rotation speed at the reference weight, km/h (heavier rotates faster by sqrt(mass / reference))", category: "Takeoff")]
	protected float m_fRotateSpeed;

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

	[Attribute("300", UIWidgets.EditBox, "Climb straight ahead to this height above the runway, then hold the runway heading there, metres", category: "Takeoff")]
	protected float m_fTakeoffClearHeight;

	[Attribute("30", UIWidgets.EditBox, "After lift-off hold the initial climb pitch up to this height above the runway, then fly the climb-out, metres", category: "Takeoff")]
	protected float m_fInitialClimbHeight;

	[Attribute("9", UIWidgets.EditBox, "Pitch held from lift-off up to the initial climb height (the rotation pitch near the stall), degrees", category: "Takeoff")]
	protected float m_fInitialClimbPitch;

	protected static const float ROTATE_RATE = 3;	// how fast the nose comes up in the rotation, degrees a second

	[Attribute("0.7", UIWidgets.EditBox, "Reject the takeoff below 80 % of the rotation speed past this share of the runway", category: "Takeoff")]
	protected float m_fRejectShare;

	[Attribute("10", UIWidgets.EditBox, "Taxi speed through turns, km/h", category: "Taxi")]
	protected float m_fTaxiTurnSpeed;

	[Attribute("0.6", UIWidgets.EditBox, "Most throttle used to taxi", category: "Taxi")]
	protected float m_fTaxiMaxThrottle;

	[Attribute("0.2", UIWidgets.EditBox, "Throttle it starts taxiing with (it learns what holds the taxi speed from there)", category: "Taxi")]
	protected float m_fTaxiThrottleStart;

	[Attribute("0.08", UIWidgets.EditBox, "Elevator per degree a second of pitch rate (damping)", category: "Gains")]
	protected float m_fPitchDamping;

	[Attribute("0.6", UIWidgets.EditBox, "Most push the autopilot puts on the elevator in normal flight (0..1)", category: "Gains")]
	protected float m_fMaxPush;

	[Attribute("0.25", UIWidgets.EditBox, "Stick smoothing time, seconds", category: "Smoothing")]
	protected float m_fStickSmoothing;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fRwyHeading;		// LAND: landing direction, degrees
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fRwyLength;		// LAND, TAKEOFF: metres from the threshold
	[RplProp()]
	protected bool m_bColdStart;		// the last taxi or takeoff command started the engines: wait m_fEngineStartTime
	[RplProp()]
	protected int m_iColdStartSeq;		// bumped by every cold start: each machine arms its wait once per start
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
	protected float m_fInitialClimbTrim;
	protected float m_fPitchRate;
	protected float m_fAileron;
	protected float m_fAileronHand;
	protected static const float TRIM_CLIMB_RATE = 4;	// ... learnt this much faster right after lift-off: the pull comes all at once, and a wing left low drifts it off the runway line
	protected static const float FLAPS_UP_WAIT = 150;	// seconds of climb-out after which a takeoff is done without the flaps-up speed
	protected static const float LINEUP_TIME = 120;			// s for lining up on the runway
	protected static const float LINEUP_MAX_HEADING = 10;	// deg off the runway: after that time it still takes off within these ...
	protected static const float LINEUP_MAX_OFFSET = 8;		// ... m off the centreline; farther off the takeoff is rejected
	protected float m_fThrottle = 0.5;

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
		float rudderBefore = m_fRudderNow;
		// the steady swing the propellers give is learnt on the run and carried on into the climb, instead of waiting for
		// the aircraft to drift far enough off the centreline
		if (m_eTakeoffPhase == R3D_ETakeoffPhase.LINEUP || m_eTakeoffPhase == R3D_ETakeoffPhase.RUNUP || m_eTakeoffPhase == R3D_ETakeoffPhase.REJECTED)
			m_fRudderTrim = 0;
		else if (kmh > 60 && m_eTakeoffPhase != R3D_ETakeoffPhase.CLIMB)
			UpdateRudderTrim(e, m_fRudderNow, timeSlice);
		m_fRudderNow = Math.Clamp(e * 0.08 + m_fRudderTrim, -1, 1);
		float wantBank = 0;
		if (m_fRudderTrimRate > 0 && m_eTakeoffPhase == R3D_ETakeoffPhase.CLIMB)
			wantBank = ClimbOutLine(owner, vel, roll, e, rudderBefore, timeSlice);
		float rudder = m_fRudderNow * m_iYawRightSign;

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
			UpdateAileronTrim(wantBank - roll, TRIM_CLIMB_RATE, m_fWheelAGL > 0.3, timeSlice);	// (not while settled back on the wheels)
		else
			m_fAileronTrim = 0;
		float aileron = Math.Clamp((wantBank - roll) * m_fRollGain + m_fAileronTrim - m_fRollRate * m_fRollDamping, -m_fMaxAileron, m_fMaxAileron);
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

	//! Initial climb with a learnt rudder: the pedals keep the nose into the airflow (in a crosswind it turns upwind by
	//! itself), and a small bank brings the flight path back to the runway line. aimOff: the point on the line ahead is
	//! this far right of the nose, degrees. Returns the bank, degrees, + right.
	protected float ClimbOutLine(IEntity owner, vector vel, float roll, float aimOff, float rudderBefore, float timeSlice)
	{
		float swing = SwingNow(owner, vel, roll);
		bool taws = m_Taws && m_Taws.OverridesInput(ADM_InputType.Elevator);
		if (!taws && Math.AbsFloat(roll) < 45 && (!m_Sim || m_Sim.GetStallMargin() > 1.5))
			UpdateRudderTrim(swing, rudderBefore, timeSlice);
		m_fRudderNow = Slew(rudderBefore, Math.Clamp(m_fRudderTrim + swing * SLIP_RUDDER, -1, 1), timeSlice);
		vector way = vel;
		way[1] = 0;	// (only the direction along the ground counts, as for the aim point)
		way = owner.VectorToLocal(way);
		if (way[2] < 20)
			return 0;
		float pathOff = aimOff - Math.Atan2(way[0], way[2]) * Math.RAD2DEG;
		return Math.Clamp(pathOff * 1.5, -CLIMB_OUT_BANK, CLIMB_OUT_BANK) * Math.Clamp((m_fWheelAGL - 3) / 7, 0, 1);
	}
	protected static const float CLIMB_OUT_BANK = 5;	// degrees, close to the ground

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
}
