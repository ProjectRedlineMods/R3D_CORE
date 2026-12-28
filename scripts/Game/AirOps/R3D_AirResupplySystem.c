//! Airfield resupply in Conflict: a player at an R3D_AirResupplyStationComponent (the resupply radio station built at
//! a base with a runway) orders a supply flight; an AI-flown aircraft from R3D_AirResupplyCatalog starts in the air off
//! the map, lands on the base's airfield, taxis to its supply dump, offloads into the base's supplies, taxis out, takes
//! off and leaves the map, where it is removed. The player who ordered it gets the XP for supplies delivered.
//!
//! Server only: the flights, the cooldowns and every check live here; stations replicate what players need to see.
//! Clients only use Get() to find their stations.
class R3D_AirResupplySystem : GameSystem
{
	protected ref R3D_AirResupplySettings m_Settings = new R3D_AirResupplySettings();
	protected ref array<R3D_AirResupplyStationComponent> m_aStations = {};
	protected ref array<ref R3D_AirResupplyFlight> m_aFlights = {};
	protected ref map<string, WorldTimestamp> m_mBaseReadyAt = new map<string, WorldTimestamp>();
	protected bool m_bServer;
	protected float m_fNextTick;
	protected float m_fNextRefresh;
	protected bool m_bSettingsShared;

	//------------------------------------------------------------------------------------------------
	override static void InitInfo(WorldSystemInfo outInfo)
	{
		super.InitInfo(outInfo);
		outInfo.SetAbstract(false).AddPoint(WorldSystemPoint.Frame);
	}

