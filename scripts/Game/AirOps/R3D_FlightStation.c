//! Arma Reforger GM Patrol. All distances in metres, v in true m/s at the marker.
class R3D_PatrolPlan
{
	float m_fSpeed;
	float m_fMinSide;
	float m_fRadius;
	float m_fHalf;	// centre to the line of inset corners
	float m_fLead;	// zero for a circle

	void R3D_PatrolPlan(R3D_FlightTask task, R3D_FlightProfile profile, R3D_AutopilotComponent ap)
	{
		float height = task.m_fHeight;
		if (height <= 0)
			height = profile.m_fHeight;
		vector p = task.m_vPosition;
		float altitude = Math.Max(0, GetGame().GetWorld().GetSurfaceY(p[0], p[2])) + height;
		float kmh = 3.6 * ap.EasFactorAt(altitude);
		float floorKmh, roll, k;
		ap.PatrolLimits(floorKmh, roll, k);

		// EngageOrbit's tightest commanded circle, plus tracking room in
		// the square for the residual drift in the wind replay.
		float slow = floorKmh / kmh;
		m_fRadius = 1.1 * k * slow * slow;
		m_fMinSide = Math.Ceil(2 * 1.1 * m_fRadius);

		// Lead = R + one roll-in. The diagonal first turn still carries about
		// one radius beyond the inset corner. Leave 1.25R + half a roll there.
		// Keep 10% of a lead clear on each half-leg. Solve inset + 1.1 lead
		// <= side/2 for v, with R = 1.1 k v^2. Never trade away the speed floor.
		float a = 2.35 * 1.1 * k;
		float b = 1.6 * roll;
		float cap = (Math.Sqrt(b * b + 2 * a * Math.Max(0, task.m_fAreaSize)) - b) / (2 * a);
		m_fSpeed = floorKmh;
		if (cap < slow)
			return;
		float requested = task.m_fSpeedKmh;
		if (requested <= 0)
			requested = profile.m_fSpeedKmh;
		m_fSpeed = Math.Clamp(requested, floorKmh, cap * kmh);
		float v = m_fSpeed / kmh;
		float radius = 1.1 * k * v * v;
		m_fLead = radius + v * roll;
		m_fHalf = task.m_fAreaSize * 0.5 - 1.25 * radius - 0.5 * v * roll;
	}
}

//! Arma Reforger Game Master. One timed task at a waypoint, on the server. Keep the task alive even if
//! its marker is deleted while the pilot is finishing a turn. The next mission tick can then cancel it.
class R3D_AirAction_Station : R3D_AirAction
{
	ref R3D_FlightTask m_Task;
	R3D_FlightProfile m_Profile;

	protected vector m_vCentre;
	protected float m_fRequestedSpeed;
	protected float m_fSpeed;
	protected float m_fSize;
	protected float m_fLast;
	protected float m_fJoinUntil;
	protected bool m_bRefresh;
	protected bool m_bJoining;
	protected bool m_bCancelled;
	protected ref R3D_StationPass m_Pass;
	protected ref array<IEntity> m_aVisited = {};
	protected float m_fNextSearch = 5;	// in seconds on station

	override string Describe()
	{
		if (m_Task.m_eTask == R3D_EFlightTask.ORBIT)
			return "Loiter";
		return "Patrol";
	}

	float Speed(R3D_AutopilotComponent ap)
	{
		bool tight;
		return SpeedFor(m_Task, m_Profile, ap, tight, true);
	}

	//! Budget edits from the new settings, without replacing a running course before its next tick.
	static float SpeedFor(notnull R3D_FlightTask task, notnull R3D_FlightProfile profile, notnull R3D_AutopilotComponent ap, out bool tight, bool install = false)
	{
		if (task.m_eTask == R3D_EFlightTask.PATROL)
		{
			R3D_PatrolPlan plan = new R3D_PatrolPlan(task, profile, ap);
			tight = plan.m_fLead == 0;
			if (install)
				task.m_Patrol = plan;
			return plan.m_fSpeed;
		}
		float speed = profile.m_fSpeedKmh;
		if (task.m_fSpeedKmh > 0)
			speed = task.m_fSpeedKmh;
		tight = task.m_eTask == R3D_EFlightTask.ORBIT && task.m_fRadius <= 1.1 * ap.TurnRadius(speed);
		return speed;
	}

	//! Sample the entire incoming leg separately. Start pursuing a small circle
	//! from outside it instead of overflying the centre and turning back.
	bool Approach(vector pos)
	{
		if (!m_Task.m_Patrol)
			return false;
		m_Task.m_fJoinOutside = Math.Max(m_Task.m_fJoinOutside, m_Task.Outside(pos));
		return m_Task.m_Patrol.m_fLead == 0 && vector.DistanceXZ(pos, m_Task.m_vPosition) <= 3 * m_Task.m_Patrol.m_fRadius;
	}

	override void Begin(R3D_AirMissionRun run)
	{
		m_fLast = run.Now();
		Refresh();
	}

	//! Coalesce changes from a single Save. Time and Engage edits alone leave the current leg intact.
	void Refresh()
	{
		m_bRefresh = true;
	}

