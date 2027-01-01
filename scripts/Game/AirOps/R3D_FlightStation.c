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
		float kmh = 3.6 * ap.EasFactorAt(task.StationAltitude(profile));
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
	protected float m_fCircleRadius;	// effective radius at station altitude, zero on a square
	protected float m_fLast;
	protected float m_fJoinUntil;
	protected bool m_bRefresh;
	protected bool m_bJoining;
	protected bool m_bCancelled;
	protected ref R3D_StationPass m_Pass;
	protected R3D_SideMountComponent m_Side;
	protected int m_iSideChoice;
	protected vector m_vSidePoint;
	protected ref array<IEntity> m_aVisited = {};
	protected float m_fNextSearch = 5;	// in seconds on station

	override string Describe()
	{
		if (m_Task.m_eTask == R3D_EFlightTask.ATTACK)
			return "Attack";
		if (m_Task.m_eTask == R3D_EFlightTask.ORBIT)
			return "Loiter";
		return "Patrol";
	}

	float Speed(R3D_AutopilotComponent ap)
	{
		float speed = SpeedFor(m_Task, m_Profile, ap, m_fCircleRadius, true);
		if (m_Task.IsCircle())
			m_fCircleRadius = Math.Max(m_fCircleRadius, m_Task.m_fRadius);
		return speed;
	}

	//! Budget edits from the new settings, without replacing a running course before its next tick.
	static float SpeedFor(notnull R3D_FlightTask task, notnull R3D_FlightProfile profile, notnull R3D_AutopilotComponent ap, out float minRadius, bool install = false)
	{
		minRadius = 0;
		if (task.m_eTask == R3D_EFlightTask.PATROL)
		{
			R3D_PatrolPlan plan = new R3D_PatrolPlan(task, profile, ap);
			if (plan.m_fLead == 0)
				minRadius = plan.m_fRadius;
			if (install)
				task.m_Patrol = plan;
			return plan.m_fSpeed;
		}
		float speed = profile.m_fSpeedKmh;
		if (task.m_SideProfile && profile.m_fSideSpeedKmh > 0)
			speed = profile.m_fSideSpeedKmh;
		if (task.m_fSpeedKmh > 0)
			speed = task.m_fSpeedKmh;
		if (task.IsCircle())
			minRadius = 1.1 * ap.TurnRadius(speed / ap.EasFactorAt(task.StationAltitude(profile)));
		return speed;
	}

	//! Give both circles room to line up on the tangent. Squares still join near the centre.
	bool Approach(vector pos)
	{
		m_Task.m_fJoinOutside = Math.Max(m_Task.m_fJoinOutside, m_Task.Outside(pos));
		return m_fCircleRadius > 0 && vector.DistanceXZ(pos, m_Task.m_vPosition) <= 4 * m_fCircleRadius;
	}

	override void Begin(R3D_AirMissionRun run)
	{
		m_fLast = run.Now();
		Refresh();
	}

	//! Coalesce changes from a single Save. Time and Engage edits alone leave the current leg intact.
	void Refresh()
	{
		if (m_Side && (!SideRequested() || m_iSideChoice != m_Task.m_iAttack || m_vSidePoint != m_Task.m_vPosition))
			StopSide();
		m_bRefresh = true;
	}

	protected void SetCourse(R3D_AirMissionRun run, bool resume = false)
	{
		m_bRefresh = false;
		vector p = m_Task.m_vPosition;
		p[1] = m_Task.StationAltitude(m_Profile);
		float size = m_Task.m_fAreaSize;
		if (m_Task.IsCircle())
			size = m_Task.m_fRadius;
		bool moved = vector.DistanceXZ(m_vCentre, p) > 0 || m_fSize != size;
		if (!resume && !moved && m_vCentre[1] == p[1] && m_fRequestedSpeed == m_Task.m_fSpeedKmh)
			return;
		StopSide();
		m_vCentre = p;
		m_fSize = size;
		m_fRequestedSpeed = m_Task.m_fSpeedKmh;
		m_fSpeed = Speed(run.GetAutopilot());
		run.m_fSpeedKmh = m_fSpeed;
		float distance = vector.DistanceXZ(run.GetAircraft().GetOrigin(), p);
		m_Task.m_bPatrolEstablished = false;
		m_bJoining = m_fCircleRadius == 0 && distance > 0.5 * m_Task.m_Patrol.m_fHalf;
		m_fJoinUntil = run.Now() + 240 + distance / Math.Max(m_fSpeed / 3.6, 1);
		if (m_bJoining)
			Join(run);
		else
			FlyCircuit(run);
	}

	//! Square only. Fly through the centre so the autopilot cannot orbit short of it.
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
		if (m_fCircleRadius > 0)
		{
			ap.EngageOrbit(m_vCentre, m_fCircleRadius, m_Task.m_eTask == R3D_EFlightTask.PATROL, m_vCentre[1], m_fSpeed, true);
			return;
		}

		R3D_PatrolPlan plan = m_Task.m_Patrol;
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
		if (m_Task.m_Patrol && ap.GetFlownSpeed() > m_fSpeed * 1.1)
			return false;
		if (m_fCircleRadius == 0)
			return radial[1] >= -30 && outside == 0 && ap.GetMode() == R3D_EAutopilotMode.ROUTE;
		// A single tangent crossing while banked away is not a join.
		float side = 1;
		if (m_Task.IsCircle())
			side = -1;
		if (Math.AbsFloat(radial[1]) > 30 || side * run.GetAircraft().GetYawPitchRoll()[2] <= 0)
			return false;
		radial[1] = 0;
		if (ap.GetMode() != R3D_EAutopilotMode.ORBIT || Math.AbsFloat(radial.Length() - m_fCircleRadius) > 0.05 * m_fCircleRadius)
			return false;
		Physics ph = run.GetAircraft().GetPhysics();
		if (!ph)
			return false;
		vector track = ph.GetVelocity();
		track[1] = 0;
		vector tangent = Vector(radial[2], 0, -radial[0]);
		return side * vector.Dot(track, tangent) > 0.995 * track.Length() * radial.Length();
	}

	protected bool SideRequested()
	{
		return m_Task.m_SideProfile && (m_Task.m_eTask == R3D_EFlightTask.ATTACK || m_Task.m_bEngage);
	}

	protected void StopSide()
	{
		if (m_Side)
			m_Side.ClearOrder();
		m_Side = null;
	}

	//! Keep ORBIT throughout. A loiter searches around the marker while Attack uses
	//! the placed point itself. A normal pass would interrupt the turn and station clock.
	protected void UpdateSide(R3D_AirMissionRun run)
	{
		if (!SideRequested() || run.GetAutopilot().GetMode() != R3D_EAutopilotMode.ORBIT)
		{
			StopSide();
			return;
		}
		if (m_Side || !m_Profile.m_aSideOptions.IsIndexValid(m_Task.m_iAttack))
			return;
		R3D_FlightSideOption choice = m_Profile.m_aSideOptions[m_Task.m_iAttack];
		if (!choice)
			return;
		m_Side = R3D_SideMountComponent.Cast(run.GetAircraft().FindComponent(R3D_SideMountComponent));
		if (!m_Side)
			return;
		m_iSideChoice = m_Task.m_iAttack;
		m_vSidePoint = m_Task.m_vPosition;
		m_Side.SetOrder(m_vSidePoint, m_Task.m_eTask == R3D_EFlightTask.ATTACK, run.GetMission().GetSide(), choice.m_sSlot);
		run.Log(Describe() + " on station, " + choice.m_sName);
	}

	protected void Search(R3D_AirMissionRun run)
	{
		if (!m_Task.m_bEngage || !m_Profile.CanEngage(false) || m_Task.m_fStationSeconds < m_fNextSearch)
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
		StopSide();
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
		StopSide();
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
				StopSide();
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
		if (!m_Task.m_bPatrolEstablished)
			m_Task.m_fJoinOutside = Math.Max(m_Task.m_fJoinOutside, outside);
		if (m_bJoining)
		{
			if (vector.DistanceXZ(pos, m_vCentre) <= 0.5 * patrol.m_fHalf)
				FlyCircuit(run);
			else if (run.GetAutopilot().GetMode() == R3D_EAutopilotMode.ORBIT)
				Join(run);
		}
		if (m_bJoining || (!m_Task.m_bPatrolEstablished && !Established(run, outside)))
		{
			if (now < m_fJoinUntil)
				return false;
			m_Task.m_bMissedStation = true;
			run.m_fSpeedKmh = m_Profile.m_fSpeedKmh;
			run.Fail(Describe() + " could not reach the marked area");
			return true;
		}
		if (!m_Task.m_bPatrolEstablished)
		{
			if (patrol)
				run.Log(string.Format("Patrol established, joining maximum outside %1 m, speed %2 km/h, lead %3 m, minimum side %4 m", Math.Ceil(m_Task.m_fJoinOutside), m_fSpeed, patrol.m_fLead, patrol.m_fMinSide));
			else
				run.Log(string.Format("%1 established, radius %2 m", Describe(), m_fCircleRadius));
			m_Task.m_bPatrolEstablished = true;
			dt = 0;
		}
		if (patrol)
		{
			m_Task.m_fMaxOutside = Math.Max(m_Task.m_fMaxOutside, outside);
			if (m_fSize >= patrol.m_fMinSide)
				m_Task.m_fHeldOutside = Math.Max(m_Task.m_fHeldOutside, outside);
		}
		m_Task.m_fStationSeconds += dt;
		if (m_Task.m_fStationSeconds >= m_Task.m_fSeconds)
			return Complete(run);
		if (m_Task.m_SideProfile)
			UpdateSide(run);
		else if (outside <= 0)
			Search(run);
		return false;
	}

	protected bool Complete(R3D_AirMissionRun run)
	{
		StopSide();
		run.m_fSpeedKmh = m_Profile.m_fSpeedKmh;
		run.Log(string.Format("%1 complete, %2 s on station", Describe(), Math.Round(m_Task.m_fStationSeconds)));
		m_Task.m_bPatrolEstablished = false;
		if (m_Task.m_eTask == R3D_EFlightTask.PATROL)
			run.Log(string.Format("Patrol maximum outside the square: %1 m on station, %2 m joining", Math.Ceil(m_Task.m_fMaxOutside), Math.Ceil(m_Task.m_fJoinOutside)));
		return true;
	}
}
