//! Arma Reforger Game Master. One timed task at a waypoint, on the server. Keep the task alive even if
//! its marker is deleted while the pilot is finishing a turn. The next mission tick can then cancel it.
class R3D_AirAction_Station : R3D_AirAction
{
	ref R3D_FlightTask m_Task;
	R3D_FlightProfile m_Profile;

	protected vector m_vCentre;
	protected float m_fSpeed;
	protected float m_fSize;
	protected float m_fLast;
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

	float Speed()
	{
		if (m_Task.m_fSpeedKmh > 0)
			return m_Task.m_fSpeedKmh;
		return m_Profile.m_fSpeedKmh;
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
		if (!resume && m_vCentre == p && m_fSpeed == Speed() && m_fSize == size)
			return;
		m_vCentre = p;
		m_fSize = size;
		m_fSpeed = Speed();
		m_bJoining = m_Task.Outside(run.GetAircraft().GetOrigin()) > 0;
		if (m_bJoining)
			run.GetAutopilot().EngageRoute({p}, m_fSpeed);
		else
			FlyCircuit(run);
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

		// Leave a turn radius and two seconds of travel at the edges, while keeping the four
		// legs at least half the chosen side long. Start at a corner ahead of the aircraft.
		float speed = m_fSpeed / ap.EasFactor();
		float margin = ap.TurnRadius(speed) + speed / 3.6 * 2;
		float inset = Math.Min(margin, m_fSize * 0.25);
		float half = m_fSize * 0.5 - inset;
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
		ap.EngageRoute(points, m_fSpeed, true);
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
		m_fNextSearch = m_Task.m_fStationSeconds + 30;
		run.Log(Describe() + " found a match inside the area");
	}

	override void Stop(R3D_AirMissionRun run)
	{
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
		if (m_Task.m_bEngaging)
		{
			// Check the live marker before each step, including after a move or resize.
			if (!expired && m_Pass && m_Pass.StillEligible() && !m_Pass.Update(run))
				return false;
			if (!EndPass(run))
				return false;
			if (!expired)
			{
				run.Log(Describe() + " resuming after Engage");
				SetCourse(run, true);
				return false;
			}
		}
		if (expired)
			return Complete(run);
		if (m_bRefresh)
			SetCourse(run);
		float outside = m_Task.Outside(run.GetAircraft().GetOrigin());
		if (m_bJoining)
		{
			// Transit to a moved marker is not time on station.
			if (outside > 0)
				return false;
			FlyCircuit(run);
			dt = 0;
		}
		m_Task.m_fStationSeconds += dt;
		if (m_Task.m_eTask == R3D_EFlightTask.PATROL)
			m_Task.m_fMaxOutside = Math.Max(m_Task.m_fMaxOutside, outside);
		if (m_Task.m_fStationSeconds >= m_Task.m_fSeconds)
			return Complete(run);
		if (outside <= 0)
			Search(run);
		return false;
	}

	protected bool Complete(R3D_AirMissionRun run)
	{
		run.Log(string.Format("%1 complete, %2 s on station", Describe(), Math.Round(m_Task.m_fStationSeconds)));
		if (m_Task.m_eTask == R3D_EFlightTask.PATROL)
			run.Log(string.Format("Patrol maximum outside the square: %1 m", Math.Ceil(m_Task.m_fMaxOutside)));
		return true;
	}
}
