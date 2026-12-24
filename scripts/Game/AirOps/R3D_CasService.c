// R3D CAS radio. Requests originate on the player's own controller, never a client-supplied player ID.
enum R3D_ECasRequest
{
	STATUS,
	ORDER,
	CLEAR,
	RECALL
}

enum R3D_ECasReply
{
	READY,
	BLOCKED,
	DANGER,
	IDENTIFIED,
	ACTIVE,
	CAN_RECALL,
	ACCEPTED,
	ERROR
}

class R3D_CasOrder
{
	string m_sFactionKey;	// Set on the server so a pending check cannot carry over to another faction.
	vector m_vPoint;
	int m_iTarget;	// area, troops, vehicles / convoy, building
	int m_iHeading;
	int m_iEgress;
	bool m_bFlyover;
	int m_iSmoke;
	vector m_vFriendlyMark;
	bool m_bIdentified;
	int m_iPasses;
	bool m_bGunsOnly;
	float m_fExpires;

	bool Matches(R3D_CasOrder other)
	{
		return other && other.m_vPoint == m_vPoint && other.m_iTarget == m_iTarget &&
			other.m_iHeading == m_iHeading && other.m_iEgress == m_iEgress && other.m_bFlyover == m_bFlyover &&
			other.m_iPasses == m_iPasses && other.m_bGunsOnly == m_bGunsOnly;
	}

	bool CanUseMissiles()
	{
		return !m_bGunsOnly && (m_iTarget == 0 || m_iTarget == 2);
	}

	//! Terrain height comes from the server. A client cannot specify an aircraft, cost or clearance radius.
	bool Validate(BaseWorld world)
	{
		if (m_iTarget < 0 || m_iTarget > 3 || m_iPasses < 0 || m_iPasses > 3 || m_iSmoke < 0 || m_iSmoke > R3D_CasSmoke.WHITE)
			return false;
		if (m_iHeading < 0 || m_iHeading >= 360 || m_iHeading % 45 != 0 || m_iEgress < 0 || m_iEgress >= 360 || m_iEgress % 45 != 0)
			return false;
		vector low, high;
		world.GetBoundBox(low, high);
		float x = Math.Floor(m_vPoint[0] / 100) * 100 + 50;
		float z = Math.Floor(m_vPoint[2] / 100) * 100 + 50;
		if (!(x >= 0 && x < 100000 && z >= 0 && z < 100000))
			return false;
		if (!(x >= low[0] && x < high[0] && z >= low[2] && z < high[2]))
			return false;
		m_vPoint = Vector(x, world.GetSurfaceY(x, z), z);
		return true;
	}
}

class R3D_CasSortie
{
	ref R3D_AirSupportAircraft m_Aircraft;
	string m_sFactionKey;
	R3D_AirMissionEntity m_Mission;
	int m_iCaller;
	float m_fReadyAt;
	string m_sGrid;
	bool m_bOnStation;
	float m_fCallerGone = -1;	// when the caller was first seen disconnected
	SCR_CampaignMilitaryBaseComponent m_Funding;	// the base that paid
	float m_fPilotBy = -1;	// the pilot must be seated by then; -1: seen aboard
	R3D_AirAction_Attack m_Attack;
	protected ref array<SCR_PlayerController> m_Recipients = {};

	// Move the marker with faction membership, including late joiners. Send only changes.
	void SyncZone(Faction faction = null)
	{
		for (int i = m_Recipients.Count() - 1; i >= 0; --i)
		{
			SCR_PlayerController previous = m_Recipients[i];
			if (previous && faction && R3D_CasAccess.PlayerFaction(previous.GetPlayerId()) == faction)
				continue;
			if (previous)
				previous.R3D_CasZone(false, m_sFactionKey);
			m_Recipients.Remove(i);
		}
		if (!faction || !m_Mission)
			return;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int id : players)
		{
			SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(id));
			if (!pc || m_Recipients.Contains(pc) || R3D_CasAccess.PlayerFaction(id) != faction)
				continue;
			pc.R3D_CasZone(true, m_sFactionKey, m_Mission.GetOrigin());
			m_Recipients.Insert(pc);
		}
	}

	string Report()
	{
		R3D_AirMissionRun run = m_Mission.GetRun();
		if (run.IsEgressing())
			return "Returning from " + m_sGrid;
		string name = m_Aircraft.m_sDisplayName;
		if (m_Attack && m_Attack.IsFlyingOver())
			return name + " identifying targets over " + m_sGrid + "   •   No fire";
		if (m_bOnStation)
			return name + " on station at " + m_sGrid;
		if (m_Attack && m_Attack.HasFlownOver())
			return name + " returning for a pass at " + m_sGrid;
		string text = name + " inbound to " + m_sGrid;
		if (!run.GetAircraft())
			return text;
		vector from = run.GetAircraft().GetOrigin();
		float distance;
		if (run.GetIndex() == 0 || (run.GetIndex() == 1 && run.IsFlyingLeg()))
		{
			distance = vector.DistanceXZ(from, run.GetWaypointPos(1));
			from = run.GetWaypointPos(1);
		}
		distance += vector.DistanceXZ(from, m_Mission.GetOrigin());
		return text + "   •   ETA ~" + R3D_AirResupplySystem.FormatTime(distance * 3.6 / Math.Max(1, m_Mission.m_fSpeedKmh));
	}
}

