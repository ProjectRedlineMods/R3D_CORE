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

	//! The runway a flight to this airfield lands on (the one that takes the most supplies) and how many that is
	static R3D_AirfieldRunway PickLandingRunway(R3D_AirfieldData af, R3D_AircraftLandingProfile profile, out int maxSupplies)
	{
		maxSupplies = 0;
		R3D_AirfieldRunway best;
		foreach (R3D_AirfieldRunway r : af.m_aRunways)
		{
			if (!r.m_bLanding)
				continue;
			int n = profile.MaxSupplies(r.m_fLength, r.m_fTouchdownAlong);
			if (!best || n > maxSupplies)
			{
				best = r;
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
			if (!a.UsableBy(factionKey) || (best && a.m_iPriority <= best.m_iPriority))
				continue;
			R3D_AircraftLandingProfile profile = R3D_AircraftLandingProfile.Get(a.m_sPrefab);
			if (!profile)
				continue;
			int cap;
			R3D_AirfieldRunway rwy = PickLandingRunway(af, profile, cap);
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
		R3D_AircraftLandingProfile profile = R3D_AircraftLandingProfile.Get(aircraft.m_sPrefab);
		if (!profile)
			return "The supply aircraft has no landing data";
		int cap;
		R3D_AirfieldRunway rwy = PickLandingRunway(af, profile, cap);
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
		if (!character)
			return "You must be alive to call it in";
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
		if (!why.IsEmpty())
			return why;
		Faction playerFaction = SCR_FactionManager.SGetPlayerFaction(playerId);
		if (!playerFaction || playerFaction != base.GetFaction())
			return "This is not your faction's base";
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
	protected float m_fUnloadCarry;
	protected float m_fStorageFullSince = -1;
	protected int m_iTaxiRetries;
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
		m_LandRwy = R3D_AirResupplySystem.PickLandingRunway(af, profile, cap);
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
				Delivered(sys, false);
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
					return true;
				if (AtNode(m_sDumpNode, 40))
				{
					SetPhase(R3D_EAirResupplyPhase.UNLOAD, now);
					m_fUnloadCarry = 0;
					m_fStorageFullSince = -1;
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
			{
				if (now - m_fPhaseAt < 3)
					return true;	// settle, ramp
				m_fUnloadCarry += settings.m_fUnloadPerSecond;
				int chunk = Math.Min(Math.Floor(m_fUnloadCarry), m_iSupplies);
				int room = Math.Floor(m_Base.GetSuppliesMax() - m_Base.GetSupplies());
				chunk = Math.Min(chunk, room);
				if (chunk > 0)
				{
					m_Base.AddSupplies(chunk);
					m_iSupplies -= chunk;
					m_iDelivered += chunk;
					m_fUnloadCarry -= chunk;
					SetCargo();
					m_fStorageFullSince = -1;
				}
				else if (room <= 0 && m_iSupplies > 0)
				{
					if (m_fStorageFullSince < 0)
						m_fStorageFullSince = now;
					m_fUnloadCarry = 0;
				}
				bool full = m_fStorageFullSince >= 0 && now - m_fStorageFullSince > 30;
				if (m_iSupplies <= 0 || full)
				{
					Delivered(sys, full);
					Depart(now);
				}
				return true;
			}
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
		if (m_AP.EngageTaxiTo(m_Af, m_sLineupNode))
			m_AP.SetTakeoffAfterTaxi(m_TakeoffRwy);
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
		if (m_Aircraft)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Aircraft);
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
