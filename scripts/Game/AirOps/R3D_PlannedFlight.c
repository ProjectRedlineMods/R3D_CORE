//! AI flights ordered for an aircraft that is already in the world (Arma Reforger), above all by a game master: from where it
//! is parked it starts up, taxies out, takes off, does its tasks, comes back, lands and taxies to the place it left. The
//! aircraft stays afterwards. Built on air missions (R3D_AirMissionEntity) and the airfield data. Server only.

enum R3D_EFlightTask
{
	FLY_OVER,		//!< a point on the way
	ORBIT,			//!< circle it for a time
	ATTACK,			//!< an attack on it or on a target near it
	DROP_SUPPLIES,
	DROP_WEAPONS,
	DROP_TROOPS,
	TAXI_VIA,		//!< on the ground, before takeoff: taxi over the taxiway point nearest to it
	TAKEOFF_FROM,	//!< on the ground: take off from the runway end nearest to it
	PARK,			//!< at the end: land at the airfield nearest to it and park there
	PATROL			//!< fly a circuit inside a square
}

enum R3D_EFlightState
{
	READY,		//!< nothing ordered yet
	OUTBOUND,	//!< from starting up to the last task
	RETURNING,	//!< tasks done or called off, on the way home
	HOME,		//!< parked where it started
	STOPPED		//!< over, but not at home
}

//! One thing to do
class R3D_FlightTask
{
	protected static const float DEFAULT_RADIUS = 2500;

	R3D_EFlightTask m_eTask;
	vector m_vPosition;
	float m_fHeight;		// metres above the ground there; 0: the aircraft's usual height for it
	float m_fSpeedKmh;		// 0: the aircraft's usual speed for it
	float m_fSeconds = 120;	// time on station for ORBIT and PATROL
	float m_fRadius = DEFAULT_RADIUS;	// metres from a circle's centre
	ref R3D_FlightProfile m_SideProfile;	// only for a side orbit, including a fixed point Attack
	float m_fAreaSize = 8000;	// PATROL: full side of the square, metres
	bool m_bEngage;			// opt in on this task only
	float m_fStationSeconds;	// time already flown on station
	ref R3D_PatrolPlan m_Patrol;	// server plan, recalculated after a move or resize
	bool m_bPatrolEstablished;	// shared station clock for Patrol and Loiter
	float m_fJoinOutside;	// inbound leg and acquisition, never station samples
	float m_fMaxOutside;	// PATROL: established pattern only
	float m_fHeldOutside;	// same, only while the side meets the minimum (including edits)
	bool m_bMissedStation;	// unable to reach a moved or resized area
	bool m_bEngaging;
	int m_iPasses;			// ATTACK; 0: as the aircraft's profile has it
	int m_iAttack;			// which of the profile's attacks or side system choices
	int m_iTarget = -1;		// ATTACK: R3D_EAirAttackTarget; -1: as the profile has it
	float m_fHeading = -1;	// ATTACK and drops: direction of the run, degrees; -1: chosen
	bool m_bDone;
	int m_iLastWaypoint;	// of the mission flown now
	R3D_EditableFlightPointComponent m_Point;	// the game master's marker for it

	// The first order keeps the caller's live handle. A repeated order copies
	// only the settings, never a marker or progress from the other flight.
	protected bool m_bAssigned;

	R3D_FlightTask Assign()
	{
		if (!m_bAssigned)
		{
			m_bAssigned = true;
			return this;
		}
		R3D_FlightTask copy = new R3D_FlightTask();
		copy.m_bAssigned = true;
		copy.m_eTask = m_eTask;
		copy.m_vPosition = m_vPosition;
		copy.m_fHeight = m_fHeight;
		copy.m_fSpeedKmh = m_fSpeedKmh;
		copy.m_fSeconds = m_fSeconds;
		copy.m_fRadius = m_fRadius;
		copy.m_SideProfile = m_SideProfile;
		copy.m_fAreaSize = m_fAreaSize;
		copy.m_bEngage = m_bEngage;
		copy.m_iPasses = m_iPasses;
		copy.m_iAttack = m_iAttack;
		copy.m_iTarget = m_iTarget;
		copy.m_fHeading = m_fHeading;
		return copy;
	}

	//! Says how it gets to the runway or where it ends, not something to do in the air
	bool IsGround()
	{
		return m_eTask == R3D_EFlightTask.TAXI_VIA || m_eTask == R3D_EFlightTask.TAKEOFF_FROM || m_eTask == R3D_EFlightTask.PARK;
	}

	bool IsDrop()
	{
		return m_eTask == R3D_EFlightTask.DROP_SUPPLIES || m_eTask == R3D_EFlightTask.DROP_WEAPONS || m_eTask == R3D_EFlightTask.DROP_TROOPS;
	}

	//! Markers can change aircraft before an entry order is submitted. Scripted orders
	//! arrive without a marker, so the planner also binds the actual aircraft profile.
	void ConfigureStation(notnull R3D_FlightProfile profile)
	{
		if (m_eTask != R3D_EFlightTask.ORBIT && m_eTask != R3D_EFlightTask.ATTACK)
			return;
		if (profile.HasSideOrbit())
		{
			if (!m_SideProfile && (m_fRadius == DEFAULT_RADIUS || m_fRadius <= 0))
				m_fRadius = profile.m_aSideRadii[0];
			m_SideProfile = profile;
		}
		else if (m_SideProfile)
		{
			m_SideProfile = null;
			m_fRadius = DEFAULT_RADIUS;
			m_iAttack = 0;
		}
	}

	bool IsCircle()
	{
		return m_eTask == R3D_EFlightTask.ORBIT || (m_eTask == R3D_EFlightTask.ATTACK && m_SideProfile);
	}

	bool IsStation()
	{
		return IsCircle() || m_eTask == R3D_EFlightTask.PATROL;
	}

	float StationAltitude(R3D_FlightProfile profile)
	{
		float height = m_fHeight;
		if (height <= 0 && m_SideProfile)
			height = m_SideProfile.m_fSideHeight;
		if (height <= 0)
			height = profile.m_fHeight;
		return Math.Max(0, GetGame().GetWorld().GetSurfaceY(m_vPosition[0], m_vPosition[2])) + height;
	}

	bool StationFits()
	{
		if (IsCircle())
			return R3D_PlannedFlight.InFlightBounds(m_vPosition, m_fRadius);
		return R3D_PlannedFlight.InFlightBounds(m_vPosition, m_fAreaSize * 0.5);
	}

	//! Horizontal distance beyond the task boundary, including at a corner.
	float Outside(vector pos)
	{
		if (IsCircle())
			return Math.Max(0, vector.DistanceXZ(pos, m_vPosition) - m_fRadius);
		vector d = pos - m_vPosition;
		float x = Math.Max(0, Math.AbsFloat(d[0]) - m_fAreaSize * 0.5);
		float z = Math.Max(0, Math.AbsFloat(d[2]) - m_fAreaSize * 0.5);
		return Math.Sqrt(x * x + z * z);
	}
}

class R3D_PlannedFlight
{
	protected static ref array<ref R3D_PlannedFlight> s_aAll = {};
	protected static int s_iNext;

	protected static const float FINAL_LENGTH = 9000;	// metres before the runway it is lined up for the landing
	protected static const float FINAL_HEIGHT = 480;	// metres above it there
	protected static const float DROP_RUN_IN = 4500;	// metres before a drop zone
	protected static const float HOME_REACH = 25;		// metres: parked at home
	protected static const int HOME_TRIES = 3;

	protected IEntity m_Aircraft;
	protected R3D_AutopilotComponent m_AP;
	protected ref R3D_FlightProfile m_Profile;
	protected R3D_AirMissionEntity m_Mission;
	protected ref array<ref R3D_FlightTask> m_aTasks = {};
	protected ref array<ref R3D_FlightTask> m_aPending = {};	// Ctrl placements during a flight
	protected ref array<int> m_aDropExits = {};	// waypoints that finish the drop and close the ramp
	protected string m_sAirfield;	// home
	protected ref array<ref R3D_AirfieldData> m_aHomeFields = {};
	protected string m_sPlace;		// its taxi node there
	protected vector m_vHome;
	protected float m_fHomeHeading;
	protected vector m_vDeparture;
	protected float m_fDepartureHeading;
	protected bool m_bFromEntry;
	protected string m_sFaction;
	protected ref array<IEntity> m_aCrew = {};
	protected ref array<IEntity> m_aTroops = {};
	protected ResourceName m_sSquad;
	protected ResourceName m_sPallet;
	protected bool m_bAway;			// came from off the map: goes back out and is gone
	protected bool m_bSpawned;		// just made, in the air
	protected ref R3D_FlightTask m_Park;	// the PARK task its home was taken from
	protected string m_sRunway;		// asked for, takeoff; empty: chosen
	protected R3D_EFlightState m_eState;
	protected int m_iHomeTries;
	protected string m_sWhy;		// how it ended
	protected bool m_bReplan;		// tasks changed: a new route as soon as it is between tasks
	protected bool m_bParkLocked;
	protected bool m_bRecall;		// called back while it could not turn round yet
	protected int m_iPlayer;		// who ordered it and hears of it
	protected ref ScriptInvoker m_OnState = new ScriptInvoker();

	//------------------------------------------------------------------------------------------------
	static R3D_PlannedFlight Find(IEntity aircraft)
	{
		foreach (R3D_PlannedFlight f : s_aAll)
		{
			if (aircraft && f.m_Aircraft == aircraft)
				return f;
		}
		return null;
	}

	//! An aircraft the AI can be ordered to fly
	static bool CanFly(IEntity aircraft)
	{
		return aircraft && aircraft.FindComponent(R3D_AutopilotComponent) && aircraft.FindComponent(ADM_AirplaneInput);
	}