//! One instance on the server's game mode. Its timers, aircraft and clearance requests belong to this world.
modded class SCR_BaseGameMode
{
	protected ref R3D_CasService m_R3DCas;

	R3D_CasService R3D_GetCas()
	{
		if (!m_R3DCas && Replication.IsServer())
			m_R3DCas = new R3D_CasService();
		return m_R3DCas;
	}
}

class R3D_CasService
{
	static const string SETTINGS = "$profile:R3D_CAS.json";
	static const float SEARCH = 150; // Maximum travel of a vehicle identified in the square.
	static const float MARK_HOLD = 50;
	static const float SEAT_TIME = 6; // Seconds a new flight's pilot has to take the seat.
	static const float CALLER_GRACE = 120; // Seconds a flight stays after its caller disconnects.
	protected int m_iCost = 500;
	protected int m_iCooldown = 300;
	protected ref map<string, ref R3D_CasSortie> m_Flights = new map<string, ref R3D_CasSortie>();

	void R3D_CasService()
	{
		JsonLoadContext config = new JsonLoadContext();
		if (FileIO.FileExists(SETTINGS) && config.LoadFromFile(SETTINGS))
		{
			config.ReadValue("supplies", m_iCost);
			config.ReadValue("cooldownSeconds", m_iCooldown);
			m_iCost = Math.Max(m_iCost, 0);
			m_iCooldown = Math.Max(m_iCooldown, 0);
		}
	}

	static R3D_CasService Get()
	{
		SCR_BaseGameMode mode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (!mode || !Replication.IsServer())
			return null;
		return mode.R3D_GetCas();
	}

	static float Now()
	{
		return GetGame().GetWorld().GetWorldTime() / 1000.0;
	}

	R3D_AirMissionEntity ActiveMission(string factionKey)
	{
		R3D_CasSortie flight = m_Flights.Get(factionKey);
		if (!flight || !flight.m_Mission || !flight.m_Mission.GetRun() || flight.m_Mission.GetRun().IsOver())
			return null;
		return flight.m_Mission;
	}

	protected void Broadcast(string key, string text)
	{
		Faction faction = GetGame().GetFactionManager().GetFactionByKey(key);
		R3D_AirDropSystem drops = R3D_AirDropSystem.Get();
		if (drops && faction)
			drops.NotifyFaction(faction, text);
	}

	protected void WatchFlights()
	{
		bool watching;
		foreach (string key, R3D_CasSortie flight : m_Flights)
		{
			if (ActiveMission(key))
			{
				R3D_AirMissionRun run = flight.m_Mission.GetRun();
				if (!WatchPilot(key, flight, run))
					continue;
				WatchCaller(key, flight, run);
				if (run.IsEgressing())
					flight.SyncZone();
				else
				{
					flight.SyncZone(GetGame().GetFactionManager().GetFactionByKey(key));
					if (!flight.m_bOnStation && run.GetAutopilot() && run.GetAutopilot().GetMode() == R3D_EAutopilotMode.AIM)
					{
						flight.m_bOnStation = true;
						Broadcast(key, flight.Report());
					}
				}
				watching = true;
				continue;
			}
			flight.SyncZone();
			if (!flight.m_Mission)
				continue;
			if (flight.m_fPilotBy >= 0)
			{
				CancelUnflown(key, flight);
				continue;
			}
			Broadcast(key, "CAS mission ended at " + flight.m_sGrid);
			SCR_EntityHelper.DeleteEntityAndChildren(flight.m_Mission);
			flight.m_Mission = null;
		}
		if (watching)
			GetGame().GetCallqueue().CallLater(WatchFlights, 2000);
	}