	static R3D_AirResupplySystem Get()
	{
		if (!GetGame())
			return null;
		ChimeraWorld w = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!w)
			return null;
		return R3D_AirResupplySystem.Cast(w.FindSystem(R3D_AirResupplySystem));
	}

	override void OnInit()
	{
		super.OnInit();
		m_bServer = Replication.IsServer();
		if (m_bServer)
			m_Settings.Load();
	}

	//! Mission makers: replace the settings (server)
	void SetSettings(notnull R3D_AirResupplySettings settings)
	{
		m_Settings = settings;
		m_bSettingsShared = false;
	}

	R3D_AirResupplySettings GetSettings()
	{
		return m_Settings;
	}

	//------------------------------------------------------------------------------------------------
	void RegisterStation(R3D_AirResupplyStationComponent s)
	{
		if (s && !m_aStations.Contains(s))
			m_aStations.Insert(s);
	}

	void UnregisterStation(R3D_AirResupplyStationComponent s)
	{
		m_aStations.RemoveItem(s);
	}

	//------------------------------------------------------------------------------------------------
	override void OnUpdatePoint(WorldUpdatePointArgs args)
	{
		if (!m_bServer)
			return;
		if (!m_bSettingsShared)
		{
			SCR_CampaignBuildingManagerComponent bm;
			if (GetGame().GetGameMode())
				bm = SCR_CampaignBuildingManagerComponent.Cast(GetGame().GetGameMode().FindComponent(SCR_CampaignBuildingManagerComponent));
			if (bm)
				bm.R3D_SetStationNeedsDepot(m_Settings.m_bNeedSupplyDepot);
			m_bSettingsShared = true;
		}
		BaseWorld world = GetWorld();
		float now = world.GetWorldTime() / 1000.0;
		if (now >= m_fNextTick)
		{
			m_fNextTick = now + 1;
			for (int i = m_aFlights.Count() - 1; i >= 0; i--)
			{
				R3D_AirResupplyFlight f = m_aFlights[i];
				if (!f.Tick(this, now))
				{
					f.Cleanup();
					m_aFlights.Remove(i);
				}
			}
		}
		if (now >= m_fNextRefresh)
		{
			m_fNextRefresh = now + 2;
			for (int i = m_aStations.Count() - 1; i >= 0; i--)
			{
				if (!m_aStations[i])
					m_aStations.Remove(i);
				else
					m_aStations[i].ServerRefresh(this);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	// Bases and airfields

	//! The Conflict base a station belongs to, or null
	static SCR_CampaignMilitaryBaseComponent FindBase(R3D_AirResupplyStationComponent station)
	{
		array<SCR_MilitaryBaseComponent> bases = {};
		station.GetBases(bases);
		SCR_CampaignMilitaryBaseComponent best;
		float bestD = 1e12;
		vector pos = station.GetOwner().GetOrigin();
		foreach (SCR_MilitaryBaseComponent b : bases)
		{
			SCR_CampaignMilitaryBaseComponent cb = SCR_CampaignMilitaryBaseComponent.Cast(b);
			if (!cb)
				continue;
			float d = vector.DistanceXZ(pos, cb.GetOwner().GetOrigin());
			if (d < bestD)
			{
				bestD = d;
				best = cb;
			}
		}
		return best;
	}

	//! The airfield with a landing runway within a base's area (its radius plus a margin), or null
	static R3D_AirfieldData FindAirfieldForBase(SCR_MilitaryBaseComponent base)
	{
		if (!base)
			return null;
		vector c = base.GetOwner().GetOrigin();
		float reach = base.GetRadius() + 150;	// the runway runs through or beside the base's area (Arland's airport base: 240 m from the centreline; the farm past the runway's end: 410 m)
		R3D_AirfieldData best;
		float bestD = 1e12;
		foreach (R3D_AirfieldData a : R3D_Airfields.GetAll())
		{
			if (!a.m_aRunways || !a.FindSpotOfType(R3D_EAirfieldSpot.SUPPLY_DUMP))
				continue;
			foreach (R3D_AirfieldRunway r : a.m_aRunways)
			{
				vector p0 = r.GetPoint(0);
				vector p1 = r.GetPoint(r.m_fLength);
				float d = R3D_AirfieldData.DistanceToSegmentXZ(c, p0, p1);
				if (d <= reach && d < bestD)
				{
					bestD = d;
					best = a;
				}
			}
		}
		return best;
	}

	//! Key a base's cooldown is kept under
	protected static string BaseKey(SCR_MilitaryBaseComponent base)
	{
		vector o = base.GetOwner().GetOrigin();
		return string.Format("%1_%2", Math.Round(o[0]), Math.Round(o[2]));
	}

	//! The runway a flight to this airfield lands on and how many supplies it can land with there: the one that takes
	//! the most, up to want (0: no limit); of those that take as many, the one whose far end is nearest the supply dump,
	//! so the landing rolls towards the dump instead of away from it
	static R3D_AirfieldRunway PickLandingRunway(R3D_AirfieldData af, R3D_AircraftLandingProfile profile, out int maxSupplies, int want = 0, int crew = 2)
	{
		maxSupplies = 0;
		R3D_AirfieldRunway best;
		int bestScore;
		float bestDist;
		vector dump;
		bool hasDump;
		R3D_AirfieldSpot spot = af.FindSpotOfType(R3D_EAirfieldSpot.SUPPLY_DUMP);
		if (spot && af.FindNode(spot.m_sNode) >= 0)
		{
			dump = af.GetNodePosition(spot.m_sNode);
			hasDump = true;
		}
		foreach (R3D_AirfieldRunway r : af.m_aRunways)
		{
			if (!r.m_bLanding)
				continue;
			int n = profile.MaxSupplies(r.m_fLength, r.m_fTouchdownAlong, crew);
			int score = n;
			if (want > 0)
				score = Math.Min(n, want);
			float dist;
			if (hasDump)
				dist = vector.DistanceXZ(r.GetPoint(r.m_fLength), dump);
			if (!best || score > bestScore || (score == bestScore && dist < bestDist))
			{
				best = r;
				bestScore = score;
				bestDist = dist;
				maxSupplies = n;
			}
		}
		return best;
	}

	//! The line-up spot a flight takes off from: the one nearest the supply dump (shortest taxi), on a runway that allows
	//! takeoffs
	static R3D_AirfieldSpot PickLineup(R3D_AirfieldData af)
	{
		R3D_AirfieldSpot spot = af.FindSpotOfType(R3D_EAirfieldSpot.SUPPLY_DUMP);
		vector dump;
		if (spot && af.FindNode(spot.m_sNode) >= 0)
			dump = af.GetNodePosition(spot.m_sNode);
		R3D_AirfieldSpot best;
		float bestDist;
		foreach (R3D_AirfieldSpot s : af.m_aSpots)
		{
			if (s.m_eType != R3D_EAirfieldSpot.RUNWAY_HOLD || af.FindNode(s.m_sNode) < 0)
				continue;
			R3D_AirfieldRunway r = af.FindRunway(s.m_sRunway);
			if (!r || !r.m_bTakeoff)
				continue;
			float d = vector.DistanceXZ(af.GetNodePosition(s.m_sNode), dump);
			if (!best || d < bestDist)
			{
				best = s;
				bestDist = d;
			}
		}
		return best;
	}

	//! The aircraft that flies for a faction to this airfield: the highest priority one that can land there with
	//! supplies on board (a higher priority one the runway is too short for does not block the others); null if none
	protected static R3D_AirResupplyAircraft PickAircraft(string factionKey, R3D_AirfieldData af)
	{
		R3D_AirResupplyAircraft best;
		foreach (R3D_AirResupplyAircraft a : R3D_AirResupplyCatalog.GetAll())
		{
			if (!a.m_bLandsSupplies || !a.UsableBy(factionKey) || (best && a.m_iPriority <= best.m_iPriority))
				continue;
			R3D_AircraftLandingProfile profile = R3D_AircraftLandingProfile.Get(a.m_sPrefab);
			if (!profile)
				continue;
			int cap;
			R3D_AirfieldRunway rwy = PickLandingRunway(af, profile, cap, 0, a.CrewCount());
			if (rwy && cap > 0)
				best = a;
		}
		return best;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: why this station cannot order now ("" if it can, apart from rank and cooldown), and what a flight
	//! would bring
	string CheckStation(R3D_AirResupplyStationComponent station, out int supplies, out R3D_AirfieldData af, out SCR_CampaignMilitaryBaseComponent base, out R3D_AirResupplyAircraft aircraft)
	{
		supplies = 0;
		if (!SCR_GameModeCampaign.Cast(GetGame().GetGameMode()))
			return "Air resupply works in Conflict only";
		base = FindBase(station);
		if (!base)
			return "Not inside a base";
		Faction faction = base.GetFaction();
		if (!faction)
			return "The base has no faction";
		af = FindAirfieldForBase(base);
		if (!af)
			return "This base has no runway with a supply dump";
		if (m_Settings.m_bNeedSupplyDepot && !base.GetServiceByType(SCR_EServicePointType.SUPPLY_DEPOT))
			return "Build a supply depot at this base first";
		aircraft = R3D_AirResupplyCatalog.FindFor(faction.GetFactionKey());
		if (!aircraft)
			return "No supply aircraft available (no aircraft mod loaded for this faction)";
		// the faction's best aircraft may not fit this airfield while another one does: take that one (if none fits,
		// the messages below name the best)
		R3D_AirResupplyAircraft fits = PickAircraft(faction.GetFactionKey(), af);
		if (fits)
			aircraft = fits;
		else if (!aircraft.m_bLandsSupplies)
			return "No supply aircraft that lands is available for this faction";
		R3D_AircraftLandingProfile profile = R3D_AircraftLandingProfile.Get(aircraft.m_sPrefab);
		if (!profile)
			return "The supply aircraft has no landing data";
		int cap;
		R3D_AirfieldRunway rwy = PickLandingRunway(af, profile, cap, m_Settings.m_iMaxSupplies, aircraft.CrewCount());
		if (!rwy || cap <= 0)
			return string.Format("The runway is too short for the %1", aircraft.m_sDisplayName);
		int room = Math.Floor(base.GetSuppliesMax() - base.GetSupplies());
		supplies = Math.Min(Math.Min(cap, m_Settings.m_iMaxSupplies), room);
		if (supplies <= 0)
			return "The base's supply storage is full";
		if (FindFlightForBase(base))
			return "A supply flight is already on its way to this base";
		if (CountFlights(faction.GetFactionKey()) >= m_Settings.m_iMaxFlightsPerFaction)
			return string.Format("All %1 supply aircraft are flying", faction.GetFactionKey());
		return "";
	}

	//! Server: when the base may order again
	WorldTimestamp GetReadyAt(SCR_MilitaryBaseComponent base)
	{
		WorldTimestamp t;
		if (base && m_mBaseReadyAt.Find(BaseKey(base), t))
			return t;
		return null;
	}

	R3D_AirResupplyFlight FindFlightForBase(SCR_MilitaryBaseComponent base)
	{
		foreach (R3D_AirResupplyFlight f : m_aFlights)
		{
			if (f.m_Base == base)
				return f;
		}
		return null;
	}

	protected int CountFlights(string factionKey)
	{
		int n = 0;
		foreach (R3D_AirResupplyFlight f : m_aFlights)
		{
			if (f.m_sFaction == factionKey)
				n++;
		}
		return n;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a player asks for a supply flight at a station. Returns "" when ordered, else why not.
	string RequestFlight(int playerId, R3D_AirResupplyStationComponent station)
	{
		if (!m_bServer || !station)
			return "Not available";
		IEntity character = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!R3D_CrewAccess.IsFit(character))
			return "You must be alive and awake to call it in";
		if (vector.Distance(character.GetOrigin(), station.GetOwner().GetOrigin()) > 15)
			return "Too far from the radio";
		if (!station.IsBuilt())
			return "The station is not built yet";
		SCR_ECharacterRank rank = SCR_CharacterRankComponent.GetCharacterRank(character);
		if (rank == SCR_ECharacterRank.INVALID || rank < m_Settings.m_iMinRank || rank > SCR_ECharacterRank.GENERAL)
			return string.Format("Only %1 and above can call in a supply flight", RankName(m_Settings.m_iMinRank));

		int supplies;
		R3D_AirfieldData af;
		SCR_CampaignMilitaryBaseComponent base;
		R3D_AirResupplyAircraft aircraft;
		string why = CheckStation(station, supplies, af, base, aircraft);
		// (first: what is wrong with it is the owning side's business)
		Faction playerFaction = SCR_FactionManager.SGetPlayerFaction(playerId);
		if (!playerFaction || (base && playerFaction != base.GetFaction()))
			return "This is not your faction's base";
		if (!why.IsEmpty())
			return why;
		ChimeraWorld world = ChimeraWorld.CastFrom(GetWorld());
		WorldTimestamp now = world.GetServerTimestamp();
		WorldTimestamp ready = GetReadyAt(base);
		if (ready && now.Less(ready))
			return string.Format("Next supply flight available in %1", FormatTime(ready.DiffSeconds(now)));

		R3D_AirResupplyFlight f = new R3D_AirResupplyFlight();
		string err = f.Start(this, playerId, base, af, aircraft, supplies);
		if (!err.IsEmpty())
		{
			// the flight is not kept: remove the aircraft if it got as far as spawning one (e.g. no autopilot on it)
			f.Cleanup();
			return err;
		}
		m_aFlights.Insert(f);
		m_mBaseReadyAt.Set(BaseKey(base), now.PlusSeconds(m_Settings.m_iCooldownSeconds));
		foreach (R3D_AirResupplyStationComponent s : m_aStations)
		{
			if (s)
				s.ServerRefresh(this);
		}
		NotifyFaction(base.GetFaction(), string.Format("Supply flight inbound: %1 bringing %2 supplies to %3, ordered by %4", aircraft.m_sDisplayName, supplies, base.GetBaseName(), GetGame().GetPlayerManager().GetPlayerName(playerId)));
		return "";
	}

	//------------------------------------------------------------------------------------------------
	// Messages

	//! Server: a popup message for every player of a faction
	void NotifyFaction(Faction faction, string text)
	{
		Print("R3D_AirResupply: " + text, LogLevel.NORMAL);
		if (!faction)
			return;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int id : players)
		{
			if (SCR_FactionManager.SGetPlayerFaction(id) == faction)
				NotifyPlayer(id, text);
		}
	}

	//! Server: a popup message for one player
	static void NotifyPlayer(int playerId, string text)
	{
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (pc)
			pc.R3D_ShowAirResupplyMessage(text);
	}

	static string FormatTime(float seconds)
	{
		int s = Math.Max(Math.Ceil(seconds), 0);
		int m = s / 60;
		s = s % 60;
		if (s < 10)
			return string.Format("%1:0%2", m, s);
		return string.Format("%1:%2", m, s);
	}

	static string RankName(int rank)
	{
		switch (rank)
		{
			case SCR_ECharacterRank.PRIVATE: return "Private";
			case SCR_ECharacterRank.CORPORAL: return "Corporal";
			case SCR_ECharacterRank.SERGEANT: return "Sergeant";
			case SCR_ECharacterRank.LIEUTENANT: return "Lieutenant";
			case SCR_ECharacterRank.CAPTAIN: return "Captain";
			case SCR_ECharacterRank.MAJOR: return "Major";
			case SCR_ECharacterRank.COLONEL: return "Colonel";
			case SCR_ECharacterRank.GENERAL: return "General";
		}
		return "everyone";
	}
}

enum R3D_EAirResupplyPhase
{
	INBOUND,	//!< flying in, approach and landing
	TAXI_IN,	//!< rolled out, taxiing to the supply dump
	UNLOAD,		//!< stopped at the dump, offloading into the base
	TAXI_OUT,	//!< taxiing to the runway and taking off
	OUTBOUND,	//!< climbing away to the map edge
	DONE
}

//! One supply flight (server)
class R3D_AirResupplyFlight
{
	static const float SPAWN_DISTANCE = 10000;	//!< metres short of the runway the aircraft starts (and is removed beyond)

	SCR_CampaignMilitaryBaseComponent m_Base;
	string m_sFaction;
	int m_iPlayerId;
	int m_iSupplies;		// on board now
	int m_iDelivered;
	R3D_EAirResupplyPhase m_ePhase;

	protected IEntity m_Aircraft;
	protected ref array<IEntity> m_aCrew = {};
	protected R3D_AutopilotComponent m_AP;
	protected R3D_AircraftMassComponent m_Mass;
	protected R3D_AirResupplyAircraft m_Def;
	protected R3D_AirfieldData m_Af;
	protected R3D_AirfieldRunway m_LandRwy;
	protected R3D_AirfieldRunway m_TakeoffRwy;
	protected string m_sDumpNode;
	protected string m_sLineupNode;
	protected float m_fKgPerSupply = 1.25;
	protected float m_fStartedAt;
	protected float m_fPhaseAt;
	protected R3D_ToggleAircraftRampAction m_Ramp;
	protected R3D_CargoOffloadComponent m_Offload;
	protected int m_iUnloadStep;
	protected float m_fStepAt;
	protected float m_fRampTarget = -1;
	protected int m_iToDeliver;
	protected int m_iPallets;
	protected int m_iPalletsDone;
	protected float m_fOffloadAt;
	protected float m_fInterval;
	protected float m_fPalletSeconds;
	protected ref map<int, IEntity> m_mMoveOff = new map<int, IEntity>();
	protected float m_fLastMoveOff = -100;	// world time (s) a player was last put off (above: players taken out of a seat, with the character that was, moved clear on the next check)
	protected int m_iTaxiRetries;
	protected bool m_bDumpTurning;		// on the turn off the taxilane at the dump (arrived from the far side)
	protected bool m_bDumpTurned;		// stands turned off the lane: the turn back onto it starts the taxi out
	protected vector m_vTurnCentre;
	protected float m_fTurnSide;		// +1 left, -1 right
	protected vector m_vTurnEndDir;	// the lane direction it rejoins, toward the usual exit
	protected bool m_bEndTurning;		// rolling on to the runway's end to turn there (it missed the last turnoff)
	protected int m_iFarSide = -1;		// arriving at the dump from the far side: -1 not known yet, 0 no, 1 yes
	protected bool m_bXPAwarded;
	protected bool m_bBaseLostSaid;

	//------------------------------------------------------------------------------------------------
	//! Spawn the aircraft in the air off the map on the landing runway's approach and send it in. "" or why not.
	string Start(R3D_AirResupplySystem sys, int playerId, SCR_CampaignMilitaryBaseComponent base, R3D_AirfieldData af, R3D_AirResupplyAircraft def, int supplies)
	{
		m_Base = base;
		m_sFaction = base.GetFaction().GetFactionKey();
		m_iPlayerId = playerId;
		m_iSupplies = supplies;
		m_Def = def;
		m_Af = af;
		R3D_AircraftLandingProfile profile = R3D_AircraftLandingProfile.Get(def.m_sPrefab);
		int cap;
		m_LandRwy = R3D_AirResupplySystem.PickLandingRunway(af, profile, cap, supplies, def.CrewCount());
		R3D_AirfieldSpot dump = af.FindSpotOfType(R3D_EAirfieldSpot.SUPPLY_DUMP);
		if (!m_LandRwy || !dump)
			return "The airfield has no landing runway or supply dump";
		m_sDumpNode = dump.m_sNode;
		// takeoff: the line-up spot nearest the dump
		R3D_AirfieldSpot hold = R3D_AirResupplySystem.PickLineup(af);
		if (!hold)
			return "The airfield has no runway line-up spot for the takeoff";
		m_sLineupNode = hold.m_sNode;
		m_TakeoffRwy = af.FindRunway(hold.m_sRunway);
		if (!m_TakeoffRwy)
			return "The airfield's line-up spot names no runway";

		BaseWorld world = GetGame().GetWorld();
		vector thr = m_LandRwy.GetThreshold(world);
		vector dir = m_LandRwy.GetDir();
		vector right = Vector(dir[2], 0, -dir[0]);
		float back = SPAWN_DISTANCE;	// out of sight on any map's airfield; removed again that far away
		vector start = thr - dir * back + right * 2500;
		start[1] = Math.Max(Math.Max(world.GetSurfaceY(start[0], start[2]), 0) + def.m_fCruiseHeight, 500);

		Resource res = Resource.Load(def.m_sPrefab);
		if (!res || !res.IsValid())
			return "Cannot load the supply aircraft";
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(Vector(m_LandRwy.m_fHeading - 25, 0, 0), sp.Transform);
		sp.Transform[3] = start;
		m_Aircraft = GetGame().SpawnEntityPrefab(res, world, sp);
		if (!m_Aircraft)
			return "The supply aircraft could not be spawned";
		m_AP = R3D_AutopilotComponent.Cast(m_Aircraft.FindComponent(R3D_AutopilotComponent));
		m_Mass = R3D_AircraftMassComponent.Cast(m_Aircraft.FindComponent(R3D_AircraftMassComponent));
		if (!m_AP)
			return "The supply aircraft has no autopilot";
		if (m_Mass)
			m_fKgPerSupply = m_Mass.GetKgPerSupply();
		m_Offload = R3D_CargoOffloadComponent.Cast(m_Aircraft.FindComponent(R3D_CargoOffloadComponent));
		m_Ramp = FindRamp(def.m_sRampSignal);
		SeatCrew(def);
		LockSeats(true);
		SetCargo();
		m_AP.HotStart(def.m_fStartSpeed * m_AP.WeightFactor());
		m_AP.EngageLandingRunway(m_LandRwy);
		m_AP.SetTaxiAfterLanding(af, m_sDumpNode);
		float now = world.GetWorldTime() / 1000.0;
		m_fStartedAt = now;
		SetPhase(R3D_EAirResupplyPhase.INBOUND, now);
		Print(string.Format("R3D_AirResupply: %1 started at %2 for %3 (runway %4, dump %5, line-up %6), %7 supplies", def.m_sDisplayName, start, af.m_sName, m_LandRwy.m_sName, m_sDumpNode, m_sLineupNode, supplies), LogLevel.NORMAL);
		return "";
	}

	protected void SetPhase(R3D_EAirResupplyPhase phase, float now)
	{
		m_ePhase = phase;
		m_fPhaseAt = now;
		m_iTaxiRetries = 0;
	}

	//! Weight of the supplies on board (replicated by the mass component)
	protected void SetCargo()
	{
		if (m_Mass)
			m_Mass.SetExtraPayload(m_iSupplies * m_fKgPerSupply);
	}

	//! Players cannot get in (replicated; the get-in action checks it on every machine)
	//! The aircraft's crew from its catalog entry (m_sCrewPrefab), pilot seats first; none if the entry names no crew
	protected void SeatCrew(R3D_AirResupplyAircraft def)
	{
		if (def.m_sCrewPrefab.IsEmpty())
			return;
		Resource res = Resource.Load(def.m_sCrewPrefab);
		BaseCompartmentManagerComponent cm = BaseCompartmentManagerComponent.Cast(m_Aircraft.FindComponent(BaseCompartmentManagerComponent));
		if (!res || !res.IsValid() || !cm)
			return;
		array<BaseCompartmentSlot> all = {};
		cm.GetCompartments(all);
		array<BaseCompartmentSlot> seats = {};
		int want = def.m_iCrew;
		if (def.m_aCrewSeats && !def.m_aCrewSeats.IsEmpty())
		{
			// the named seats, in the order given
			want = def.m_aCrewSeats.Count();
			foreach (string name : def.m_aCrewSeats)
			{
				foreach (BaseCompartmentSlot s : all)
				{
					if (s.GetCompartmentUniqueName() == name)
						seats.Insert(s);
				}
			}
		}
		else
		{
			foreach (BaseCompartmentSlot s : all)
			{
				if (s.GetType() == ECompartmentType.PILOT)
					seats.Insert(s);
			}
			foreach (BaseCompartmentSlot s : all)
			{
				if (s.GetType() != ECompartmentType.PILOT && s.GetType() != ECompartmentType.CARGO)
					seats.Insert(s);
			}
		}
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform[3] = m_Aircraft.GetOrigin();
		foreach (BaseCompartmentSlot s : seats)
		{
			if (m_aCrew.Count() >= want)
				break;
			if (s.GetOccupant())
				continue;
			IEntity c = GetGame().SpawnEntityPrefab(res, m_Aircraft.GetWorld(), sp);
			R3D_AirCrew.Join(c, m_sFaction);
			SCR_CompartmentAccessComponent acc;
			if (c)
				acc = SCR_CompartmentAccessComponent.Cast(c.FindComponent(SCR_CompartmentAccessComponent));
			if (!acc || !acc.MoveInVehicle(s.GetOwner(), s.GetType(), false, s))
			{
				if (c)
					SCR_EntityHelper.DeleteEntityAndChildren(c);
				continue;
			}
			m_aCrew.Insert(c);
			Print(string.Format("R3D_AirResupply: crew %1 seated in %2", m_aCrew.Count(), s.GetCompartmentUniqueName()), LogLevel.NORMAL);
		}
	}

	protected void LockSeats(bool locked)
	{
		if (m_AP)
			m_AP.SetNoBoarding(locked);
	}

	//! The base still exists and still belongs to the faction that ordered the flight
	protected bool BaseStillOurs()
	{
		return m_Base && m_Base.GetFaction() && m_Base.GetFaction().GetFactionKey() == m_sFaction;
	}

	protected string BaseName()
	{
		if (m_Base)
			return m_Base.GetBaseName();
		return "the base";
	}

	//------------------------------------------------------------------------------------------------
	//! Once a second; false when the flight is over (the system then calls Cleanup)
	bool Tick(R3D_AirResupplySystem sys, float now)
	{
		if (!m_Aircraft || !m_AP)
		{
			if (m_ePhase < R3D_EAirResupplyPhase.UNLOAD)
				sys.NotifyFaction(GetFaction(), "The supply flight was lost");
			return false;
		}
		SCR_DamageManagerComponent dmg = SCR_DamageManagerComponent.Cast(m_Aircraft.FindComponent(SCR_DamageManagerComponent));
		if (dmg && dmg.GetState() == EDamageState.DESTROYED)
		{
			sys.NotifyFaction(GetFaction(), "The supply flight was destroyed");
			return false;
		}
		R3D_AirResupplySettings settings = sys.GetSettings();
		if (m_ePhase < R3D_EAirResupplyPhase.OUTBOUND && now - m_fStartedAt > settings.m_iFlightTimeoutSeconds)
		{
			Print("R3D_AirResupply: flight timed out in phase " + typename.EnumToString(R3D_EAirResupplyPhase, m_ePhase), LogLevel.WARNING);
			sys.NotifyFaction(GetFaction(), "The supply flight was called off (took too long)");
			return false;
		}
		// the base was lost (captured or dismantled) before the supplies were offloaded: turn back
		if (m_ePhase <= R3D_EAirResupplyPhase.UNLOAD && !BaseStillOurs())
		{
			// touching down or rolling out: finish the landing first (then it leaves from the taxi)
			if (m_ePhase == R3D_EAirResupplyPhase.INBOUND && m_AP.GetMode() == R3D_EAutopilotMode.LAND && OnGround())
				return true;
			if (!m_bBaseLostSaid)
				sys.NotifyFaction(GetFaction(), "The supply flight's base was lost: the flight is turning back");
			m_bBaseLostSaid = true;
			if (m_ePhase == R3D_EAirResupplyPhase.UNLOAD)
			{
				// stop offloading, close the ramp (players off first), then taxi out
				if (m_iUnloadStep < 3)
				{
					if (m_Offload)
						m_Offload.StopOffload();
					SetUnloadStep(3, now);
				}
				return TickUnload(sys, now);
			}
			Depart(now);
			return true;
		}
		R3D_EAutopilotMode mode = m_AP.GetMode();
		switch (m_ePhase)
		{
			case R3D_EAirResupplyPhase.INBOUND:
			{
				// the landing was called off after the last go-around; the autopilot circles once it has climbed away
				if (m_AP.IsLandingAborted() && mode != R3D_EAutopilotMode.LAND)
				{
					sys.NotifyFaction(GetFaction(), "The supply flight could not land and is turning back");
					Depart(now);
					return true;
				}
				if (mode == R3D_EAutopilotMode.TAXI)
				{
					SetPhase(R3D_EAirResupplyPhase.TAXI_IN, now);
					sys.NotifyFaction(GetFaction(), string.Format("The supply flight has landed at %1", BaseName()));
					if (!m_AP.IsTaxiByTurnoff() && !m_AP.IsTurningBackOnRunway())
						RunwayEndTurnIfMissed();
				}
				else if (mode == R3D_EAutopilotMode.OFF && OnGround())
				{
					// stopped on the runway (the queued taxi did not start): taxi to the dump from here
					SetPhase(R3D_EAirResupplyPhase.TAXI_IN, now);
					m_AP.EngageTaxiTo(m_Af, m_sDumpNode);
				}
				return true;
			}
			case R3D_EAirResupplyPhase.TAXI_IN:
			{
				if (mode == R3D_EAutopilotMode.TAXI)
				{
					// from the far side: the quarter turn starts one turn radius before the dump, so the ramp ends up
					// facing it
					if (!m_bEndTurning && !m_bDumpTurning && !m_bDumpTurned && m_Def.m_fGroundTurnRadius > 0)
					{
						float toDump = vector.DistanceXZ(m_Aircraft.GetOrigin(), m_Af.GetNodePosition(m_sDumpNode));
						if (toDump <= m_Def.m_fGroundTurnRadius + 2 && StartDumpTurn())
							m_fPhaseAt = now;
					}
					return true;
				}
				if (m_bEndTurning)
				{
					// turned at the runway's end: now the usual way to the dump, starting ahead of the nose
					m_bEndTurning = false;
					if (!EngageAheadTo(m_sDumpNode))
						m_AP.EngageTaxiTo(m_Af, m_sDumpNode);
					m_fPhaseAt = now;
					return true;
				}
				if (m_bDumpTurning)
				{
					// the quarter turn off the lane is done: offload here, ramp toward the dump
					m_bDumpTurning = false;
					m_bDumpTurned = true;
					Print(string.Format("R3D_AirResupply: turned at the dump, heading %1, %2 m from it", Math.Round(m_Aircraft.GetYawPitchRoll()[0]), Math.Round(vector.DistanceXZ(m_Aircraft.GetOrigin(), m_Af.GetNodePosition(m_sDumpNode)))), LogLevel.NORMAL);
					SetPhase(R3D_EAirResupplyPhase.UNLOAD, now);
					SetUnloadStep(0, now);
					return true;
				}
				if (AtNode(m_sDumpNode, 40))
				{
					if (StartDumpTurn())
					{
						m_fPhaseAt = now;
						return true;
					}
					SetPhase(R3D_EAirResupplyPhase.UNLOAD, now);
					SetUnloadStep(0, now);
					return true;
				}
				// stopped short of the dump: try again from here, a few times
				if (now - m_fPhaseAt > 5)
				{
					m_iTaxiRetries++;
					if (m_iTaxiRetries > 3 || !m_AP.EngageTaxiTo(m_Af, m_sDumpNode))
					{
						sys.NotifyFaction(GetFaction(), "The supply aircraft cannot reach the supply dump and is being removed");
						return false;
					}
					m_fPhaseAt = now;
				}
				return true;
			}
			case R3D_EAirResupplyPhase.UNLOAD:
				return TickUnload(sys, now);
			case R3D_EAirResupplyPhase.TAXI_OUT:
			{
				if (mode == R3D_EAutopilotMode.HOLD)
				{
					SetPhase(R3D_EAirResupplyPhase.OUTBOUND, now);
					FlyOut();
				}
				else if (mode == R3D_EAutopilotMode.OFF && m_AP.IsTakeoffRejected())
				{
					SetPhase(R3D_EAirResupplyPhase.OUTBOUND, now);
				}
				else if (mode == R3D_EAutopilotMode.OFF && now - m_fPhaseAt > 5)
				{
					// the taxi or takeoff did not start (no path): try again a few times, then give up
					m_iTaxiRetries++;
					if (m_iTaxiRetries > 3 || !m_AP.EngageTaxiTo(m_Af, m_sLineupNode))
					{
						sys.NotifyFaction(GetFaction(), "The supply aircraft cannot taxi out and is being removed");
						return false;
					}
					m_AP.SetTakeoffAfterTaxi(m_TakeoffRwy);
					m_fPhaseAt = now;
				}
				return true;
			}
			case R3D_EAirResupplyPhase.OUTBOUND:
			{
				if (m_AP.IsTakeoffRejected() && mode == R3D_EAutopilotMode.OFF)
					return now - m_fPhaseAt < 60;	// stuck on the runway: removed after a minute
				if (OffTheMap())
					return false;
				return now - m_fPhaseAt < 900;
			}
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	// At the supply dump: 0 settle, 1 ramp opening, 2 pallets out (supplies into the base as each is set down),
	// 3 players off and ramp closing, 4 ramp closed, then taxi out. The ramp is down for settings' offloadSeconds.
	protected void SetUnloadStep(int step, float now)
	{
		m_iUnloadStep = step;
		m_fStepAt = now;
	}

	protected bool TickUnload(R3D_AirResupplySystem sys, float now)
	{
		R3D_AirResupplySettings settings = sys.GetSettings();
		float closeAt = m_fPhaseAt + settings.m_iOffloadSeconds;
		switch (m_iUnloadStep)
		{
			case 0:
			{
				if (now - m_fStepAt < 2)
					return true;	// stopped: settle
				if (m_Ramp)
					m_fRampTarget = m_Ramp.SetStateByName(m_Def.m_sRampOpenState);
				Print(string.Format("R3D_AirResupply: at the dump, ramp opening (target %1)", m_fRampTarget), LogLevel.NORMAL);
				SetUnloadStep(1, now);
				return true;
			}
			case 1:
			{
				if (!RampDone(now))
					return true;
				int room = Math.Floor(m_Base.GetSuppliesMax() - m_Base.GetSupplies());
				m_iToDeliver = Math.Max(Math.Min(m_iSupplies, room), 0);
				int perPallet = 250;
				int slots = 99;
				m_fPalletSeconds = 0;
				if (m_Offload)
				{
					perPallet = m_Offload.GetSuppliesPerPallet();
					slots = Math.Max(m_Offload.SlotCount(), 1);
					m_fPalletSeconds = m_Offload.GetPalletSeconds();
				}
				m_iPallets = 0;
				if (m_iToDeliver > 0)
					m_iPallets = Math.Clamp(Math.Ceil(m_iToDeliver / (float)perPallet), 1, slots);
				m_iPalletsDone = 0;
				// the last pallet is set down a few seconds before the ramp closes
				float budget = closeAt - now - 3 - m_fPalletSeconds;
				m_fInterval = 0;
				if (m_iPallets > 1)
					m_fInterval = Math.Max(budget / (m_iPallets - 1), 0.5);
				m_fOffloadAt = now;
				if (m_Offload && m_iPallets > 0)
					m_Offload.StartOffload(m_iPallets, m_fInterval);
				Print(string.Format("R3D_AirResupply: ramp down (%1), offloading %2 supplies on %3 pallets, one every %4 s", RampValue(), m_iToDeliver, m_iPallets, m_fInterval), LogLevel.NORMAL);
				SetUnloadStep(2, now);
				return true;
			}
			case 2:
			{
				while (m_iPalletsDone < m_iPallets && now >= m_fOffloadAt + m_iPalletsDone * m_fInterval + m_fPalletSeconds)
				{
					int share = m_iToDeliver / m_iPallets;
					if (m_iPalletsDone == m_iPallets - 1)
						share = m_iToDeliver - share * (m_iPallets - 1);
					int room = Math.Floor(m_Base.GetSuppliesMax() - m_Base.GetSupplies());
					share = Math.Max(Math.Min(Math.Min(share, room), m_iSupplies), 0);
					if (share > 0)
					{
						// only what the base really took counts, for the flight and for the player's reward
						float had = m_Base.GetSupplies();
						m_Base.AddSupplies(share);
						share = Math.ClampInt(Math.Round(m_Base.GetSupplies() - had), 0, share);
						m_iSupplies -= share;
						m_iDelivered += share;
						SetCargo();
					}
					m_iPalletsDone++;
				}
				if (now < closeAt || m_iPalletsDone < m_iPallets)
					return true;
				SetUnloadStep(3, now);
				return true;
			}
			case 3:
			{
				PutPlayersOff();
				if (m_Ramp)
					m_fRampTarget = m_Ramp.SetStateByName(m_Def.m_sRampClosedState);
				else
					m_fRampTarget = -1;
				Print(string.Format("R3D_AirResupply: ramp closing after %1 s at the dump", Math.Round(now - m_fPhaseAt)), LogLevel.NORMAL);
				SetUnloadStep(4, now);
				return true;
			}
			case 4:
			{
				PutPlayersOff();	// anyone who ran up the closing ramp, or just taken out of a seat
				// leave only once nobody has had to be put off for a few seconds (the move reaching a client takes a moment)
				float sinceMove = GetGame().GetWorld().GetWorldTime() / 1000.0 - m_fLastMoveOff;
				bool waitPlayers = !m_mMoveOff.IsEmpty() || sinceMove < 3;
				if (!RampDone(now) || (waitPlayers && now - m_fStepAt < 30))
					return true;
				Print(string.Format("R3D_AirResupply: ramp closed (%1), taxiing out", RampValue()), LogLevel.NORMAL);
				if (!m_bBaseLostSaid)
					Delivered(sys, m_iSupplies > 0);
				else
					AwardXP();
				Depart(now);
				return true;
			}
		}
		return true;
	}

	protected R3D_ToggleAircraftRampAction FindRamp(string signal)
	{
		if (signal.IsEmpty())
			return null;
		ActionsManagerComponent am = ActionsManagerComponent.Cast(m_Aircraft.FindComponent(ActionsManagerComponent));
		if (!am)
			return null;
		array<BaseUserAction> actions = {};
		am.GetActionsList(actions);
		foreach (BaseUserAction a : actions)
		{
			R3D_ToggleAircraftRampAction r = R3D_ToggleAircraftRampAction.Cast(a);
			if (r && r.GetSignalName() == signal)
				return r;
		}
		return null;
	}

	protected float RampValue()
	{
		if (!m_Ramp)
			return -1;
		return m_Ramp.GetValue();
	}

	//! The ramp has finished moving (or there is no ramp to wait for): the signal changes at once, the ramp itself
	//! takes the aircraft's m_fRampSeconds (also capped at 20 s)
	protected bool RampDone(float now)
	{
		if (!m_Ramp || m_fRampTarget < 0)
			return true;
		if (Math.AbsFloat(m_Ramp.GetValue() - m_fRampTarget) >= 1)
			return now - m_fStepAt > 20;
		return now - m_fStepAt >= m_Def.m_fRampSeconds;
	}

	//! Real players in or on the aircraft (standing in the bay or on the ramp, linked to it, or seated) are put on the
	//! ground at a clear spot behind it before the ramp closes and it taxis
	protected void PutPlayersOff()
	{
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		for (int k = m_mMoveOff.Count() - 1; k >= 0; k--)
		{
			// left the game, or plays someone else by now
			int gone = m_mMoveOff.GetKey(k);
			IEntity was = m_mMoveOff.GetElement(k);
			if (!was || !players.Contains(gone) || GetGame().GetPlayerManager().GetPlayerControlledEntity(gone) != was)
				m_mMoveOff.Remove(gone);
		}
		int n;
		foreach (int id : players)
		{
			ChimeraCharacter ch = ChimeraCharacter.Cast(GetGame().GetPlayerManager().GetPlayerControlledEntity(id));
			if (!ch || m_aCrew.Contains(ch))
				continue;
			bool onBoard = m_Offload && m_Offload.IsInside(ch.GetOrigin());
			CharacterAnimationComponent anim = ch.GetAnimationComponent();
			if (anim && anim.PhysicsIsLinked() && anim.GetLinkedEntity() == m_Aircraft)
				onBoard = true;
			SCR_CompartmentAccessComponent acc = SCR_CompartmentAccessComponent.Cast(ch.FindComponent(SCR_CompartmentAccessComponent));
			bool seated = acc && acc.GetVehicle() == m_Aircraft;
			bool pending = m_mMoveOff.Contains(id);
			if (acc && acc.GetVehicle() && !seated)
			{
				m_mMoveOff.Remove(id);	// in a vehicle of their own: not ours to move
				continue;
			}
			if (!onBoard && !seated && !pending)
				continue;
			if (seated)
			{
				acc.GetOutVehicle(EGetOutType.TELEPORT, -1, ECloseDoorAfterActions.INVALID, false);
				// the owner gets out too (in MP its own client owns the character) and is moved clear there
				SCR_PlayerController spc = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(id));
				if (spc && m_Offload)
					spc.R3D_MoveOwnCharacter(ch, m_Aircraft, OnGroundAt(m_Offload.GetClearSpot()));
				if (!pending)
					m_mMoveOff.Set(id, ch);
				continue;	// out of the seat now; moved clear on the next check
			}
			m_mMoveOff.Remove(id);
			vector spot;
			if (m_Offload)
				spot = m_Offload.GetClearSpot();
			else
				spot = m_Aircraft.CoordToParent("0 0 -30");
			vector side = m_Aircraft.GetTransformAxis(0);
			int lane = n - (n / 5) * 5;
			spot = spot + side * (lane - 2) * 1.5;
			spot[1] = GetGame().GetWorld().GetSurfaceY(spot[0], spot[2]);
			bool ok = SCR_Global.TeleportPlayer(id, spot);
			// and on the machine that owns the character's movement (in MP the player's own client)
			SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(id));
			if (pc)
				pc.R3D_MoveOwnCharacter(ch, m_Aircraft, spot);
			m_fLastMoveOff = GetGame().GetWorld().GetWorldTime() / 1000.0;
			n++;
			Print(string.Format("R3D_AirResupply: player %1 was on board the supply aircraft: put on the ground at %2 (%3)", id, spot, ok), LogLevel.NORMAL);
		}
	}

	protected vector OnGroundAt(vector p)
	{
		p[1] = GetGame().GetWorld().GetSurfaceY(p[0], p[2]);
		return p;
	}

	protected bool OnGround()
	{
		vector p = m_Aircraft.GetOrigin();
		return p[1] - GetGame().GetWorld().GetSurfaceY(p[0], p[2]) < 6;
	}

	//! Stopped within this distance of an airfield node
	protected bool AtNode(string node, float within)
	{
		vector p = m_Af.GetNodePosition(node);
		if (p == vector.Zero)
			return false;
		Physics ph = m_Aircraft.GetPhysics();
		if (ph && ph.GetVelocity().Length() > 2)
			return false;
		return vector.DistanceXZ(p, m_Aircraft.GetOrigin()) <= within;
	}
	//! Leave: from the ground taxi out and take off; in the air fly out
	protected void Depart(float now)
	{
		if (m_ePhase == R3D_EAirResupplyPhase.INBOUND && !OnGround())
		{
			SetPhase(R3D_EAirResupplyPhase.OUTBOUND, now);
			FlyOut();
			return;
		}
		SetPhase(R3D_EAirResupplyPhase.TAXI_OUT, now);
		if (m_bDumpTurning)
		{
			// called away in the middle of the turn off the lane: back onto it the same way
			m_bDumpTurning = false;
			m_bDumpTurned = true;
		}
		m_bEndTurning = false;
		if (m_bDumpTurned && TurnBackOut())
		{
			m_AP.SetTakeoffAfterTaxi(m_TakeoffRwy);
			return;
		}
		if (m_AP.EngageTaxiTo(m_Af, m_sLineupNode))
			m_AP.SetTakeoffAfterTaxi(m_TakeoffRwy);
	}

	//------------------------------------------------------------------------------------------------
	// Arriving at the dump from the far side (it missed the first turnoff and came round from the runway's end), the
	// way out to the line-up lies behind it: a turn on the narrow lane would put the wheels on the grass. Instead it
	// turns a quarter circle off the lane (to the side with nothing in the way), so the ramp faces the dump for the
	// offload, and after it the second quarter of the same circle brings it back onto the lane at the dump, facing
	// the usual way out.

	//! Just landed: if the way to the dump lies behind it (it rolled past the last turnoff before the runway's end),
	//! it rolls on to the end and turns there across the runway's width, not on the spot where it stopped; the rest
	//! is a second taxi once that turn is done (one path doubling back along the runway would be picked up part-way).
	//! True if the roll-on was engaged.
	protected bool RunwayEndTurnIfMissed()
	{
		if (!m_LandRwy || m_Def.m_fGroundTurnRadius <= 0)
			return false;
		vector pos = m_Aircraft.GetOrigin();
		vector dir = m_LandRwy.GetDir();
		array<vector> way = {};
		if (!m_Af.FindTaxiPath(pos, dir, m_sDumpNode, way, m_AP.GetSpan()))
			return false;
		vector thr = m_LandRwy.m_vThreshold;
		thr[1] = 0;
		// any leg that doubles back while the path is still on the runway (a leg ahead to a runway node, then back the
		// other way, counts too): the way to the dump lies behind
		bool back;
		vector prev = pos;
		prev[1] = 0;
		foreach (vector q : way)
		{
			vector qq = q;
			qq[1] = 0;
			float qa = vector.Dot(qq - thr, dir);
			vector qs = qq - thr - dir * qa;
			vector leg = qq - prev;
			if (leg.Length() > 5)
			{
				if (vector.Dot(leg.Normalized(), dir) < -0.3)
				{
					back = true;
					break;
				}
				prev = qq;
			}
			if (qa < 0 || qa > m_LandRwy.m_fLength || qs.Length() > m_LandRwy.m_fWidth * 0.5)
				break;	// off the runway: the rest is the taxiway
		}
		if (!back)
			return false;	// the way to the dump is ahead (a turnoff or the far end's taxiway)
		vector p0 = pos;
		p0[1] = 0;
		float along = vector.Dot(p0 - thr, dir);
		float r = Math.Min(m_Def.m_fGroundTurnRadius, m_LandRwy.m_fWidth * 0.5 - 6);
		float centreAlong = m_LandRwy.m_fLength - 30 - r;
		if (r < 10 || centreAlong < along + 80)
			return false;	// too narrow, or too near the end already: the autopilot's own way
		vector right = Vector(dir[2], 0, -dir[0]);
		vector c = thr + dir * centreAlong;
		array<vector> path = {};
		for (float a = along + 40; a < centreAlong - 60; a += 40)
			path.Insert(thr + dir * a);
		// over to the right edge, then a half circle to the left, back onto the centreline facing the other way
		path.Insert(c - dir * 60);
		path.Insert(c - dir * 30 + right * r * 0.6);
		vector start = c + right * r;
		path.Insert(start);
		ArcPath(c, start, 1, r, 180, path);
		path.Insert(c - dir * 30);
		m_AP.EngageTaxi(path);
		m_bEndTurning = true;
		Print(string.Format("R3D_AirResupply: rolled past the last turnoff (%1 m along runway %2): turning at the runway's end, radius %3 m, then to the dump", Math.Round(along), m_LandRwy.m_sName, r), LogLevel.NORMAL);
		return true;
	}

	//! Taxi to a node, with the points of the way that lie behind the nose dropped (no turn back to a node it has
	//! just passed)
	protected bool EngageAheadTo(string node)
	{
		vector pos = m_Aircraft.GetOrigin();
		vector fwd = m_Aircraft.GetTransformAxis(2);
		fwd[1] = 0;
		fwd.Normalize();
		array<vector> path = {};
		if (!m_Af.FindTaxiPath(pos, fwd, node, path, m_AP.GetSpan()))
			return false;
		while (path.Count() > 1)
		{
			vector d = path[0] - pos;
			d[1] = 0;
			if (vector.Dot(d, fwd) >= 0)
				break;
			path.RemoveOrdered(0);
		}
		m_AP.RoundTaxiCorners(m_Af, path);
		m_AP.EngageTaxi(path);
		return true;
	}

	//! At the dump: true if it has started the quarter turn off the lane (the way out lies behind it)
	protected bool StartDumpTurn()
	{
		if (m_bDumpTurned || m_Def.m_fGroundTurnRadius <= 0 || m_iFarSide == 0)
			return false;
		vector dump = m_Af.GetNodePosition(m_sDumpNode);
		vector fwd = m_Aircraft.GetTransformAxis(2);
		fwd[1] = 0;
		fwd.Normalize();
		// the usual way out is the shorter of the two along the lane; behind the nose means it came from the far side
		array<vector> ahead = {};
		array<vector> behind = {};
		m_iFarSide = 0;
		bool okAhead = m_Af.FindTaxiPath(dump, fwd, m_sLineupNode, ahead, m_AP.GetSpan());
		if (!m_Af.FindTaxiPath(dump, -fwd, m_sLineupNode, behind, m_AP.GetSpan()))
			return false;
		vector exitDir = FirstLeg(dump, behind);
		if (exitDir == vector.Zero || vector.Dot(exitDir, fwd) > -0.3)
			return false;	// the shorter way out (seen facing the other way) is not behind after all
		if (okAhead && vector.Dot(FirstLeg(dump, ahead), fwd) > 0.3 && PathLength(dump, ahead) <= PathLength(dump, behind))
			return false;	// as short a way out straight ahead

		// a side with nothing standing in the way of the circle (left first)
		float r = m_Def.m_fGroundTurnRadius;
		vector left = Vector(-fwd[2], 0, fwd[0]);
		vector pos = m_Aircraft.GetOrigin();
		int bestHits = -1;
		for (int i = 0; i < 2; i++)
		{
			float side = 1;
			if (i == 1)
				side = -1;
			vector c = pos + left * side * r;
			int hits = ArcObstacles(c, pos, side, r, 180);
			if (bestHits < 0 || hits < bestHits)
			{
				bestHits = hits;
				m_fTurnSide = side;
				m_vTurnCentre = c;
			}
		}
		if (bestHits > 0)
		{
			Print(string.Format("R3D_AirResupply: at the dump from the far side, but both sides of the turn are blocked (%1 in the way): no turn", bestHits), LogLevel.NORMAL);
			return false;
		}
		m_iFarSide = 1;
		m_vTurnEndDir = -fwd;
		array<vector> path = {};
		ArcPath(m_vTurnCentre, pos, m_fTurnSide, r, 90, path);
		// a little straight on, so it stops square to the lane
		vector last = path[path.Count() - 1];
		vector tangent = (last - path[path.Count() - 2]).Normalized();
		path.Insert(last + tangent * 3);
		m_AP.EngageTaxi(path);
		m_bDumpTurning = true;
		string sideName = "right";
		if (m_fTurnSide > 0)
			sideName = "left";
		Print(string.Format("R3D_AirResupply: at the dump from the far side (heading %1): quarter turn %2 off the lane, radius %3 m (%4 obstacles on that side)", Math.Round(m_Aircraft.GetYawPitchRoll()[0]), sideName, r, bestHits), LogLevel.NORMAL);
		return true;
	}

	//! After the offload at a turned stand: the second quarter of the circle back onto the lane, then the usual way out
	protected bool TurnBackOut()
	{
		m_bDumpTurned = false;
		float r = m_Def.m_fGroundTurnRadius;
		vector pos = m_Aircraft.GetOrigin();
		// the circle from where it stands (it may have rolled a little past the quarter)
		vector fwd = m_Aircraft.GetTransformAxis(2);
		fwd[1] = 0;
		fwd.Normalize();
		vector left = Vector(-fwd[2], 0, fwd[0]);
		vector c = pos + left * m_fTurnSide * r;
		array<vector> path = {};
		ArcPath(c, pos, m_fTurnSide, r, 90, path);
		vector back = path[path.Count() - 1];
		array<vector> rest = {};
		if (!m_Af.FindTaxiPath(back, m_vTurnEndDir, m_sLineupNode, rest, m_AP.GetSpan()))
			return false;
		m_AP.RoundTaxiCornersFrom(m_Af, back, rest);
		foreach (vector q : rest)
			path.Insert(q);
		m_AP.EngageTaxi(path);
		Print(string.Format("R3D_AirResupply: turning back onto the lane, then taxiing out (%1 points)", path.Count()), LogLevel.NORMAL);
		return true;
	}

	//! Direction of a taxi path's first leg longer than 15 m from p (zero if none)
	protected static vector FirstLeg(vector p, array<vector> path)
	{
		foreach (vector q : path)
		{
			vector d = q - p;
			d[1] = 0;
			if (d.Length() > 15)
				return d.Normalized();
		}
		return vector.Zero;
	}

	protected static float PathLength(vector p, array<vector> path)
	{
		float len;
		vector at = p;
		foreach (vector q : path)
		{
			len += vector.DistanceXZ(at, q);
			at = q;
		}
		return len;
	}

	//! Points every 5 m along an arc of the circle about c through from, turning left (side +1) or right (-1)
	protected static void ArcPath(vector c, vector from, float side, float r, float degrees, notnull array<vector> path)
	{
		vector rad = from - c;
		rad[1] = 0;
		float a0 = Math.Atan2(rad[2], rad[0]);
		int steps = Math.Max(4, Math.Ceil(r * degrees * Math.DEG2RAD / 5));
		for (int i = 1; i <= steps; i++)
		{
			// a left turn runs anticlockwise seen from above (x east, z north)
			float a = a0 + side * (degrees * Math.DEG2RAD) * i / steps;
			path.Insert(Vector(c[0] + Math.Cos(a) * r, 0, c[2] + Math.Sin(a) * r));
		}
	}

	protected static int s_iArcHits;
	protected static IEntity s_ArcIgnore;

	//! Things standing in the way along an arc (buildings, walls, props over 1 m; not trees' crowns, roads or decals)
	protected int ArcObstacles(vector c, vector from, float side, float r, float degrees)
	{
		array<vector> pts = {};
		ArcPath(c, from, side, r, degrees, pts);
		s_iArcHits = 0;
		s_ArcIgnore = m_Aircraft;
		foreach (vector p : pts)
		{
			p[1] = GetGame().GetWorld().GetSurfaceY(p[0], p[2]);
			GetGame().GetWorld().QueryEntitiesBySphere(p, 18, AddArcObstacle, null, EQueryEntitiesFlags.STATIC | EQueryEntitiesFlags.DYNAMIC);
		}
		return s_iArcHits;
	}

	protected static bool AddArcObstacle(IEntity e)
	{
		if (e == s_ArcIgnore || e.GetRootParent() == s_ArcIgnore || ChimeraCharacter.Cast(e) || !e.GetVObject())
			return true;
		EntityPrefabData pd = e.GetPrefabData();
		if (pd)
		{
			string n = pd.GetPrefabName();
			if (n.Contains("Decals") || n.Contains("/Roads/") || n.Contains("Vegetation/Grass") || n.Contains("Lights") || n.Contains("LightRunway"))
				return true;
		}
		vector mins, maxs;
		e.GetWorldBounds(mins, maxs);
		if (maxs[1] - mins[1] > 1 && maxs[1] - mins[1] < 100)
			s_iArcHits++;
		return true;
	}

	//! Climb out on the runway heading to the cruise height and keep going until off the map
	protected void FlyOut()
	{
		vector pos = m_Aircraft.GetOrigin();
		float heading = m_Aircraft.GetYawPitchRoll()[0];
		if (m_TakeoffRwy)
			heading = m_TakeoffRwy.m_fHeading;
		float alt = Math.Max(Math.Max(GetGame().GetWorld().GetSurfaceY(pos[0], pos[2]), 0) + m_Def.m_fCruiseHeight, 500);
		m_AP.EngageHold(heading, alt, 0);
	}

	//! Far enough away to be removed: as far from the runway as it started (world bounds are no use here: the
	//! world's box is not the terrain's)
	protected bool OffTheMap()
	{
		if (!m_LandRwy)
			return true;
		return vector.DistanceXZ(m_Aircraft.GetOrigin(), m_LandRwy.m_vThreshold) > SPAWN_DISTANCE + 1000;
	}
	//! Offloaded: XP for the player who ordered it, like delivering supplies by truck
	protected void Delivered(R3D_AirResupplySystem sys, bool storageFull)
	{
		AwardXP();
		string text = string.Format("Supply flight offloaded %1 supplies at %2", m_iDelivered, BaseName());
		if (storageFull)
			text += string.Format(" (storage full: %1 flown back)", m_iSupplies);
		sys.NotifyFaction(GetFaction(), text);
	}

	//! Once per flight, for what was delivered (also when the flight ends early after part of it was offloaded)
	protected void AwardXP()
	{
		if (m_bXPAwarded || m_iDelivered <= 0)
			return;
		m_bXPAwarded = true;
		SCR_XPHandlerComponent xp = SCR_XPHandlerComponent.Cast(GetGame().GetGameMode().FindComponent(SCR_XPHandlerComponent));
		if (xp && GetGame().GetPlayerManager().IsPlayerConnected(m_iPlayerId))
			xp.AwardXP(m_iPlayerId, SCR_EXPRewards.SUPPLIES_DELIVERED, m_iDelivered / 100.0);
		Print(string.Format("R3D_AirResupply: player %1 credited for %2 supplies delivered", m_iPlayerId, m_iDelivered), LogLevel.NORMAL);
	}

	protected Faction GetFaction()
	{
		FactionManager fm = GetGame().GetFactionManager();
		if (!fm)
			return null;
		return fm.GetFactionByKey(m_sFaction);
	}

	//! Remove the aircraft
	void Cleanup()
	{
		AwardXP();
		m_ePhase = R3D_EAirResupplyPhase.DONE;
		if (!R3D_AirCrew.Remove(m_aCrew, m_Aircraft))
		{
			// a player keeps it: the supplies of this flight are gone, and nothing is unloaded any more
			m_iSupplies = 0;
			SetCargo();
			if (m_Offload)
				m_Offload.StopOffload();
		}
		m_Aircraft = null;
	}

	IEntity GetAircraft()
	{
		return m_Aircraft;
	}

	//! What players see about this flight
	string Describe()
	{
		switch (m_ePhase)
		{
			case R3D_EAirResupplyPhase.INBOUND: return string.Format("%1 inbound with %2 supplies", m_Def.m_sDisplayName, m_iSupplies);
			case R3D_EAirResupplyPhase.TAXI_IN: return string.Format("%1 landed, taxiing to the supply dump", m_Def.m_sDisplayName);
			case R3D_EAirResupplyPhase.UNLOAD: return string.Format("%1 offloading: %2 delivered, %3 to go", m_Def.m_sDisplayName, m_iDelivered, m_iSupplies);
			case R3D_EAirResupplyPhase.TAXI_OUT: return string.Format("%1 taxiing out for takeoff", m_Def.m_sDisplayName);
			case R3D_EAirResupplyPhase.OUTBOUND: return string.Format("%1 departing", m_Def.m_sDisplayName);
		}
		return "";
	}
}
