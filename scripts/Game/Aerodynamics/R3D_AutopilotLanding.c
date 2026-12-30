class R3D_AutopilotLandingClass : R3D_AutopilotTaxiClass
{
}

//! The autopilot's landing: approach, glide path, flare, rollout, go-around
class R3D_AutopilotLanding : R3D_AutopilotTaxi
{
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

	[Attribute("12", UIWidgets.EditBox, "Flare height: wheels above the runway, metres", category: "Landing")]
	protected float m_fFlareHeight;

	[Attribute("1", desc: "Part of the flare height below which the power goes to idle (1: from the start of the flare). Lower for an aircraft that loses speed quickly with the power off: it keeps its approach power until this close to the runway")]
	protected float m_fFlareIdleFrac;

	[Attribute("0", UIWidgets.CheckBox, "Flare: keep the speed added for the stall margin until the power comes off (m_fFlareIdleFrac). Off: it is taken away from the start of the flare, which cuts the power there; a heavy aircraft with a lot of drag then drops onto the runway", category: "Landing")]
	protected bool m_bFlareKeepSpeed;

	[Attribute("0", desc: "Rudder (0..1) taken off per degree a second the nose is swinging, in the flare alignment and on the landing roll. 0: none. For an aircraft whose rudder swings the nose from side to side on the runway at speed (a strong crosswind)")]
	protected float m_fYawDamping;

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

	[Attribute("150", UIWidgets.EditBox, "Full wheel brakes below this speed on the rollout (half above it), km/h", category: "Landing")]
	protected float m_fBrakeSpeed;
	protected static const float FLARE_HANG = 1;	// m/s: sinking this much slower than wanted in the flare's lower half
	protected static const float FLARE_LONG = 250;	// m past the aim point, still in the flare

	[Attribute("0", UIWidgets.EditBox, "Landing roll: nose wheel steering learned against a steady pull to one side, per degree off and second (0.03 suits a heavy transport). 0: none; on a light aircraft it overshoots in a crosswind", category: "Landing")]
	protected float m_fRolloutSteerLearn;

	[Attribute("0", UIWidgets.EditBox, "Landing roll: nose wheel steering taken off per degree a second the nose is already turning, so it does not weave or swing round in a crosswind (0.02 to 0.05). 0: none", category: "Landing")]
	protected float m_fRolloutSteerDamping;

	[Attribute("0.08", UIWidgets.EditBox, "Landing roll: rudder per degree off the centreline aim point", category: "Landing")]
	protected float m_fRolloutRudderGain;

	[Attribute("7", UIWidgets.EditBox, "Fastest descent, m/s", category: "Limits")]
	protected float m_fMaxDescent;

	[Attribute("0.12", UIWidgets.EditBox, "Elevator per degree of pitch error", category: "Gains")]
	protected float m_fPitchGain;

	[Attribute("1", UIWidgets.CheckBox, "Stall protection: ease the bank and the pull, add power, while the wing nears its stall (ADM_FixedWingSimulation StallMargin)", category: "Limits")]
	protected bool m_bStallProtection;
	protected float m_fRolloutSteerTrim;	// LAND, on the wheels: steering learned against a steady pull to one side
	protected float m_fGearCmdAt = -10;
	protected float m_fGroundSince = -1;
	protected float m_fRolloutAt;
	protected int m_iGoArounds;
	protected bool m_bLandingAborted;
	protected int m_iLandingSeqSeen;
	protected string m_sGoAroundReason;
	protected float m_fPredictedStop;
	protected bool m_bFlareIdle;	// the power came off early in this flare and stays off
	protected float m_fFlareEntryPitch;	// pitch when the flare began
	protected float m_fThrottleTrim = 0.5;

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

	//! Land on an airfield runway
	void EngageLandingRunway(notnull R3D_AirfieldRunway runway)
	{
		EngageLanding(runway.GetThreshold(GetOwner().GetWorld()), runway.m_fHeading, runway.m_fLength, runway.m_fTouchdownAlong);
		if (m_eMode == R3D_EAutopilotMode.LAND)
			m_fRwyWidth = runway.m_fWidth;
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

	//------------------------------------------------------------------------------------------------
	// Landing

	override protected void RunwayAxes(out vector dir, out vector right)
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
	override protected void RetractGear()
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
		m_fRudderTrim = Slew(m_fRudderTrim, 0, 0.3 * timeSlice);	// let go gently, the power is off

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
		float rudder = Math.Clamp(e * m_fRolloutRudderGain + m_fRolloutSteerTrim * 2 + m_fRudderTrim - m_fTurnRate * m_fYawDamping, -1, 1) * m_iYawRightSign;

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

		if (m_fRudderTrimRate > 0)
		{
			// (carries on from the flare's pedals)
			m_fRudderNow = Slew(m_fRudderNow, rudder * m_iYawRightSign, 2 * timeSlice);
			rudder = m_fRudderNow * m_iYawRightSign;
		}
		m_Input.SetPilotControls(m_fAileron * m_iRollRightSign, m_fElevator * m_iPullSign, rudder);
		m_Input.SetPilotThrust(m_fThrottle);
		m_Input.SetPilotSteer(steer);
		m_Input.SetPilotBrakes(brake, false);
	}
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

	//! The speed flown now as the autopilot counts it (m_bAirspeedSpeeds), km/h: give it to EngageHold to keep it
	float GetFlownSpeed()
	{
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return 0;
		if (m_bAirspeedSpeeds)
			return ApproachAirKmh(ph.GetVelocity());
		return ph.GetVelocity().Length() * 3.6;
	}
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
}