	//! A flight whose pilot never got aboard is called off: supplies back, no cooldown. False when it was.
	protected bool WatchPilot(string key, R3D_CasSortie flight, R3D_AirMissionRun run)
	{
		if (flight.m_fPilotBy < 0)
			return true;
		if (run.HasPilot())
		{
			flight.m_fPilotBy = -1;
			return true;
		}
		if (Now() < flight.m_fPilotBy)
			return true;
		run.Finish("no pilot aboard", true);
		CancelUnflown(key, flight);
		return false;
	}

	//! The flight ended before its pilot was ever seen aboard: a failed launch.
	protected void CancelUnflown(string key, R3D_CasSortie flight)
	{
		flight.SyncZone();
		SCR_EntityHelper.DeleteEntityAndChildren(flight.m_Mission);
		flight.m_Mission = null;
		flight.m_fReadyAt = 0;
		R3D_CasAccess.Refund(flight.m_Funding, m_iCost);
		flight.m_fPilotBy = -1;
		Broadcast(key, "CAS cancelled, no pilot available");
	}

	//! A flight without its caller goes home after a while, so the faction can call another. Until then any other
	//! eligible officer can recall it.
	protected void WatchCaller(string key, R3D_CasSortie flight, R3D_AirMissionRun run)
	{
		if (GetGame().GetPlayerManager().IsPlayerConnected(flight.m_iCaller))
		{
			flight.m_fCallerGone = -1;
			return;
		}
		if (flight.m_fCallerGone < 0)
			flight.m_fCallerGone = Now();
		if (Now() - flight.m_fCallerGone >= CALLER_GRACE && run.RequestEgress())
			Broadcast(key, "CAS returning from " + flight.m_sGrid + ", caller left");
	}