	//! Server: order a flight. "" when it is on its way, else why not.
	static string Order(IEntity aircraft, notnull array<ref R3D_FlightTask> tasks, string runway = "", string faction = "", int playerId = 0)
	{
		if (!Replication.IsServer())
			return "Only the server orders flights";
		if (!CanFly(aircraft))
			return "This aircraft has no autopilot";
		if (tasks.IsEmpty())
			return "Give it a flight task first";
		R3D_PlannedFlight flight = FindOrMake(aircraft);
		if (flight.IsUnderWay())
			return "It is flying already";
		foreach (R3D_FlightTask t : tasks)
			flight.AddTask(t);
		flight.SetRunway(runway);
		return flight.Start(playerId, faction);
	}

	//! The mod accepts movement beyond the map. This limit is separate from
	//! the map edge, and does not guarantee that a particular leg is reachable.
	static bool InFlightBounds(vector p, float radius = 0)
	{
		vector low, high;
		GetGame().GetWorld().GetBoundBox(low, high);
		float room = R3D_NwkPlaneMovementComponent.MAP_MARGIN - radius;
		return p[0] >= low[0] - room && p[0] <= high[0] + room && p[2] >= low[2] - room && p[2] <= high[2] + room
			&& p[1] <= R3D_NwkPlaneMovementComponent.MAX_HEIGHT;
	}

	//! The autopilot needs a second point to fly through the first one.
	static vector Extension(vector point, vector dir)
	{
		float distance = 5000;
		while (distance > 1 && !InFlightBounds(point + dir * distance))
			distance *= 0.5;
		return point + dir * distance;
	}