	protected void SetCourse(R3D_AirMissionRun run, bool resume = false)
	{
		m_bRefresh = false;
		vector p = m_Task.m_vPosition;
		float height = m_Task.m_fHeight;
		if (height <= 0)
			height = m_Profile.m_fHeight;
		p[1] = Math.Max(run.GetAircraft().GetWorld().GetSurfaceY(p[0], p[2]), 0) + height;
		float size = m_Task.m_fAreaSize;
		if (m_Task.m_eTask == R3D_EFlightTask.ORBIT)
			size = m_Task.m_fRadius;
		bool moved = vector.DistanceXZ(m_vCentre, p) > 0 || m_fSize != size;
		if (!resume && !moved && m_vCentre[1] == p[1] && m_fRequestedSpeed == m_Task.m_fSpeedKmh)
			return;
		m_vCentre = p;
		m_fSize = size;
		m_fRequestedSpeed = m_Task.m_fSpeedKmh;
		m_fSpeed = Speed(run.GetAutopilot());
		run.m_fSpeedKmh = m_fSpeed;
		float distance = vector.DistanceXZ(run.GetAircraft().GetOrigin(), p);
		if (m_Task.m_Patrol)
		{
			m_Task.m_bPatrolEstablished = false;
			// Approach an inset square near its centre. Join a circle directly.
			m_bJoining = m_Task.m_Patrol.m_fLead > 0 && distance > 0.5 * m_Task.m_Patrol.m_fHalf;
		}
		else if (moved || resume)
			m_bJoining = m_Task.Outside(run.GetAircraft().GetOrigin()) > 0;
		m_fJoinUntil = run.Now() + 240 + distance / Math.Max(m_fSpeed / 3.6, 1);
		if (m_bJoining)
			Join(run);
		else
			FlyCircuit(run);
	}

	//! Fly through the centre. With a single point the autopilot may start orbiting outside the area.
	protected void Join(R3D_AirMissionRun run)
	{
		vector dir = m_vCentre - run.GetAircraft().GetOrigin();
		dir[1] = 0;
		dir.Normalize();
		run.GetAutopilot().EngageRoute({m_vCentre, R3D_PlannedFlight.Extension(m_vCentre, dir)}, m_fSpeed);
	}

	protected void FlyCircuit(R3D_AirMissionRun run)
	{
		m_bJoining = false;
		R3D_AutopilotComponent ap = run.GetAutopilot();
		if (m_Task.m_eTask == R3D_EFlightTask.ORBIT)
		{
			ap.EngageOrbit(m_vCentre, m_fSize, false, m_vCentre[1], m_fSpeed);
			return;
		}

		R3D_PatrolPlan plan = m_Task.m_Patrol;
		if (plan.m_fLead == 0)
		{
			ap.EngageOrbit(m_vCentre, plan.m_fRadius, true, m_vCentre[1], m_fSpeed, true);
			return;
		}
		float half = plan.m_fHalf;
		vector dir = run.GetAircraft().GetTransformAxis(2);
		vector corner = Vector(half, 0, half);
		if (dir[0] < 0)
			corner[0] = -half;
		if (dir[2] < 0)
			corner[2] = -half;
		array<vector> points = {};
		for (int i = 0; i < 4; i++)
		{
			points.Insert(m_vCentre + corner);
			corner = Vector(corner[2], 0, -corner[0]);
		}
		ap.EngageRoute(points, m_fSpeed, true, plan.m_fLead);
	}

	//! Latch once. The first corner counts, and leaving the square never resets
	//! the latch. An undersized circle can be established without crossing an edge.
	protected bool Established(R3D_AirMissionRun run, float outside)
	{
		R3D_AutopilotComponent ap = run.GetAutopilot();
		vector radial = run.GetAircraft().GetOrigin() - m_vCentre;
		if (radial[1] < -30 || ap.GetFlownSpeed() > m_fSpeed * 1.1)
			return false;
		if (m_Task.m_Patrol.m_fLead > 0)
			return outside == 0 && ap.GetMode() == R3D_EAutopilotMode.ROUTE;
		float radius = m_Task.m_Patrol.m_fRadius;
		radial[1] = 0;
		if (ap.GetMode() != R3D_EAutopilotMode.ORBIT || Math.AbsFloat(radial.Length() - radius) > 0.05 * radius)
			return false;
		Physics ph = run.GetAircraft().GetPhysics();
		if (!ph)
			return false;
		vector track = ph.GetVelocity();
		track[1] = 0;
		vector tangent = Vector(radial[2], 0, -radial[0]);
		return vector.Dot(track, tangent) > 0.995 * track.Length() * radial.Length();
	}

	protected void Search(R3D_AirMissionRun run)
	{
		if (!m_Task.m_bEngage || !m_Profile.CanEngage() || m_Task.m_fStationSeconds < m_fNextSearch)
			return;
		m_fNextSearch = m_Task.m_fStationSeconds + 5;
		R3D_StationPass candidate = new R3D_StationPass();
		if (!candidate.Find(run, m_Task, m_aVisited))
			return;
		m_Pass = candidate;
		m_Pass.Configure(m_Profile.m_aAttacks[0].m_Attack);
		m_Pass.Begin(run);
		m_Task.m_bEngaging = true;
		m_Task.m_bPatrolEstablished = false;
		m_fNextSearch = m_Task.m_fStationSeconds + 30;
		run.Log(Describe() + " found a match inside the area");
	}