	//! The caller recalls their own flight. If they left, died, changed sides or no longer qualify, any eligible
	//! player of the faction may.
	protected bool MayRecall(R3D_CasSortie flight, Faction faction, int id)
	{
		if (flight.m_iCaller == id)
			return true;
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players.IsPlayerConnected(flight.m_iCaller) || R3D_CasAccess.PlayerFaction(flight.m_iCaller) != faction)
			return true;
		Faction callerFaction;
		R3D_AirSupportAircraft aircraft;
		string why = R3D_CasAccess.WhyNot(players.GetPlayerControlledEntity(flight.m_iCaller), callerFaction, aircraft);
		return !why.IsEmpty() || callerFaction != faction;
	}

	//! Status and all changes are revalidated here, including a repeat explicit clearance.
	string Handle(int id, int op, R3D_CasOrder order, inout R3D_CasOrder pending, out int reply, out string aircraftName)
	{
		reply = R3D_ECasReply.BLOCKED;
		IEntity user = GetGame().GetPlayerManager().GetPlayerControlledEntity(id);
		Faction faction;
		R3D_AirSupportAircraft aircraft;
		string why = R3D_CasAccess.WhyNot(user, faction, aircraft);
		if (!why.IsEmpty())
			return why;
		string key = faction.GetFactionKey();
		R3D_CasSortie flight = m_Flights.Get(key);
		R3D_AirMissionEntity active = ActiveMission(key);
		if (!active && flight && flight.m_Mission && flight.m_fPilotBy >= 0)
			CancelUnflown(key, flight);	// settle it before anything new is paid for
		float left;
		if (flight)
			left = flight.m_fReadyAt - Now();
		string cooldown;
		if (left > 0)
			cooldown = "Cooldown " + R3D_AirResupplySystem.FormatTime(left);

		if (active)
		{
			// Each status poll includes the launch name, even for players who joined mid-flight.
			aircraftName = flight.m_Aircraft.m_sDisplayName;
			pending = null;
			R3D_AirMissionRun run = active.GetRun();
			bool mayRecall = MayRecall(flight, faction, id);
			if (op == R3D_ECasRequest.RECALL && mayRecall && run.RequestEgress())
			{
				reply = R3D_ECasReply.ACCEPTED;
				flight.SyncZone();
				Broadcast(key, "CAS recalled from " + flight.m_sGrid);
				return "Returning to base";
			}
			reply = R3D_ECasReply.ACTIVE;
			if (!run.IsEgressing() && mayRecall)
				reply = R3D_ECasReply.CAN_RECALL;
			string status = flight.Report();
			if (!cooldown.IsEmpty())
				status += "   •   " + cooldown;
			return status;
		}
		if (op == R3D_ECasRequest.RECALL)
			return "No active flight to recall";
		if (!cooldown.IsEmpty())
			return cooldown;

		SCR_CampaignMilitaryBaseComponent funding;
		why = R3D_CasAccess.FindFunding(user, faction, m_iCost, funding);
		if (!why.IsEmpty())
			return why;

		aircraftName = aircraft.m_sDisplayName;
		if (op == R3D_ECasRequest.STATUS)
		{
			pending = null;
			reply = R3D_ECasReply.READY;
			if (funding && !R3D_CasAccess.Unlimited(funding.GetResourceComponent()))
				return string.Format("%1 available   •   %2 supplies   •   %3 cooldown", aircraftName, m_iCost, R3D_AirResupplySystem.FormatTime(m_iCooldown));
			return aircraftName + " available   •   No supply charge   •   " + R3D_AirResupplySystem.FormatTime(m_iCooldown) + " cooldown";
		}
		reply = R3D_ECasReply.ERROR;
		if ((op != R3D_ECasRequest.ORDER && op != R3D_ECasRequest.CLEAR) || !order.Validate(GetGame().GetWorld()))
			return "Check the target grid and request options";

		order.m_sFactionKey = key;
		ref R3D_CasOrder review = pending;
		if (op == R3D_ECasRequest.CLEAR && (!review || review.m_sFactionKey != key))
		{
			pending = null;
			return "Request a fresh check.";	// an approval belongs to the check it answers
		}
		bool cleared = op == R3D_ECasRequest.CLEAR && review && review.m_sFactionKey == key && Now() <= review.m_fExpires && order.Matches(review);
		pending = null;
		float guard = 150;
		if (order.CanUseMissiles())
			guard = 300;
		float check = guard + SEARCH;
		if (!cleared && R3D_AirAction_Attack.RadioFriendliesNear(faction, order.m_vPoint, check))
		{
			order.m_fExpires = Now() + 20;
			pending = order;
			reply = R3D_ECasReply.DANGER;
			return string.Format("DANGER CLOSE   •   Friendlies within %1 m. Identify friendly smoke if used. Approval waives the %2 m hold.", check, guard);
		}
		if (cleared && review.m_bIdentified && order.m_iSmoke != review.m_iSmoke)
			return "Friendly smoke changed. Request a fresh check.";
		if (order.m_iSmoke != 0)
		{
			if (!cleared)
				return "Request a fresh danger-close check before identifying smoke.";
			if (review.m_bIdentified)
			{
				order.m_vFriendlyMark = review.m_vFriendlyMark;
				order.m_bIdentified = true;
			}
			else
			{
				order.m_fExpires = Now() + 20;
				pending = order;
				reply = R3D_ECasReply.DANGER;
				string color = R3D_CasSmoke.Name(order.m_iSmoke);
				vector mark;
				if (!R3D_CasSmoke.Find(faction, order.m_vPoint, check, order.m_iSmoke, mark))
					return color + " smoke not confirmed near friendlies. Check the color and try again.";
				order.m_bIdentified = true;
				order.m_vFriendlyMark = mark;
				reply = R3D_ECasReply.IDENTIFIED;
				return string.Format("%1 smoke identified as friendly. No fire within %2 m of the mark. Confirm danger close.", color, MARK_HOLD);
			}
		}
		if (!R3D_CasAccess.Charge(funding, faction, m_iCost))
			return "Supplies changed. Check the base and try again.";
		R3D_AirMissionEntity mission;
		R3D_AirAction_Attack attack;
		why = Launch(user, aircraft, order, guard, cleared, mission, attack);
		if (!why.IsEmpty())
		{
			if (mission)
				SCR_EntityHelper.DeleteEntityAndChildren(mission);
			R3D_CasAccess.Refund(funding, m_iCost);
			return why;
		}
		if (flight)
		{
			flight.SyncZone();
			if (flight.m_Mission)
				SCR_EntityHelper.DeleteEntityAndChildren(flight.m_Mission);
		}
		flight = new R3D_CasSortie();
		m_Flights.Set(key, flight);
		flight.m_Aircraft = aircraft;
		flight.m_sFactionKey = key;
		flight.m_Mission = mission;
		flight.m_Attack = attack;
		flight.m_iCaller = id;
		flight.m_Funding = funding;
		flight.m_fPilotBy = Now() + SEAT_TIME;
		flight.m_fReadyAt = Now() + m_iCooldown;
		flight.m_sGrid = R3D_CasGrid.Label(order.m_vPoint);
		GetGame().GetCallqueue().Remove(WatchFlights);
		GetGame().GetCallqueue().CallLater(WatchFlights, 2000);
		reply = R3D_ECasReply.ACCEPTED;
		flight.SyncZone(faction);
		string message = flight.Report();
		if (cleared)
			message += " • Danger close approved";
		if (order.m_bIdentified)
			message += " • Friendly smoke " + R3D_CasSmoke.Name(order.m_iSmoke);
		Broadcast(key, message);
		return message;
	}

	protected string Launch(IEntity user, R3D_AirSupportAircraft aircraft, R3D_CasOrder order, float guard, bool cleared, out R3D_AirMissionEntity mission, out R3D_AirAction_Attack attack)
	{
		float heading = order.m_iHeading;
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(Vector(heading, 0, 0), sp.Transform);
		sp.Transform[3] = order.m_vPoint;
		Resource template = Resource.Load(aircraft.m_sMissionPrefab);
		if (!template || !template.IsValid())
			return "CAS template unavailable";
		IEntity spawned = GetGame().SpawnEntityPrefab(template, GetGame().GetWorld(), sp);
		mission = R3D_AirMissionEntity.Cast(spawned);
		if (!mission)
		{
			if (spawned)
				SCR_EntityHelper.DeleteEntityAndChildren(spawned);
			return "CAS template unavailable";
		}
		if (mission.CountWaypoints() < 4 || !mission.GetWaypoint(0) || !mission.GetWaypoint(1) ||
			!mission.GetWaypoint(2) || !mission.GetWaypoint(3) || !mission.GetWaypoint(1).m_aActions)
		{
			Print("R3D_CasService requires a four-point route with actions at the second waypoint in " + aircraft.m_sMissionPrefab, LogLevel.WARNING);
			return "CAS route unavailable";
		}
		mission.m_sAircraft = aircraft.m_sPrefab;
		mission.m_sCrewPrefab = aircraft.m_sCrewPrefab;
		mission.m_sFaction = order.m_sFactionKey;
		mission.m_bCrewJoinsFaction = true;
		mission.m_fMaxSeconds = 7200;
		// Waypoints are relative to the attack heading. The player chooses egress in world bearings.
		float relative = (order.m_iEgress - order.m_iHeading) * Math.DEG2RAD;
		vector outbound = Vector(Math.Sin(relative), 0, Math.Cos(relative));
		mission.GetWaypoint(2).m_vPosition = outbound * 6000;
		mission.GetWaypoint(3).m_vPosition = outbound * 16000;
		foreach (R3D_AirAction action : mission.GetWaypoint(1).m_aActions)
		{
			R3D_AirAction_Orbit orbit = R3D_AirAction_Orbit.Cast(action);
			if (orbit)
				orbit.m_fSeconds = 1;
			if (R3D_AirAction_Attack.Cast(action))
				attack = R3D_AirAction_Attack.Cast(action);
		}
		if (!attack)
		{
			Print("R3D_CasService requires R3D_AirAction_Attack at the second waypoint in " + aircraft.m_sMissionPrefab, LogLevel.WARNING);
			return "CAS attack unavailable";
		}
		attack.m_fHeading = heading;
		attack.m_fSearchRadius = SEARCH;
		attack.m_fFriendlyGuard = guard;
		attack.m_iPasses = order.m_iPasses;
		if (attack.m_iPasses == 0)
			attack.m_iPasses = 16;
		attack.m_fTimeout = 600;
		if (!order.CanUseMissiles())
			attack.m_iMissiles = 0;
		attack.m_eTarget = R3D_EAirAttackTarget.ENEMY_ANY;
		if (order.m_iTarget == 1)
			attack.m_eTarget = R3D_EAirAttackTarget.ENEMY_INFANTRY;
		else if (order.m_iTarget == 2)
			attack.m_eTarget = R3D_EAirAttackTarget.ENEMY_VEHICLE;
		else if (order.m_iTarget == 3)
		{
			attack.m_eTarget = R3D_EAirAttackTarget.ENEMY_BUILDING;
			attack.m_fSpread = 0;
		}
		attack.ConfigureRadio(cleared, 50, order.m_bFlyover);
		if (order.m_bIdentified)
			attack.SetRadioSmoke(order.m_vFriendlyMark, MARK_HOLD);
		return mission.RequestMission(user);
	}
}