	//! Server: an aircraft appears in the air at `from` (off the map, say), does its tasks and leaves the way it came, or
	//! lands when one of them is PARK. "" when it is on its way, else why not.
	static string Call(ResourceName prefab, vector from, notnull array<ref R3D_FlightTask> tasks, string faction = "", int loadout = -1, int playerId = 0)
	{
		if (!Replication.IsServer())
			return "Only the server orders flights";
		if (!InFlightBounds(from))
			return "The entry is too far outside the map. Move it closer.";
		Resource res = Resource.Load(prefab);
		if (tasks.IsEmpty() || !res || !res.IsValid())
			return "This aircraft cannot be called in";
		// Keep the entry point and distance the game master chose. A parking point can come first.
		R3D_FlightTask first;
		foreach (R3D_FlightTask next : tasks)
		{
			if (!next.IsGround())
			{
				first = next;
				break;
			}
		}
		if (!first)
			return "Give it a flight task first";
		vector dir = first.m_vPosition - from;
		dir[1] = 0;
		if (dir.Length() < 1)
			dir = "0 0 1";
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(Vector(dir.ToYaw(), 0, 0), sp.Transform);
		sp.Transform[3] = from;
		IEntity aircraft = GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), sp);
		if (!aircraft)
			return "This aircraft cannot be called in";
		string why = "This aircraft has no autopilot";
		array<IEntity> crew = {};
		if (CanFly(aircraft))
		{
			// A new entry needs fuel before HotStart starts the engines.
			R3D_AircraftSetup.FillTanks(aircraft);
			if (loadout >= 0)
			{
				why = R3D_AircraftSetup.SetLoadout(aircraft, R3D_FlightProfiles.For(prefab), loadout);
				if (!why.IsEmpty())
				{
					SCR_EntityHelper.DeleteEntityAndChildren(aircraft);
					return why;
				}
			}
			R3D_PlannedFlight flight = FindOrMake(aircraft);
			flight.m_bAway = true;
			flight.m_bSpawned = true;
			flight.m_vHome = from;
			flight.m_fHomeHeading = dir.ToYaw();
			foreach (R3D_FlightTask t : tasks)
			{
				R3D_FlightTask assigned = flight.AddTask(t);
				if (assigned.m_Point)
					assigned.m_Point.SetAircraft(aircraft);
			}
			why = flight.Start(playerId, faction);
			crew = flight.m_aCrew;
		}
		if (!why.IsEmpty())
			R3D_AirCrew.Remove(crew, aircraft);
		return why;
	}

	static R3D_PlannedFlight FindOrMake(notnull IEntity aircraft)
	{
		R3D_PlannedFlight flight = Find(aircraft);
		if (flight)
			return flight;
		flight = new R3D_PlannedFlight();
		flight.m_Aircraft = aircraft;
		s_aAll.Insert(flight);
		GetGame().GetCallqueue().CallLater(flight.Tick, 1000, true);
		return flight;
	}

	//! One more thing to do, after the others; also while it flies
	R3D_FlightTask AddTask(notnull R3D_FlightTask task)
	{
		if (task.m_eTask == R3D_EFlightTask.PARK || task.m_eTask == R3D_EFlightTask.TAKEOFF_FROM)
		{
			R3D_FlightTask previous = FindTask(task.m_eTask);
			if (previous)
			{
				RemovePoint(previous);
				m_aTasks.RemoveItemOrdered(previous);
			}
		}
		if (!task.IsGround())
			m_bRecall = false;
		R3D_FlightTask assigned = task.Assign();
		if (m_Profile)
			assigned.ConfigureStation(m_Profile);
		m_aTasks.Insert(assigned);
		m_bReplan = true;
		return assigned;
	}

	//! A plain click replaces the air route with the whole sequence. Fly appends it.
	string PlaceTask(notnull R3D_FlightTask task, bool queued, int playerId)
	{
		if (IsUnderWay() && task.IsGround())
		{
			if (task.m_eTask != R3D_EFlightTask.PARK)
				return "Departure is under way. Set taxi and takeoff points before launch.";
			if (m_bParkLocked)
				return "Landing or parking has started. The parking space is fixed.";
			m_iPlayer = playerId;
		}
		if (!IsUnderWay() || task.IsGround())
		{
			AddTask(task);
			return "";
		}
		m_aPending.Insert(task);
		if (!queued)
			SubmitPoints(playerId, true);
		return "";
	}

	bool HasPending() { return !m_aPending.IsEmpty(); }

	void SubmitPoints(int playerId, bool replace)
	{
		if (!HasPending())
			return;
		m_iPlayer = playerId;
		array<ref R3D_FlightTask> tasks = m_aPending;
		m_aPending = {};
		if (replace)
			ClearTasks(true);
		foreach (R3D_FlightTask task : tasks)
			AddTask(task);
		WarnStationLimits(playerId);
	}

	//! A desk can move only the sole established side orbit. Taking the same
	//! path as a GM drag preserves elapsed station time, altitude and radius.
	bool MoveSideStation(vector point, int playerId)
	{
		if (!Replication.IsServer() || m_bRecall || m_bReplan || !m_aPending.IsEmpty() || CountTasksLeft() != 1)
			return false;
		R3D_AirMissionRun run = GetRun();
		if (!run || run.IsOver() || !run.GetStation())
			return false;
		R3D_FlightTask task = run.GetStation().m_Task;
		if (!task || !task.m_SideProfile || !task.m_bPatrolEstablished || task.m_bDone || !m_aTasks.Contains(task))
			return false;
		if (!InFlightBounds(point, task.m_fRadius))
			return false;
		task.m_vPosition = point;
		if (task.m_Point && task.m_Point.GetOwner())
		{
			IEntity marker = task.m_Point.GetOwner();
			marker.SetOrigin(point);
			marker.Update();
			task.m_Point.SettingsChanged(playerId);
		}
		else
			TaskChanged(task, playerId);
		return true;
	}

	//! Its place or settings changed
	void TaskChanged(notnull R3D_FlightTask task, int playerId = 0)
	{
		if (task.m_bDone || m_aPending.Contains(task))
			return;
		R3D_AirMissionRun run = GetRun();
		if (task.IsStation() && IsUnderWay())
		{
			// One Save can change time, size and speed. Check the final settings once.
			GetGame().GetCallqueue().Remove(WarnStationLimits);
			GetGame().GetCallqueue().CallLater(WarnStationLimits, 1, false, playerId);
		}
		if (task.IsStation() && run && run.GetStation() && run.GetStation().m_Task == task)
		{
			run.GetStation().Refresh();
			return;
		}
		m_bReplan = true;
	}

	void RemoveTask(R3D_FlightTask task)
	{
		if (task && m_aPending.Contains(task))
		{
			m_aPending.RemoveItemOrdered(task);
			return;
		}
		if (!task || !m_aTasks.Contains(task))
			return;
		if (task.IsStation())
			CancelStation(task);
		if (!task.m_bDone)
			m_bReplan = true;
		m_aTasks.RemoveItemOrdered(task);
		if (!task.IsGround() && m_eState == R3D_EFlightState.OUTBOUND && CountTasksLeft() == 0)
			Recall();
		if (!IsUnderWay() && m_aTasks.IsEmpty())
			Clear();
	}

	//! Everything not done yet is called off (it goes on with what is added next, or comes home)
	void ClearTasks(bool keepGround = false)
	{
		CancelStation();
		foreach (R3D_FlightTask pending : m_aPending)
			RemovePoint(pending);
		m_aPending.Clear();
		array<ref R3D_FlightTask> old = m_aTasks;
		m_aTasks = {};
		m_bReplan = true;
		foreach (R3D_FlightTask t : old)
		{
			if (keepGround && t.IsGround() && !t.m_bDone)
				m_aTasks.Insert(t);
			else
				RemovePoint(t);
		}
	}

	//! Stop the action as soon as the order is removed. CanTurn waits for the pilot before replanning.
	protected void CancelStation(R3D_FlightTask task = null)
	{
		R3D_AirMissionRun run = GetRun();
		if (!run || !run.GetStation() || !m_Aircraft || !m_AP)
			return;
		if (!task || run.GetStation().m_Task == task)
			run.GetStation().Cancel(run);
	}

	protected static void RemovePoint(notnull R3D_FlightTask t)
	{
		R3D_EditableFlightPointComponent point = t.m_Point;
		t.m_Point = null;
		if (point)
			point.RemoveMarker();
	}

	int CountTasksLeft()
	{
		int left;
		foreach (R3D_FlightTask t : m_aTasks)
		{
			if (!t.m_bDone && !t.IsGround())
				left++;
		}
		return left;
	}

	void SetRunway(string runway)
	{
		m_sRunway = runway;
	}

	string GetRunway() { return m_sRunway; }

	//! Server: off it goes with its tasks. "" or why not.
	string Start(int playerId = 0, string faction = "")
	{
		if (!Replication.IsServer())
			return "Only the server orders flights";
		if (IsUnderWay())
			return "It is flying already";
		if (CountTasksLeft() == 0)
			return "Give it a flight task first";
		m_iPlayer = playerId;
		string why = Begin(faction);
		if (!why.IsEmpty())
			Clear();
		return why;
	}

	bool IsUnderWay()
	{
		return m_eState == R3D_EFlightState.OUTBOUND || m_eState == R3D_EFlightState.RETURNING;
	}

	R3D_EFlightState GetState() { return m_eState; }
	IEntity GetAircraft() { return m_Aircraft; }
	string GetEndReason() { return m_sWhy; }

	string GetAircraftName()
	{
		if (m_Profile)
			return m_Profile.m_sDisplayName;
		return "";
	}

	//! (R3D_PlannedFlight flight): the state changed
	ScriptInvoker GetOnState() { return m_OnState; }

	R3D_AirMissionRun GetRun()
	{
		if (m_Mission)
			return m_Mission.GetRun();
		return null;
	}

	//------------------------------------------------------------------------------------------------
	protected string Begin(string faction)
	{
		Vehicle vehicle = Vehicle.Cast(m_Aircraft);
		if (vehicle && vehicle.GetPilot() && SCR_PossessingManagerComponent.GetPlayerIdFromControlledEntity(vehicle.GetPilot()) > 0)
			return "A player is at the controls";
		if (IsDestroyed())
			return "The aircraft is destroyed";
		m_AP = R3D_AutopilotComponent.Cast(m_Aircraft.FindComponent(R3D_AutopilotComponent));
		if (!m_AP)
			return "This aircraft has no autopilot";
		// An ordinary mission reserves the aircraft before its first autopilot command.
		if (m_AP.IsNoBoarding() || m_AP.GetMode() != R3D_EAutopilotMode.OFF)
			return "Another flight is using this aircraft. Wait until it has stopped.";
		m_Profile = R3D_FlightProfiles.For(R3D_FlightProfiles.PrefabOf(m_Aircraft));
		m_sFaction = faction;
		if (m_sFaction.IsEmpty())
			m_sFaction = SideOf(m_Aircraft);
		if (m_sFaction.IsEmpty())
			m_sFaction = m_Profile.m_sFaction;
		string why;
		m_Park = null;
		m_bParkLocked = false;
		foreach (R3D_FlightTask task : m_aTasks)
		{
			if (task.m_Point)
				task.m_Point.SyncPosition();
		}
		if (!m_bAway)
			why = SetHome(m_Aircraft.GetOrigin(), m_Aircraft.GetTransformAxis(2).ToYaw());
		if (!why.IsEmpty())
			return why;
		m_vDeparture = m_vHome;
		m_fDepartureHeading = m_fHomeHeading;
		m_bFromEntry = m_bAway;
		m_aCrew.Clear();
		m_aTroops.Clear();
		m_sSquad = "";
		m_sPallet = "";
		m_iHomeTries = 0;
		m_sWhy = "";
		m_bRecall = false;
		why = Launch(true);
		if (!why.IsEmpty())
			return why;
		R3D_AircraftSetup.KeepCrewSeated(m_Aircraft);
		// Departure actions are now committed. Retire their editable markers.
		foreach (R3D_FlightTask ground : m_aTasks)
		{
			if (ground.IsGround() && ground.m_eTask != R3D_EFlightTask.PARK)
			{
				ground.m_bDone = true;
				RemovePoint(ground);
			}
		}
		SetState(R3D_EFlightState.OUTBOUND);
		WarnStationLimits(m_iPlayer);
		GetGame().GetCallqueue().Remove(Tick);
		GetGame().GetCallqueue().CallLater(Tick, 1000, true);
		return "";
	}

	protected bool IsDestroyed()
	{
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.Cast(m_Aircraft.FindComponent(SCR_DamageManagerComponent));
		return damage && damage.GetState() == EDamageState.DESTROYED;
	}

	static string SideOf(IEntity aircraft)
	{
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.GetEditableEntity(aircraft);
		if (editable && editable.GetFaction())
			return editable.GetFaction().GetFactionKey();
		return "";
	}

	//! The first one of a kind that is not done
	protected R3D_FlightTask FindTask(R3D_EFlightTask kind)
	{
		foreach (R3D_FlightTask t : m_aTasks)
		{
			if (!t.m_bDone && t.m_eTask == kind)
				return t;
		}
		return null;
	}

	//! A PARK task: that is where it comes back to
	protected string SetPark()
	{
		R3D_FlightTask park = FindTask(R3D_EFlightTask.PARK);
		if (!park && !m_Park)
			return "";
		vector destination = m_vDeparture;
		float heading = m_fDepartureHeading;
		if (park)
		{
			destination = park.m_vPosition;
			if (park.m_fHeading >= 0)
				heading = park.m_fHeading;
			if (park == m_Park && vector.DistanceXZ(destination, m_vHome) < 1 && heading == m_fHomeHeading)
				return "";
		}
		else if (m_bFromEntry)
		{
			FreePlace();
			m_sAirfield = "";
			m_Park = null;
			m_bAway = true;
			m_vHome = m_vDeparture;
			m_fHomeHeading = m_fDepartureHeading;
			return "";
		}
		string why = SetHome(destination, heading, true);
		if (!why.IsEmpty())
			return why;
		m_Park = park;
		m_bAway = false;
		return "";
	}

	// Model bounds are relative to the pivot. Leave room for the longer end
	// even when two aircraft are parked on different headings.
	protected static float ParkingRadius(IEntity vehicle)
	{
		vector low, high;
		vehicle.GetBounds(low, high);
		return Math.Max(Math.Max(Math.AbsFloat(low[0]), Math.AbsFloat(high[0])),
			Math.Max(Math.AbsFloat(low[2]), Math.AbsFloat(high[2]))) + 1;
	}

	protected vector m_vParkingCheck;
	protected float m_fParkingRadius;
	protected bool m_bParkingBlocked;
	protected bool m_bVehicleFound;

	protected bool CheckVehicle(IEntity entity)
	{
		if (!Vehicle.Cast(entity) || entity == m_Aircraft || entity.GetRootParent() == m_Aircraft)
			return true;
		vector pos = entity.GetOrigin();
		if (Math.AbsFloat(pos[1] - m_vParkingCheck[1]) > 10)
			return true;
		if (vector.DistanceXZ(pos, m_vParkingCheck) >= m_fParkingRadius + ParkingRadius(entity))
			return true;
		m_bVehicleFound = true;
		return false;
	}

	protected bool ParkingFree(vector pos)
	{
		m_fParkingRadius = ParkingRadius(m_Aircraft);
		foreach (R3D_PlannedFlight other : s_aAll)
		{
			if (other == this || !other.IsUnderWay() || !other.m_Aircraft || other.m_bAway)
				continue;
			if (vector.DistanceXZ(pos, other.m_vHome) < m_fParkingRadius + ParkingRadius(other.m_Aircraft))
				return false;
		}
		m_vParkingCheck = pos;
		m_vParkingCheck[1] = Ground(pos);
		m_bVehicleFound = false;
		GetGame().GetWorld().QueryEntitiesBySphere(m_vParkingCheck, m_fParkingRadius + 60, CheckVehicle, null, EQueryEntitiesFlags.STATIC | EQueryEntitiesFlags.DYNAMIC);
		return !m_bVehicleFound;
	}

	//! Recheck at the actual handover, including rolling runway exits.
	static bool CanTaxiTo(IEntity aircraft, string node)
	{
		R3D_PlannedFlight flight = Find(aircraft);
		if (!flight || node != flight.m_sPlace)
			return true;
		flight.m_bParkingBlocked = !flight.ParkingFree(flight.m_vHome);
		return !flight.m_bParkingBlocked;
	}

	//! This is where it comes back to
	protected string SetHome(vector pos, float heading, bool moved = false)
	{
		R3D_AirfieldData best = GetFieldAt(pos);
		if (!best)
		{
			if (moved)
				return "There is no airfield at the parking place";
			return "There is no airfield here that AI aircraft know";
		}
		if (moved && !R3D_AirMissionEntity.FindRunway(best.m_sName, ""))
			return "No landing runway at the destination";
		if (!ParkingFree(pos))
			return "The parking space is occupied or reserved. Choose a clear spot.";
		if (!moved && !m_sRunway.IsEmpty() && !best.FindRunway(m_sRunway))
			return "No runway " + m_sRunway + " here";

		// Install the new pair before giving up the old reservation.
		string name;
		while (name.IsEmpty() || best.FindNode(name) >= 0 || best.FindSpot(name))
		{
			s_iNext++;
			name = "Place " + s_iNext;
		}
		if (!best.AddPlace(name, pos, heading, m_AP.GetSpan(), m_AP.GetGroundTurnRadius(), this))
		{
			if (moved)
				return "No taxiway leads to the parking place";
			return "No taxiway leads to where it stands";
		}
		FreePlace();
		m_aHomeFields.Insert(best);
		m_sPlace = name;
		m_sAirfield = best.m_sName;
		m_vHome = pos;
		m_fHomeHeading = heading;
		return "";
	}

	//! The airfield with this flight's place in it (the list is made anew when airfield markers come or go)
	R3D_AirfieldData GetHomeField()
	{
		R3D_AirfieldData af = R3D_Airfields.Find(m_sAirfield);
		if (af && !af.OwnsPlace(m_sPlace, this))
		{
			if (!af.AddPlace(m_sPlace, m_vHome, m_fHomeHeading, m_AP.GetSpan(), m_AP.GetGroundTurnRadius(), this))
				return null;
			m_aHomeFields.Insert(af);
		}
		return af;
	}

	//! Marker rebuilds can temporarily hide registered fields with the same name.
	protected void FreePlace()
	{
		foreach (R3D_AirfieldData af : m_aHomeFields)
			af.RemovePlace(m_sPlace, this);
		m_aHomeFields.Clear();
	}

	//------------------------------------------------------------------------------------------------
	// The route

	protected R3D_AirWaypoint AddPoint(string name, vector pos, float altitude, float speedKmh)
	{
		R3D_AirWaypoint wp = new R3D_AirWaypoint();
		wp.m_sName = name;
		wp.m_vPosition = m_Mission.CoordToLocal(pos);
		wp.m_eAltRef = R3D_EAirAltRef.ASL;
		wp.m_fAltitude = altitude;
		wp.m_fSpeedKmh = speedKmh;
		wp.m_aActions = {};
		m_Mission.m_aWaypoints.Insert(wp);
		return wp;
	}

	protected static float Ground(vector p)
	{
		return Math.Max(GetGame().GetWorld().GetSurfaceY(p[0], p[2]), 0);
	}

	//! A mission for what is ahead: all tasks and the way home, or only that. "" when it is flying.
	protected string Launch(bool withTasks)
	{
		// Build and validate before handing over the autopilot. A rejected
		// destination must never strand a flight that already has a return route.
		R3D_AirMissionEntity previous = m_Mission;
		array<int> exits = m_aDropExits;
		m_aDropExits = {};
		m_bReplan = false;
		string why = BuildRoute(withTasks);
		bool fill;
		if (why.IsEmpty() && withTasks && m_Mission.m_bStartOnGround)
		{
			// Budget the fill now, but leave the tanks alone if crew or cargo
			// setup fails. Replanning a taxi or returning never adds fuel.
			Physics ph = m_Aircraft.GetPhysics();
			fill = !IsUnderWay() && !m_bSpawned && ph && ph.GetVelocity().Length() < 1
				&& !R3D_AircraftSetup.HasFuelSetting(m_Aircraft) && !R3D_AirCrew.HasPlayerAboard(m_Aircraft);
			float litres;
			if (AtReturnReserve(litres, true, fill))
			{
				why = "Too little fuel for the return. Refuel before takeoff.";
				if (HasStationTask())
					why = "Too little fuel for the return. Maximum time on station is 0:00. Refuel before takeoff.";
			}
		}
		if (!why.IsEmpty())
		{
			RemoveMission();
			m_Mission = previous;
			m_aDropExits = exits;
			return why;
		}
		if (previous)
		{
			if (previous.GetRun())
				previous.GetRun().Finish("new orders", false);
			SCR_EntityHelper.DeleteEntityAndChildren(previous);
		}
		m_Mission.SetName("R3D_Flight_" + m_sPlace);
		int crewBefore = m_aCrew.Count();
		int troopsBefore = m_aTroops.Count();
		string started = m_Mission.StartMission();
		if (started.IsEmpty())
		{
			if (fill)
				R3D_AircraftSetup.FillTanks(m_Aircraft);
			m_bSpawned = false;
		}
		else
		{
			RemoveNewOccupants(m_aCrew, crewBefore);
			RemoveNewOccupants(m_aTroops, troopsBefore);
			// Load accepted a pallet only for an empty hold on this departure.
			if (!m_Mission.m_sCargoPrefab.IsEmpty())
			{
				R3D_AircraftCargoComponent hold = R3D_AircraftCargoComponent.Find(m_Aircraft);
				if (hold && hold.GetCargo())
				{
					IEntity pallet = hold.ReleaseCargo();
					if (pallet)
						SCR_EntityHelper.DeleteEntityAndChildren(pallet);
				}
			}
		}
		return started;
	}

	protected static void RemoveNewOccupants(array<IEntity> people, int before)
	{
		for (int i = people.Count() - 1; i >= before; i--)
		{
			IEntity who = people[i];
			people.RemoveOrdered(i);
			if (who && SCR_PossessingManagerComponent.GetPlayerIdFromControlledEntity(who) <= 0)
				SCR_EntityHelper.DeleteEntityAndChildren(who);
		}
	}

	protected string BuildRoute(bool withTasks)
	{
		m_Mission = R3D_AirMissionEntity.Cast(GetGame().SpawnEntity(R3D_AirMissionEntity, GetGame().GetWorld()));
		if (!m_Mission)
			return "The flight could not be set up";
		if (m_sPlace.IsEmpty())
		{
			s_iNext++;
			m_sPlace = "Entry " + s_iNext;
		}
		m_Mission.m_sAircraft = R3D_FlightProfiles.PrefabOf(m_Aircraft);
		m_Mission.m_UseAircraft = m_Aircraft;
		m_Mission.m_Planned = this;
		m_Mission.m_FlightCrew = m_aCrew;
		m_Mission.m_FlightTroops = m_aTroops;
		m_Mission.m_bKeepAircraft = true;
		m_Mission.m_bDespawnAtEnd = false;
		m_Mission.m_sFaction = m_sFaction;
		m_Mission.m_bCrewJoinsFaction = true;
		m_Mission.m_sCrewPrefab = m_Profile.m_sCrewPrefab;
		m_Mission.m_fSpeedKmh = m_Profile.m_fSpeedKmh;
		m_Mission.m_fMaxSeconds = 0;
		m_Mission.m_fDropOffset = 400;
		m_Mission.m_eStart = R3D_EAirMissionStart.MANUAL;
		m_Mission.m_aWaypoints = {};

		vector from = m_Aircraft.GetOrigin();
		bool ground = from[1] - Ground(from) < 6;
		m_Mission.m_bStartOnGround = ground;
		m_Mission.m_bHotStart = m_bSpawned;
		R3D_AirWaypoint first = AddPoint("Start", from, from[1], 0);
		R3D_AirfieldData af;
		if (ground)
			af = GetFieldAt(from);	// where it leaves from; with a PARK task it comes back to another place
		if (ground && !af)
			return "Its airfield is gone";
		vector outward = m_Aircraft.GetTransformAxis(2);
		if (ground && withTasks)
		{
			R3D_AirfieldRunway rwy;
			R3D_FlightTask position = FindTask(R3D_EFlightTask.TAKEOFF_FROM);
			AddTaxi(af, first, from);
			if (position)
				rwy = RunwayAt(af, position.m_vPosition);
			else if (!m_sRunway.IsEmpty())
				rwy = af.FindRunway(m_sRunway);
			else
				rwy = af.FindTakeoffRunway(from, outward, m_AP.GetSpan());
			if (!rwy || !rwy.m_bTakeoff)
				return "No way to a runway from where it stands";
			R3D_AirAction_Takeoff takeoff = new R3D_AirAction_Takeoff();
			takeoff.m_sAirfield = af.m_sName;
			takeoff.m_sRunway = rwy.m_sName;
			first.m_aActions.Insert(takeoff);
			outward = rwy.GetDir();
			from = rwy.GetPoint(rwy.m_fLength);
		}
		if (withTasks)
		{
			bool cargoOrdered, troopsOrdered;
			foreach (R3D_FlightTask t : m_aTasks)
			{
				if (t.m_bDone || t.IsGround())
					continue;
				string why = PlanTask(t, from, outward);
				if (!why.IsEmpty())
					return why;
				t.m_iLastWaypoint = m_Mission.m_aWaypoints.Count() - 1;
				if (t.IsDrop())
				{
					if (t.m_eTask == R3D_EFlightTask.DROP_TROOPS)
					{
						if (troopsOrdered)
							return "Only one paratroop group can board per flight";
						troopsOrdered = true;
					}
					else
					{
						if (cargoOrdered)
							return "Only one cargo pallet fits per flight";
						cargoOrdered = true;
					}
					why = Load(t, ground || m_bSpawned);
					if (!why.IsEmpty())
						return why;
				}
				outward = t.m_vPosition - from;
				outward[1] = 0;
				outward.Normalize();
				from = t.m_vPosition;
			}
		}
		for (int index = 1; index < m_Mission.CountWaypoints(); index++)
		{
			if (!InFlightBounds(m_Mission.GetWaypointWorld(index)))
				return "A flight point is too far outside the map. Move the task closer.";
		}
		string parkWhy = SetPark();
		if (!parkWhy.IsEmpty())
		{
			if (!IsUnderWay() || (!withTasks && m_eState == R3D_EFlightState.RETURNING))
				return parkWhy;
			Tell(parkWhy + " Keeping the previous destination.");
			DiscardParkChange();
		}
		if (ground && !withTasks)
		{
			LockParking();
			first.m_aActions.Insert(TaxiHome());
			R3D_AirAction_Engines stop = new R3D_AirAction_Engines();
			stop.m_bOn = false;
			first.m_aActions.Insert(stop);
		}
		else if (m_bAway)
			AddLeaving();
		else
		{
			R3D_AirfieldData destination = GetHomeField();
			if (!destination)
				return "Its airfield is gone";
			if (!AddLanding(destination, from))
				return "No landing runway at the destination";
		}
		return "";
	}

	//! The airfield it stands on
	protected R3D_AirfieldData GetFieldAt(vector pos)
	{
		R3D_AirfieldData best;
		float bestDist = R3D_AirfieldData.PLACE_REACH;
		foreach (R3D_AirfieldData af : R3D_Airfields.GetAll())
		{
			string node = NearestNode(af, pos);
			if (node.IsEmpty())
				continue;
			float d = vector.DistanceXZ(af.GetNodePosition(node), pos);
			if (d >= bestDist)
				continue;
			bestDist = d;
			best = af;
		}
		return best;
	}

	//! The taxiway point nearest to a place, "" when there is none
	protected static string NearestNode(notnull R3D_AirfieldData af, vector pos)
	{
		string best;
		float bestDist = 1e12;
		if (!af.m_aTaxiNodes)
			return "";
		foreach (R3D_AirfieldTaxiNode n : af.m_aTaxiNodes)
		{
			float d = vector.DistanceXZ(n.m_vPosition, pos);
			if (n.m_bPlace || d >= bestDist)
				continue;
			bestDist = d;
			best = n.m_sName;
		}
		return best;
	}

	//! The way to the runway a game master laid out
	protected void AddTaxi(notnull R3D_AirfieldData af, notnull R3D_AirWaypoint start, vector from)
	{
		string last = NearestNode(af, from);
		if (last.IsEmpty() || vector.DistanceXZ(af.GetNodePosition(last), from) > R3D_AutopilotComponent.TAXI_REACH)
			last = "";
		foreach (R3D_FlightTask t : m_aTasks)
		{
			if (t.m_bDone || t.m_eTask != R3D_EFlightTask.TAXI_VIA)
				continue;
			string node = NearestNode(af, t.m_vPosition);
			if (node.IsEmpty() || node == last)
				continue;
			last = node;
			R3D_AirAction_Taxi taxi = new R3D_AirAction_Taxi();
			taxi.m_sAirfield = af.m_sName;
			taxi.m_sNode = node;
			start.m_aActions.Insert(taxi);
		}
	}

	//! The runway direction whose takeoff begins nearest to a place
	protected static R3D_AirfieldRunway RunwayAt(notnull R3D_AirfieldData af, vector pos)
	{
		R3D_AirfieldRunway best;
		float bestDist = 1e12;
		foreach (R3D_AirfieldRunway r : af.m_aRunways)
		{
			if (!r.m_bTakeoff || !af.FindSpotOfType(R3D_EAirfieldSpot.RUNWAY_HOLD, r.m_sName))
				continue;
			float d = vector.DistanceXZ(r.GetPoint(0), pos);
			if (d >= bestDist)
				continue;
			bestDist = d;
			best = r;
		}
		return best;
	}

	//! Back out to where it came from, and gone
	protected void AddLeaving()
	{
		// "Right here" may have spawned inside the map. Continue out on
		// the same side, with room for the arrival tolerance beyond the edge.
		vector low, high;
		GetGame().GetWorldEntity().GetWorldBounds(low, high);
		vector centre = (low + high) * 0.5;
		vector dir = m_vHome - centre;
		dir[1] = 0;
		if (dir.LengthSq() < 1)
			dir = "0 0 1";
		dir.Normalize();
		float edge = Math.Min((high[0] - centre[0]) / Math.Max(Math.AbsFloat(dir[0]), 0.0001),
			(high[2] - centre[2]) / Math.Max(Math.AbsFloat(dir[2]), 0.0001));
		vector exitPoint = centre + dir * Math.Max(vector.DistanceXZ(centre, m_vHome), edge + 1500);
		float altitude = Math.Max(m_vHome[1], Ground(exitPoint) + m_Profile.m_fHeight);
		AddPoint("Off the map", exitPoint, altitude, 0).m_aActions.Insert(new R3D_AirAction_LeaveMap());
	}

	protected R3D_AirAction_Taxi TaxiHome()
	{
		R3D_AirAction_TaxiHome taxi = new R3D_AirAction_TaxiHome();
		taxi.m_sAirfield = m_sAirfield;
		taxi.m_sNode = m_sPlace;
		taxi.m_Flight = this;
		return taxi;
	}

	//! The nearest approach to a runway long enough for the aircraft.
	protected R3D_AirfieldRunway LandingRunway(notnull R3D_AirfieldData af, vector from)
	{
		R3D_AircraftLandingProfile landing = R3D_AircraftLandingProfile.Get(R3D_FlightProfiles.PrefabOf(m_Aircraft));
		float mass;
		if (m_Aircraft.GetPhysics())
			mass = m_Aircraft.GetPhysics().GetMass();
		R3D_AirfieldRunway best;
		float bestCost = 1e12;
		foreach (R3D_AirfieldRunway r : af.m_aRunways)
		{
			if (!r.m_bLanding)
				continue;
			float cost = vector.DistanceXZ(from, r.GetPoint(-FINAL_LENGTH));
			if (landing && landing.PredictStop(mass, r.m_fLength, r.m_fTouchdownAlong) > r.m_fLength)
				cost += 100000;	// only when no other is longer
			if (cost >= bestCost)
				continue;
			bestCost = cost;
			best = r;
		}
		return best;
	}

	//! Line up, land, taxi home, engines off
	protected bool AddLanding(notnull R3D_AirfieldData af, vector from)
	{
		R3D_AirfieldRunway best = LandingRunway(af, from);
		if (!best)
			return false;
		vector entry = best.GetPoint(-FINAL_LENGTH);
		float altitude = Math.Max(Ground(best.GetPoint(0)) + FINAL_HEIGHT, Ground(entry) + 200);
		R3D_AirWaypoint wp = AddPoint("Landing", entry, altitude, 0);
		R3D_AirAction_Land land = new R3D_AirAction_Land();
		land.m_sAirfield = m_sAirfield;
		land.m_sRunway = best.m_sName;
		land.m_fTimeout = 900;	// an object made in script does not get its attributes' defaults
		wp.m_aActions.Insert(land);
		wp.m_aActions.Insert(TaxiHome());
		R3D_AirAction_Engines engines = new R3D_AirAction_Engines();
		engines.m_bOn = false;
		wp.m_aActions.Insert(engines);
		return true;
	}

	//! `from`: where it comes from; `outward`: the way it flies there
	protected string PlanTask(notnull R3D_FlightTask t, vector from, vector outward)
	{
		t.ConfigureStation(m_Profile);
		float height = t.m_fHeight;
		if (height <= 0)
			height = m_Profile.m_fHeight;
		vector p = t.m_vPosition;
		float altitude = Ground(p) + height;
		if (t.IsStation())
		{
			if (t.m_SideProfile)
			{
				if (!m_Profile.m_aSideOptions.IsIndexValid(t.m_iAttack))
					return "Choose an available side system";
				if ((t.m_eTask == R3D_EFlightTask.ATTACK || t.m_bEngage) && !m_Aircraft.FindComponent(R3D_SideMountComponent))
					return "This aircraft has no side systems installed";
				altitude = t.StationAltitude(m_Profile);
			}
			if (t.IsCircle() && t.m_fRadius <= 0)
				t.m_fRadius = 2 * m_AP.TurnRadius(m_Profile.m_fSpeedKmh);
			if (t.m_eTask == R3D_EFlightTask.PATROL && t.m_fAreaSize <= 0)
				return "Choose a patrol area size";
			if (!t.StationFits())
				return "The area extends too far outside the map. Move it closer or reduce its size.";
			R3D_AirAction_Station station = new R3D_AirAction_Station();
			station.m_Task = t;
			station.m_Profile = m_Profile;
			AddPoint(station.Describe(), p, altitude, station.Speed(m_AP)).m_aActions.Insert(station);
			return "";
		}
		switch (t.m_eTask)
		{
			case R3D_EFlightTask.FLY_OVER:
				float speed = t.m_fSpeedKmh;
				if (speed <= 0)
					speed = m_Profile.m_fSpeedKmh;
				AddPoint("Point", p, altitude, speed);
				return "";
			case R3D_EFlightTask.ATTACK:
				return AddAttack(t, from, outward);
		}
		return AddDrop(t, from, outward);
	}

	//! Load once at departure, including an entry in the air. A new route uses what is aboard.
	protected string Load(notnull R3D_FlightTask t, bool departing)
	{
		if (t.m_eTask == R3D_EFlightTask.DROP_TROOPS)
		{
			if (!departing)
			{
				R3D_ParatroopDropComponent drop = R3D_ParatroopDropComponent.Cast(m_Aircraft.FindComponent(R3D_ParatroopDropComponent));
				foreach (IEntity who : m_aTroops)
				{
					if (who && drop && drop.IsPassenger(who))
						return "";
				}
				return "No paratroopers aboard";
			}
			R3D_AirDropFaction side = R3D_AirDropCatalog.Find(m_sFaction);
			if (!side || side.m_sSquad.IsEmpty())
				return "No paratroop squad set for its faction";
			BaseCompartmentManagerComponent seats = BaseCompartmentManagerComponent.Cast(m_Aircraft.FindComponent(BaseCompartmentManagerComponent));
			R3D_ParatroopDropComponent access = R3D_ParatroopDropComponent.Cast(m_Aircraft.FindComponent(R3D_ParatroopDropComponent));
			array<BaseCompartmentSlot> all = {};
			if (seats)
				seats.GetCompartments(all);
			bool available;
			foreach (BaseCompartmentSlot seat : all)
			{
				if (seat && seat.GetType() == ECompartmentType.CARGO && !seat.GetOccupant() && access && !access.IsCrewSeat(seat))
				{
					available = true;
					break;
				}
			}
			if (!available)
				return "No passenger seat is free for the group";
			m_sSquad = side.m_sSquad;
			m_Mission.m_sTroopGroup = m_sSquad;
			m_Mission.m_iTroops = 8;
			return "";
		}
		ResourceName pallet = R3D_AirDropCatalog.PalletFor(m_sFaction, t.m_eTask == R3D_EFlightTask.DROP_WEAPONS);
		if (pallet.IsEmpty())
			return "No pallet set for its faction";
		R3D_AircraftCargoComponent hold = R3D_AircraftCargoComponent.Find(m_Aircraft);
		if (!hold || !hold.GetSlot())
			return "This aircraft has no cargo hold";
		if (!departing)
		{
			if (!hold.GetCargo() || m_sPallet != pallet)
				return "The requested pallet is not aboard";
			return "";
		}
		if (hold.GetCargo())
			return "The cargo hold is occupied";
		m_sPallet = pallet;
		m_Mission.m_sCargoPrefab = pallet;
		return "";
	}

	//! In low with the ramp open, over the place, out and up again
	protected string AddDrop(notnull R3D_FlightTask t, vector from, vector outward)
	{
		if (m_Profile.m_fDropSpeedKmh <= 0 || !m_Aircraft.FindComponent(R3D_ParatroopDropComponent))
			return "This aircraft drops no cargo or paratroopers";
		if (t.m_eTask == R3D_EFlightTask.DROP_TROOPS && !R3D_AirDropCatalog.Find(m_sFaction))
			return "No paratroop squad set for its faction";
		float height = t.m_fHeight;
		if (height <= 0)
			height = m_Profile.m_fDropHeight;
		float speed = t.m_fSpeedKmh;
		if (speed <= 0)
			speed = m_Profile.m_fDropSpeedKmh;
		vector p = t.m_vPosition;
		float altitude = Ground(p) + height;
		vector dir = RunDirection(t, from, outward, DROP_RUN_IN + 1500);

		vector runIn = p - dir * DROP_RUN_IN;
		R3D_AirWaypoint wp = AddRunStart("Run-in", runIn, dir, from, Math.Max(altitude, Ground(runIn) + 150), speed);
		R3D_AirAction_SetFlaps flaps = new R3D_AirAction_SetFlaps();
		flaps.m_fLever = 0.5;
		wp.m_aActions.Insert(flaps);
		R3D_AirAction_SetRamp ramp = new R3D_AirAction_SetRamp();
		ramp.m_bOpen = true;
		wp.m_aActions.Insert(ramp);
		R3D_AirAction_JumpLight light = new R3D_AirAction_JumpLight();
		light.m_eLight = R3D_EJumpLight.RED;
		wp.m_aActions.Insert(light);

		wp = AddPoint("Drop zone", p - dir * 150, altitude, speed);
		if (t.m_eTask == R3D_EFlightTask.DROP_TROOPS)
		{
			R3D_AirAction_FlightDrop release = new R3D_AirAction_FlightDrop();
			release.m_vPlace = p;
			release.m_Flight = this;
			wp.m_aActions.Insert(release);
		}
		else
			wp.m_aActions.Insert(new R3D_AirAction_DropCargo());

		vector clear = p + dir * 2500;
		m_aDropExits.Insert(m_Mission.m_aWaypoints.Count());
		wp = AddPoint("Clear", clear, Math.Max(altitude, Ground(clear) + 150) + 100, m_Profile.m_fSpeedKmh);
		light = new R3D_AirAction_JumpLight();
		light.m_eLight = R3D_EJumpLight.OFF;
		wp.m_aActions.Insert(light);
		ramp = new R3D_AirAction_SetRamp();
		ramp.m_bOpen = false;
		wp.m_aActions.Insert(ramp);
		flaps = new R3D_AirAction_SetFlaps();
		flaps.m_fLever = 0;
		wp.m_aActions.Insert(flaps);
		return "";
	}

	//! The point a run along dir begins at. Unless it comes that way already, the aircraft gets on the line of the run well
	//! before it: a full turn's room beside the line when it flies the other way, and one and a half turn radii to settle.
	protected R3D_AirWaypoint AddRunStart(string name, vector start, vector dir, vector from, float altitude, float speedKmh)
	{
		vector come = start - from;
		come[1] = 0;
		float room = come.Length();
		come.Normalize();
		float along = vector.Dot(come, dir);
		float fly = speedKmh;
		if (fly <= 0)
			fly = m_Profile.m_fSpeedKmh;
		float radius = m_AP.TurnRadius(fly);
		if (along > 0.85 && room > radius)
			return AddPoint(name, start, altitude, speedKmh);
		vector line = start - dir * (radius * 1.5);
		if (along < 0.3)
		{
			vector side = Vector(dir[2], 0, -dir[0]);
			if (vector.Dot(side, from - start) < 0)
				side = -side;
			// out beside the line, round, and onto it
			AddPoint("Out", line + side * (radius * 2), altitude, speedKmh);
			AddPoint("Round", line - dir * radius + side * radius, altitude, speedKmh);
		}
		AddPoint("Line", line, altitude, speedKmh);
		return AddPoint(name, start, altitude, speedKmh);
	}

	//! The way a run at a place is flown: as asked, else on from where it comes from, else (that is too near) back at it
	//! after flying out the way it goes
	protected static vector RunDirection(notnull R3D_FlightTask t, vector from, vector outward, float room)
	{
		if (t.m_fHeading >= 0)
			return Vector(Math.Sin(t.m_fHeading * Math.DEG2RAD), 0, Math.Cos(t.m_fHeading * Math.DEG2RAD));
		vector dir = t.m_vPosition - from;
		dir[1] = 0;
		if (dir.Length() > room)
			return dir.Normalized();
		dir = -outward;
		dir[1] = 0;
		return dir.Normalized();
	}

	protected string AddAttack(notnull R3D_FlightTask t, vector from, vector outward)
	{
		// a copy of its own: an attack keeps what happens during the run
		R3D_FlightProfile profile = R3D_FlightProfiles.For(R3D_FlightProfiles.PrefabOf(m_Aircraft));
		if (!profile.m_aAttacks || profile.m_aAttacks.IsEmpty())
			return "This aircraft has no attack set up";
		int which = Math.ClampInt(t.m_iAttack, 0, profile.m_aAttacks.Count() - 1);
		R3D_AirAction_Attack attack = profile.m_aAttacks[which].m_Attack;
		if (!attack)
			return "This attack is not set up";
		float runIn = attack.m_fRollInDistance + 5500;	// before the point the attack itself lines up at (5 km before the roll-in)
		vector dir = RunDirection(t, from, outward, runIn * 0.6);
		attack.m_fHeading = dir.ToYaw();
		if (attack.m_fHeading < 0)
			attack.m_fHeading = attack.m_fHeading + 360;
		attack.SetTargetPosition(t.m_vPosition);
		if (t.m_iPasses > 0)
			attack.m_iPasses = t.m_iPasses;
		if (t.m_iTarget >= 0)
			attack.m_eTarget = t.m_iTarget;
		vector ip = t.m_vPosition - dir * runIn;
		float altitude = Math.Max(Ground(t.m_vPosition) + attack.m_fRollInHeight, Ground(ip) + 300);
		AddRunStart("Attack", ip, dir, from, altitude, t.m_fSpeedKmh).m_aActions.Insert(attack);
		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! Call it off: it comes home (or taxies back, if it is still on the ground)
	void Recall()
	{
		ClearTasks();
		if (m_eState == R3D_EFlightState.OUTBOUND)
			m_bRecall = true;
	}

	//! Litres per second for the whole aircraft, including the scenario's consumption setting.
	protected float FuelRate(float power)
	{
		float scale = SCR_FuelConsumptionComponent.GetGlobalFuelConsumptionScale();
		ADM_AirplaneControllerComponent controller = ADM_AirplaneControllerComponent.Cast(m_Aircraft.FindComponent(ADM_AirplaneControllerComponent));
		if (scale <= 0 || !controller)
			return 0;
		float rate;
		foreach (ADM_EngineComponent engine : controller.GetEngines())
		{
			if (engine)
				rate += engine.FuelFlowAtPower(power);
		}
		return rate * scale / 3600;
	}

	//! Same destination and allowances for a recall now or an estimate from a future station.
	protected float ReturnFuel(vector from, bool departing, float capacity)
	{
		vector to = m_Mission.GetWaypointWorld(m_Mission.CountWaypoints() - 1);
		if (!m_bAway)
		{
			// The nearest approach can change as the aircraft flies past the airfield.
			R3D_AirfieldData af = R3D_Airfields.Find(m_sAirfield);
			if (af)
			{
				R3D_AirfieldRunway runway = LandingRunway(af, from);
				if (runway)
					to = runway.GetPoint(-FINAL_LENGTH);
			}
		}
		float cruise = FuelRate(m_Profile.m_fCruisePower);
		if (cruise <= 0)
			return 0;
		float speed = Math.Max(m_Profile.m_fSpeedKmh, 1) / 3.6;
		float reserve = vector.DistanceXZ(from, to) / speed * cruise;
		// Once committed to takeoff, recall has to wait for the initial climb.
		if (departing)
			reserve += 45 * FuelRate(1);
		if (m_bAway)
			return reserve + 45 * cruise;

		// Arland logs: 15 s extra to turn for the gate, then about 190 s
		// (fast aircraft) to 240 s (transports) through rollout. Taxi is near idle.
		float landing = (120 + FINAL_LENGTH / speed) * FuelRate(0.85 * m_Profile.m_fCruisePower);
		return reserve + 15 * cruise + landing + 240 * FuelRate(0) + 0.1 * capacity;
	}

	protected bool AtReturnReserve(out float litres, bool departing, bool fullTanks = false)
	{
		FuelManagerComponent fuel = FuelManagerComponent.Cast(m_Aircraft.FindComponent(FuelManagerComponent));
		if (!fuel || fuel.GetTotalMaxFuel() <= 0)
			return false;
		litres = fuel.GetTotalFuel();
		if (fullTanks)
			litres = fuel.GetTotalMaxFuel();
		float reserve = ReturnFuel(m_Aircraft.GetOrigin(), departing, fuel.GetTotalMaxFuel());
		return reserve > 0 && litres <= reserve;
	}

	protected bool HasStationTask()
	{
		foreach (R3D_FlightTask t : m_aTasks)
		{
			if (!t.m_bDone && t.IsStation())
				return true;
		}
		return false;
	}

	//! Warn on submission, including a replacement that cannot be flown until the current action ends.
	//! Keep the order intact. Actual fuel use and the reserve check decide when to return.
	protected void WarnStationLimits(int playerId)
	{
		R3D_AirMissionRun run = GetRun();
		if (!m_Aircraft || !m_AP || !run || run.IsOver() || !IsUnderWay())
			return;
		if (!HasStationTask())
			return;
		if (FindTask(R3D_EFlightTask.PATROL))
		{
			// A just-filled aircraft may still have its previous physics mass.
			R3D_AircraftMassComponent mass = R3D_AircraftMassComponent.Cast(m_Aircraft.FindComponent(R3D_AircraftMassComponent));
			if (mass)
				mass.UpdateMass();
			foreach (R3D_FlightTask patrol : m_aTasks)
			{
				if (patrol.m_bDone || patrol.m_eTask != R3D_EFlightTask.PATROL)
					continue;
				R3D_PatrolPlan plan = new R3D_PatrolPlan(patrol, m_Profile, m_AP);
				// A live station installs its own plan when the new course starts.
				if (!run.GetStation() || run.GetStation().m_Task != patrol)
					patrol.m_Patrol = plan;
				if (patrol.m_fAreaSize >= plan.m_fMinSide)
					continue;
				string notice = string.Format("Patrol needs at least %1 m per side. Flying the tightest safe circle around the centre.", plan.m_fMinSide);
				run.Log(notice);
				Tell(notice, playerId);
			}
		}
		FuelManagerComponent fuel = FuelManagerComponent.Cast(m_Aircraft.FindComponent(FuelManagerComponent));
		if (!fuel || fuel.GetTotalMaxFuel() <= 0)
			return;
		float litres = fuel.GetTotalFuel();
		bool departing = m_Mission.m_bStartOnGround && run.GetIndex() == 0;
		vector from = m_Aircraft.GetOrigin();
		// An order given during a committed landing waits for a fresh departure.
		if (m_bParkLocked && !m_bAway)
		{
			from = m_vHome;
			departing = true;
			if (!R3D_AircraftSetup.HasFuelSetting(m_Aircraft) && !R3D_AirCrew.HasPlayerAboard(m_Aircraft))
				litres = fuel.GetTotalMaxFuel();
		}
		// The straight line from parking misses the climb-out and turn back
		// to a nearby marker. ReturnFuel already includes the takeoff roll.
		if (departing)
			litres -= 70 * FuelRate(m_Profile.m_fCruisePower);
		foreach (R3D_FlightTask task : m_aTasks)
		{
			if (task.m_bDone || task.IsGround())
				continue;
			float minRadius;
			float speed = R3D_AirAction_Station.SpeedFor(task, m_Profile, m_AP, minRadius);
			if (task.IsDrop() && task.m_fSpeedKmh <= 0)
				speed = m_Profile.m_fDropSpeedKmh;
			// Allow for higher drag above cruise speed. Don't promise savings for flying slowly in turns.
			float ratio = Math.Max(1, speed / Math.Max(m_Profile.m_fSpeedKmh, 1));
			float power = Math.Min(1, m_Profile.m_fCruisePower * ratio * ratio);
			float rate = FuelRate(power);
			if (rate <= 0)
				return;
			float distance = vector.DistanceXZ(from, task.m_vPosition);
			bool active = run.GetStation() && run.GetStation().m_Task == task;
			if (active)
				distance = task.Outside(from);
			litres -= distance * 3.6 / Math.Max(speed, 1) * rate;
			vector homeFrom = task.m_vPosition;
			if (active && distance == 0)
				homeFrom = from;
			from = task.m_vPosition;
			if (!task.IsStation())
				continue;
			// Continuous tight turns averaged 38-46% power in the Arland traces.
			if (minRadius > 0 && (task.m_eTask == R3D_EFlightTask.PATROL || task.m_fRadius <= minRadius))
				rate = FuelRate(Math.Clamp(power + 0.05, 0.38, 1));
			float remaining = Math.Max(0, task.m_fSeconds - task.m_fStationSeconds);
			float available = Math.Max(0, (litres - ReturnFuel(homeFrom, departing, fuel.GetTotalMaxFuel())) / rate);
			if (remaining > available)
			{
				string name = "Loiter";
				if (task.m_eTask == R3D_EFlightTask.PATROL)
					name = "Patrol";
				else if (task.m_eTask == R3D_EFlightTask.ATTACK)
					name = "Attack";
				string warning = string.Format("%1 fuel limit is about %2 (min:sec) more on station before return.",
					name, R3D_AirResupplySystem.FormatTime(Math.Floor(available)));
				run.Log(warning);
				Tell(warning, playerId);
				return;
			}
			litres -= remaining * rate;
		}
	}

	//! It can be given another way now: between tasks in the air, or on the way to the runway when called back
	protected bool CanTurn(notnull R3D_AirMissionRun run)
	{
		// The load has already left. Finish the ramp and flap actions before replacing this route.
		if (run.ReleasingLoad() || m_aDropExits.Contains(run.GetIndex()))
			return false;
		R3D_AirAction_Station station = run.GetStation();
		if (station)
		{
			// Edits to later points can wait. Replacing or deleting this point cannot.
			if (m_aTasks.Contains(station.m_Task))
				return false;
			return station.Cancel(run);
		}
		R3D_EAutopilotMode mode = m_AP.GetMode();
		if (m_bRecall)
			return mode == R3D_EAutopilotMode.TAXI || mode == R3D_EAutopilotMode.ROUTE || mode == R3D_EAutopilotMode.ORBIT;
		return run.IsOnLeg() && (mode == R3D_EAutopilotMode.ROUTE || mode == R3D_EAutopilotMode.ORBIT);
	}

	protected void DiscardParkChange()
	{
		R3D_FlightTask rejected = FindTask(R3D_EFlightTask.PARK);
		if (!m_Park)
		{
			if (rejected)
			{
				RemovePoint(rejected);
				m_aTasks.RemoveItemOrdered(rejected);
			}
			return;
		}
		// Keep the retained destination visible and cancellable after a bad move.
		if (rejected)
			m_Park = rejected;
		else
			m_aTasks.Insert(m_Park);
		m_Park.m_vPosition = m_vHome;
		m_Park.m_fHeading = m_fHomeHeading;
		vector transform[4];
		if (m_Park.m_Point && m_Park.m_Point.GetTransform(transform))
		{
			transform[3] = m_vHome;
			m_Park.m_Point.SetTransform(transform);
		}
	}

	protected void GoHome()
	{
		// A recalled taxi must not hand over to the old takeoff during the
		// new mission's first tick, even if the way home becomes blocked.
		bool taxi = m_bRecall && m_AP.GetMode() == R3D_EAutopilotMode.TAXI;
		if (taxi)
		{
			m_AP.Disengage();
			ADM_AirplaneInput input = GetRun().GetInput();
			if (input)
			{
				input.SetPilotThrust(0);
				input.SetPilotSteer(0);
				input.SetPilotBrakes(1, true);
			}
		}
		m_bRecall = false;
		// Editing a working return route does not consume a recovery attempt.
		if (!GetRun() || GetRun().IsOver())
			m_iHomeTries++;
		string why = Launch(false);
		if (why.IsEmpty())
			SetState(R3D_EFlightState.RETURNING);
		else if (!taxi && GetRun() && !GetRun().IsOver() && GetRun().IsOnLeg())
		{
			Tell(why + " Keeping the current route.");
			DiscardParkChange();
		}
		else
			End(R3D_EFlightState.STOPPED, why);
	}

	protected void Tick()
	{
		if (!IsUnderWay())
		{
			if (!m_Aircraft || IsDestroyed())
				End(R3D_EFlightState.STOPPED, "The aircraft is gone");
			return;
		}
		R3D_AirMissionRun run = GetRun();
		if (run && run.DidLeaveMap())
		{
			End(R3D_EFlightState.HOME, "");
			return;
		}
		if (!m_Aircraft || !m_AP)
		{
			End(R3D_EFlightState.STOPPED, "The aircraft is gone");
			return;
		}
		if (run && !run.IsOver())
		{
			NoteDone(run.GetIndex());
			float litres;
			bool taxiing = m_AP.GetMode() == R3D_EAutopilotMode.TAXI;
			if (!m_bParkLocked && !m_bRecall && CountTasksLeft() > 0 && AtReturnReserve(litres, taxiing))
			{
				string warning = string.Format("Low fuel (%1 L). Returning home.", Math.Round(litres));
				run.Log(warning);
				Tell(warning);
				// Preserve the landing destination in flight. A departing taxi can only go back to its start.
				ClearTasks(!taxiing);
				m_bRecall = true;	// use the same safe handover as a manual recall
			}
			if ((m_bReplan || m_bRecall) && CanTurn(run))
			{
				if (m_bRecall || CountTasksLeft() == 0)
				{
					GoHome();
					return;
				}
				string why = Launch(true);
				if (why.IsEmpty())
				{
					SetState(R3D_EFlightState.OUTBOUND);
					return;
				}
				Tell(why);
				ClearTasks();
				GoHome();
				return;
			}
			if (!m_bRecall && !m_bReplan && m_eState == R3D_EFlightState.OUTBOUND && CountTasksLeft() == 0)
				SetState(R3D_EFlightState.RETURNING);
			return;
		}
		if (m_bFromEntry && (R3D_AirCrew.HasPlayer(m_aCrew) || R3D_AirCrew.HasPlayerAboard(m_Aircraft)))
		{
			End(R3D_EFlightState.STOPPED, "A player has joined the flight. The aircraft will stay.");
			return;
		}
		if (IsDestroyed())
		{
			End(R3D_EFlightState.STOPPED, "The aircraft was destroyed");
			return;
		}
		vector p = m_Aircraft.GetOrigin();
		bool airborne = p[1] - Ground(p) > 6;
		if (!airborne && m_eState == R3D_EFlightState.OUTBOUND)
		{
			string failure = "The aircraft could not depart";
			if (run && !run.m_aFailed.IsEmpty())
				failure = run.m_aFailed[0];
			End(R3D_EFlightState.STOPPED, failure);
			return;
		}
		if (!airborne && m_bParkingBlocked)
		{
			End(R3D_EFlightState.STOPPED, "Another vehicle is in the parking space. Taxi cancelled.");
			return;
		}
		if (!airborne && !m_bAway && vector.DistanceXZ(p, m_vHome) < HOME_REACH)
		{
			End(R3D_EFlightState.HOME, "");
			return;
		}
		if (airborne && m_iHomeTries < HOME_TRIES)
		{
			if (run && run.LegFailed())
			{
				Tell("Could not reach the next point. Trying the return route.");
				ClearTasks(true);
			}
			// An entry flight can still leave if its landing cannot be reached.
			if (m_bFromEntry && !m_bAway && m_iHomeTries == HOME_TRIES - 1)
			{
				Tell("Could not land. Returning to the entry side of the map.");
				ClearTasks();
			}
			GoHome();
			return;
		}
		End(R3D_EFlightState.STOPPED, "The aircraft could not reach its destination.");
	}

	//! The mission ticks faster than the planner, even on a very short final leg.
	void Returning(int waypoint)
	{
		NoteDone(waypoint);
		if (CountTasksLeft() == 0)
			SetState(R3D_EFlightState.RETURNING);
	}

	//! Tasks behind it
	protected void NoteDone(int waypoint)
	{
		foreach (R3D_FlightTask t : m_aTasks)
		{
			if (t.m_bDone || t.m_iLastWaypoint <= 0 || waypoint <= t.m_iLastWaypoint)
				continue;
			t.m_bDone = true;
			if (t.m_bMissedStation)
				Tell("Could not reach the marked area. The pilot continued to the next point.");
			else if (t.m_eTask == R3D_EFlightTask.PATROL)
				Tell(string.Format("Patrol complete. Farthest outside on station %1 m, joining %2 m.", Math.Ceil(t.m_fMaxOutside), Math.Ceil(t.m_fJoinOutside)));
			RemovePoint(t);
		}
	}

	//! Last check before the mission commits to landing or leaving.
	bool CommitDestination()
	{
		if (m_Park && m_Park.m_Point)
			m_Park.m_Point.SyncPosition();
		if (m_bReplan || m_bRecall)
			return false;
		LockParking();
		return true;
	}

	protected void LockParking()
	{
		m_bParkLocked = true;
		if (m_Park && m_Park.m_Point)
		{
			RemovePoint(m_Park);
			Tell("The parking space is now fixed for landing and taxi.");
		}
	}

	//! The action keeps the original destination even if the marker is removed.
	void Released(vector place, array<IEntity> jumped)
	{
		array<IEntity> troops = {};
		foreach (IEntity who : jumped)
		{
			if (who && m_aTroops.Contains(who))
			{
				troops.Insert(who);
				m_aTroops.RemoveItem(who);
			}
		}
		if (!troops.IsEmpty())
			GetGame().GetCallqueue().CallLater(FormUp, 3000, false, m_sSquad, place, troops, m_Aircraft, 60);
	}

	//! The paratroopers: once they are down they are a squad and hold the drop zone. The flight may be over by then.
	protected static void FormUp(ResourceName squad, vector place, array<IEntity> troops, IEntity aircraft, int triesLeft)
	{
		R3D_ParatroopDropComponent drop;
		if (aircraft)
			drop = R3D_ParatroopDropComponent.Cast(aircraft.FindComponent(R3D_ParatroopDropComponent));
		bool down = true;
		foreach (IEntity who : troops)
		{
			if (who && !(drop && drop.IsPassenger(who)) && who.GetOrigin()[1] - Ground(who.GetOrigin()) > 3)
				down = false;
		}
		if (!down && triesLeft > 0)
		{
			GetGame().GetCallqueue().CallLater(FormUp, 3000, false, squad, place, troops, aircraft, triesLeft - 1);
			return;
		}
		R3D_AirDropFlight.FormSquad(squad, place, troops, drop);
	}

	protected void Tell(string text, int playerId = 0)
	{
		if (playerId <= 0)
			playerId = m_iPlayer;
		if (playerId > 0 && m_Profile)
			R3D_AirResupplySystem.NotifyPlayer(playerId, GetAircraftName() + ": " + text);
	}

	protected void End(R3D_EFlightState state, string why)
	{
		// Failed entry flights may only be cleaned up outside the map.
		if (state == R3D_EFlightState.STOPPED && m_bFromEntry && m_Aircraft && !IsDestroyed() && !R3D_AirAction_LeaveMap.Inside(m_Aircraft.GetOrigin()))
			R3D_AirMissionRun.RemoveFlight(m_Aircraft, m_aCrew, m_aTroops);
		m_sWhy = why;
		GetGame().GetCallqueue().Remove(Tick);
		Print(string.Format("R3D_PlannedFlight: %1 over, %2 %3", m_sPlace, typename.EnumToString(R3D_EFlightState, state), why), LogLevel.NORMAL);
		if (state == R3D_EFlightState.HOME && m_bAway)
			Tell("done, it has left the area");
		else if (state == R3D_EFlightState.HOME)
			Tell("back at its parking place");
		else
			Tell(why);
		SetState(state);
		// ordered on while it was landing
		if (state == R3D_EFlightState.HOME && !m_bAway && m_Aircraft && CountTasksLeft() > 0)
		{
			why = Start(m_iPlayer, m_sFaction);
			if (!why.IsEmpty())
				Tell(why);
			return;
		}
		Clear();
	}

	protected void SetState(R3D_EFlightState state)
	{
		if (m_eState == state)
			return;
		m_eState = state;
		m_OnState.Invoke(this);
	}

	protected void RemoveMission()
	{
		if (m_Mission)
		{
			if (GetRun() && !GetRun().IsOver())
				GetRun().Finish("flight ended", false);
			SCR_EntityHelper.DeleteEntityAndChildren(m_Mission);
		}
		m_Mission = null;
	}

	//! No tasks, no mission; its place at the airfield is free again
	protected void Clear()
	{
		GetGame().GetCallqueue().Remove(Tick);
		GetGame().GetCallqueue().Remove(WarnStationLimits);
		RemoveMission();
		ClearTasks();
		m_bReplan = false;
		m_bRecall = false;
		FreePlace();
		s_aAll.RemoveItem(this);
	}
}