	override void Stop(R3D_AirMissionRun run)
	{
		m_Task.m_bPatrolEstablished = false;
		if (m_Pass)
			m_Pass.Stop(run);
		m_Pass = null;
		m_Task.m_bEngaging = false;
	}

	//! Release the action immediately, but let the autopilot finish levelling before ordering a turn.
	protected bool EndPass(R3D_AirMissionRun run)
	{
		if (m_Pass)
		{
			m_Pass.Stop(run);
			m_Pass = null;
			R3D_AutopilotComponent ap = run.GetAutopilot();
			if (ap.GetMode() == R3D_EAutopilotMode.AIM && !ap.IsAimPullingOut())
				ap.SetAimPoint(run.GetAircraft().GetOrigin());
		}
		if (run.GetAutopilot().GetMode() == R3D_EAutopilotMode.AIM)
			return false;
		m_Task.m_bEngaging = false;
		return true;
	}

	//! Deleting, replacing or recalling the active task must not start its old successor.
	bool Cancel(R3D_AirMissionRun run)
	{
		m_Task.m_bPatrolEstablished = false;
		m_bCancelled = true;
		return EndPass(run);
	}

	override bool Update(R3D_AirMissionRun run)
	{
		if (m_bCancelled)
			return false;
		float now = run.Now();
		float dt = now - m_fLast;
		m_fLast = now;
		bool expired = m_Task.m_fStationSeconds >= m_Task.m_fSeconds;
		bool resume = m_Task.m_bEngaging;
		if (resume)
		{
			// Check the live marker before each step, including after a move or resize.
			if (!expired && m_Pass && m_Pass.StillEligible() && !m_Pass.Update(run))
				return false;
			if (!EndPass(run))
				return false;
		}
		if (expired)
			return Complete(run);
		if (m_bRefresh || resume)
		{
			if (!m_Task.StationFits())
			{
				m_Task.m_bMissedStation = true;
				run.Fail("Area outside the flight limits");
				return true;
			}
			SetCourse(run, resume);
			if (resume)
			{
				run.Log(Describe() + " resuming after Engage");
				return false;
			}
		}
		vector pos = run.GetAircraft().GetOrigin();
		float outside = m_Task.Outside(pos);
		R3D_PatrolPlan patrol = m_Task.m_Patrol;
		if (patrol && !m_Task.m_bPatrolEstablished)
			m_Task.m_fJoinOutside = Math.Max(m_Task.m_fJoinOutside, outside);
		if (m_bJoining)
		{
			bool reached = outside <= 0;
			if (patrol)
				reached = vector.DistanceXZ(pos, m_vCentre) <= 0.5 * patrol.m_fHalf;
			if (reached)
			{
				FlyCircuit(run);
				dt = 0;
			}
			else if (run.GetAutopilot().GetMode() == R3D_EAutopilotMode.ORBIT)
				Join(run);
		}
		if (m_bJoining || (patrol && !m_Task.m_bPatrolEstablished && !Established(run, outside)))
		{
			if (now < m_fJoinUntil)
				return false;
			m_Task.m_bMissedStation = true;
			run.m_fSpeedKmh = m_Profile.m_fSpeedKmh;
			run.Fail(Describe() + " could not reach the marked area");
			return true;
		}
		if (patrol)
		{
			if (!m_Task.m_bPatrolEstablished)
			{
				run.Log(string.Format("Patrol established, joining maximum outside %1 m, speed %2 km/h, lead %3 m, minimum side %4 m", Math.Ceil(m_Task.m_fJoinOutside), m_fSpeed, patrol.m_fLead, patrol.m_fMinSide));
				m_Task.m_bPatrolEstablished = true;
				dt = 0;
			}
			m_Task.m_fMaxOutside = Math.Max(m_Task.m_fMaxOutside, outside);
			if (m_fSize >= patrol.m_fMinSide)
				m_Task.m_fHeldOutside = Math.Max(m_Task.m_fHeldOutside, outside);
		}
		m_Task.m_fStationSeconds += dt;
		if (m_Task.m_fStationSeconds >= m_Task.m_fSeconds)
			return Complete(run);
		if (outside <= 0)
			Search(run);
		return false;
	}

	protected bool Complete(R3D_AirMissionRun run)
	{
		run.m_fSpeedKmh = m_Profile.m_fSpeedKmh;
		run.Log(string.Format("%1 complete, %2 s on station", Describe(), Math.Round(m_Task.m_fStationSeconds)));
		if (m_Task.m_eTask == R3D_EFlightTask.PATROL)
		{
			m_Task.m_bPatrolEstablished = false;
			run.Log(string.Format("Patrol maximum outside the square: %1 m on station, %2 m joining", Math.Ceil(m_Task.m_fMaxOutside), Math.Ceil(m_Task.m_fJoinOutside)));
		}
		return true;
	}
}
