class R3D_AutopilotAimClass : R3D_AutopilotStateClass
{
}

//! The autopilot's attack run: flying the nose onto a point, and the pull-out after it
class R3D_AutopilotAim : R3D_AutopilotState
{
	[Attribute("0", UIWidgets.EditBox, "Height of the entity origin above the ground when standing on its wheels, metres", category: "Landing")]
	protected float m_fWheelHeight;

	[Attribute("12", UIWidgets.EditBox, "Highest nose-up pitch, degrees", category: "Limits")]
	protected float m_fMaxPitch;

	[Attribute("3", UIWidgets.EditBox, "Fastest change of the wanted pitch, degrees a second", category: "Smoothing")]
	protected float m_fPitchSlew;

	[Attribute("30", UIWidgets.EditBox, "AIM: steepest dive, degrees. A point that needs a steeper line is flown at this angle; diving 10 degrees past it starts the pull-out", category: "Aim")]
	protected float m_fAimMaxDive;

	[Attribute("4", UIWidgets.EditBox, "AIM: pull-out load factor, g, for an aircraft without an R3D_AircraftOverstressComponent limit (with one: 0.8 of its limit)", category: "Aim")]
	protected float m_fAimPullG;

	[Attribute("4", UIWidgets.EditBox, "AIM: pull out when the straight flight path meets the ground within this many seconds", category: "Aim")]
	protected float m_fAimImpactTime;

	[Attribute("300", UIWidgets.EditBox, "AIM: after the pull-out, HOLD this many metres above the bottom of the pull-out", category: "Aim")]
	protected float m_fAimClimbAfter;

	[Attribute("1", desc: "AIM dive: the speed brakes out to hold the speed given to EngageAim (in again for the pull-out)", category: "Aim")]
	protected bool m_bAimSpeedBrakes;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected vector m_vAimPoint;		// AIM: the point the flight path is put on
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected float m_fAimFloor;		// AIM: lowest wheel height above the ground, metres
	[RplProp()]
	protected int m_iAimSeq;			// bumped by every EngageAim

	// aim (on the simulating machine)
	protected int m_iAimSeqSeen;
	protected bool m_bAimPullOut;
	protected float m_fAimBrake;			// speed brake share the AIM dive has out
	protected float m_fAimBrakeInAt = -1;	// when the speed brakes were last commanded in (the lever goes to 0 later)
	protected bool m_bAimBrakeOut;			// this autopilot has the speed brakes out
	protected float m_fAimAskedAt = -10;
	protected R3D_AircraftOverstressComponent m_Overstress;
	protected R3D_TerrainAwarenessComponent m_Taws;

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
}