//! Keep the actual release list through aircraft loss as well as normal completion.
class R3D_AirAction_FlightDrop : R3D_AirAction_Paradrop
{
	vector m_vPlace;
	R3D_PlannedFlight m_Flight;
	protected ref array<IEntity> m_aJumped = {};

	override void Begin(R3D_AirMissionRun run)
	{
		if (run.GetDrop())
			run.GetDrop().m_FlightJumpers = m_aJumped;
		super.Begin(run);
	}

	override bool Update(R3D_AirMissionRun run)
	{
		if (!super.Update(run))
			return false;
		Stop(run);
		return true;
	}

	override void Stop(R3D_AirMissionRun run)
	{
		if (run.GetDrop())
			run.GetDrop().m_FlightJumpers = null;
		if (m_Flight)
			m_Flight.Released(m_vPlace, m_aJumped);
	}
}

//! Back where it came in from: aircraft and crew are gone
class R3D_AirAction_LeaveMap : R3D_AirAction_Despawn
{
	static const float REACH = 1000;

	static bool Inside(vector pos)
	{
		vector low, high;
		GetGame().GetWorldEntity().GetWorldBounds(low, high);
		return pos[0] >= low[0] && pos[0] <= high[0] && pos[2] >= low[2] && pos[2] <= high[2];
	}

	override void Begin(R3D_AirMissionRun run)
	{
		vector pos = run.GetAircraft().GetOrigin();
		if (Inside(pos) || vector.DistanceXZ(pos, run.GetWaypointPos(run.GetIndex())) > REACH)
		{
			run.Finish("Still inside the map or too far from the exit", false);
			return;
		}
		if (R3D_AirCrew.HasPlayerAboard(run.GetAircraft()))
		{
			run.Finish("A player is aboard", false);
			return;
		}
		run.ReleaseAircraft();
		super.Begin(run);
	}
}

//! Back to the place a planned flight left
class R3D_AirAction_TaxiHome : R3D_AirAction_Taxi
{
	R3D_PlannedFlight m_Flight;

	override string GetNode(notnull R3D_AirfieldData af)
	{
		if (!m_Flight || m_Flight.GetHomeField() != af)
			return "";
		return m_sNode;
	}

	override string Describe()
	{
		return "Taxi home";
	}
}
