//! Supply drops and paradrops called in at a VF-17 marker panel (R3D_VF17PanelComponent), Arma Reforger.
//! A player of the required rank lays out the panel and, with a backpack (long-range) radio, asks for a supply drop or a
//! paradrop. An AI-flown aircraft from R3D_AirResupplyCatalog that has an R3D_ParatroopDropComponent starts off the
//! map, flies a drop run over the panel into the wind, drops a supply pallet (it lands as a supply container) or a rifle
//! squad of the faction (it holds the drop zone), and leaves. One of each kind per faction per cooldown.
//!
//! Server only: flights, cooldowns and every check live here; panels replicate what players need to see.

enum R3D_EAirDropKind
{
	SUPPLY,
	PARA,
	ARMS	//!< a supply drop with weapons and ammunition on the pallet: the same flight and the same waiting time
}

//! Server settings. Defaults here; a server owner overrides any of them in $profile:R3D/AirDrop.json, e.g.
//! { "cooldownSeconds": 1200, "supplies": 800 }
class R3D_AirDropSettings
{
	static const string FILE = "$profile:R3D/AirDrop.json";

	int m_iCooldownSeconds = 1800;		// per faction and per kind, from the moment a drop is ordered
	int m_iMinRank = SCR_ECharacterRank.LIEUTENANT;
	int m_iSupplies = 1000;				// supplies in the container a supply drop leaves
	float m_fDropHeight = 200;			// metres above the panel for the drop run
	float m_fCruiseHeight = 600;		// metres above the ground on the way in and out
	float m_fDropSpeed = 240;			// km/h on the drop run
	float m_fStartDistance = 12000;		// metres from the panel the aircraft starts (and is removed beyond, on the far side)
	float m_fRunInDistance = 6000;		// metres before the panel it is lined up at drop height
	int m_iPanelLifetimeSeconds = 1200;	// a placed panel removes itself after this
	float m_fRequestRange = 10;			// metres from the panel the caller must stand
	int m_iFlightTimeoutSeconds = 1200;
	int m_iParatroopers = 8;			// at most this many of the squad (also capped by the aircraft's free cargo seats)

	void Load()
	{
		if (!FileIO.FileExists(FILE))
			return;
		JsonLoadContext ctx = new JsonLoadContext();
		if (!ctx.LoadFromFile(FILE))
		{
			Print("R3D_AirDropSettings: cannot read " + FILE, LogLevel.WARNING);
			return;
		}
		ctx.ReadValue("cooldownSeconds", m_iCooldownSeconds);
		ctx.ReadValue("minRank", m_iMinRank);
		ctx.ReadValue("supplies", m_iSupplies);
		ctx.ReadValue("dropHeight", m_fDropHeight);
		ctx.ReadValue("cruiseHeight", m_fCruiseHeight);
		ctx.ReadValue("dropSpeed", m_fDropSpeed);
		ctx.ReadValue("startDistance", m_fStartDistance);
		ctx.ReadValue("runInDistance", m_fRunInDistance);
		ctx.ReadValue("panelLifetimeSeconds", m_iPanelLifetimeSeconds);
		ctx.ReadValue("requestRange", m_fRequestRange);
		ctx.ReadValue("flightTimeoutSeconds", m_iFlightTimeoutSeconds);
		ctx.ReadValue("paratroopers", m_iParatroopers);
		Print(string.Format("R3D_AirDropSettings: %1 read: cooldown %2 s, rank %3, %4 supplies", FILE, m_iCooldownSeconds, m_iMinRank, m_iSupplies), LogLevel.NORMAL);
	}

	//! The faction's squad for paradrops (R3D_AirDropCatalog), "" for none
	ResourceName SquadFor(string factionKey)
	{
		R3D_AirDropFaction faction = R3D_AirDropCatalog.Find(factionKey);
		if (faction)
			return faction.m_sSquad;
		return "";
	}
}

//------------------------------------------------------------------------------------------------
class R3D_AirDropSystem : GameSystem
{
	static const ResourceName PALLET_PREFAB = "{C119F1C66457D0EE}Prefabs/R3D_Parachutes/R3D_SupplyPallet_Airdrop.et";
	static const ResourceName CONTAINER_PREFAB = "{58D751E1C59A5007}Prefabs/Props/R3D/AirDrop/R3D_AirDropSupplyContainer.et";
	static const ResourceName DEFEND_WAYPOINT = "{93291E72AC23930F}Prefabs/AI/Waypoints/AIWaypoint_Defend.et";

	protected ref R3D_AirDropSettings m_Settings = new R3D_AirDropSettings();
	protected ref array<R3D_VF17PanelComponent> m_aPanels = {};
	protected ref array<ref R3D_AirDropFlight> m_aFlights = {};
	protected ref map<string, WorldTimestamp> m_mReadyAt = new map<string, WorldTimestamp>();	// "<faction>:<kind>"
	protected bool m_bServer;
	protected float m_fNextTick;
	protected float m_fNextRefresh;

	//------------------------------------------------------------------------------------------------
	override static void InitInfo(WorldSystemInfo outInfo)
	{
		super.InitInfo(outInfo);
		outInfo.SetAbstract(false).AddPoint(WorldSystemPoint.Frame);
	}

	static R3D_AirDropSystem Get()
	{
		if (!GetGame())
			return null;
		ChimeraWorld w = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!w)
			return null;
		return R3D_AirDropSystem.Cast(w.FindSystem(R3D_AirDropSystem));
	}

	override void OnInit()
	{
		super.OnInit();
		m_bServer = Replication.IsServer();
		if (m_bServer)
			m_Settings.Load();
	}

	R3D_AirDropSettings GetSettings()
	{
		return m_Settings;
	}

	//! Mission makers: replace the settings (server)
	void SetSettings(notnull R3D_AirDropSettings settings)
	{
		m_Settings = settings;
		m_fNextRefresh = 0;
	}

	void RegisterPanel(R3D_VF17PanelComponent p)
	{
		if (p && !m_aPanels.Contains(p))
			m_aPanels.Insert(p);
	}

	void UnregisterPanel(R3D_VF17PanelComponent p)
	{
		m_aPanels.RemoveItem(p);
	}

	//------------------------------------------------------------------------------------------------
	override void OnUpdatePoint(WorldUpdatePointArgs args)
	{
		if (!m_bServer)
			return;
		float now = GetWorld().GetWorldTime() / 1000.0;
		if (now >= m_fNextTick)
		{
			m_fNextTick = now + 0.5;
			for (int i = m_aFlights.Count() - 1; i >= 0; i--)
			{
				R3D_AirDropFlight f = m_aFlights[i];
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
			SCR_BaseGameMode mode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
			if (mode)
				mode.R3D_SetAirDropMinRank(m_Settings.m_iMinRank);
			for (int i = m_aPanels.Count() - 1; i >= 0; i--)
			{
				if (!m_aPanels[i])
					m_aPanels.Remove(i);
				else
					m_aPanels[i].ServerRefresh(this);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	static string Key(string factionKey, R3D_EAirDropKind kind)
	{
		return factionKey + ":" + kind.ToString();
	}

	static string KindName(R3D_EAirDropKind kind)
	{
		if (kind == R3D_EAirDropKind.PARA)
			return "paradrop";
		if (kind == R3D_EAirDropKind.ARMS)
			return "weapons drop";
		return "supply drop";
	}

	WorldTimestamp GetReadyAt(string factionKey, R3D_EAirDropKind kind)
	{
		WorldTimestamp t;
		m_mReadyAt.Find(Key(factionKey, kind), t);
		return t;
	}

	//! A flight on its way to (or over) this panel
	bool HasFlightTo(R3D_VF17PanelComponent panel)
	{
		foreach (R3D_AirDropFlight f : m_aFlights)
		{
			if (f.GetPanel() == panel && f.IsInbound())
				return true;
		}
		return false;
	}

	R3D_AirDropFlight FindFlight(string factionKey, R3D_EAirDropKind kind)
	{
		foreach (R3D_AirDropFlight f : m_aFlights)
		{
			if (f.m_sFaction == factionKey && f.m_eKind == kind)
				return f;
		}
		return null;
	}

	//! The best aircraft for a faction and this kind of drop: a resupply catalog aircraft that says it does it, and can
	static R3D_AirResupplyAircraft PickAircraft(string factionKey, R3D_EAirDropKind kind)
	{
		R3D_AirResupplyAircraft best;
		foreach (R3D_AirResupplyAircraft a : R3D_AirResupplyCatalog.GetAll())
		{
			if (!a.UsableBy(factionKey) || !CanDrop(a.m_sPrefab, kind))
				continue;
			if (kind == R3D_EAirDropKind.PARA && !a.m_bDropsTroops)
				continue;
			if (kind == R3D_EAirDropKind.SUPPLY && !a.m_bDropsSupplies)
				continue;
			if (!best || a.m_iPriority > best.m_iPriority)
				best = a;
		}
		return best;
	}

	protected static ref map<string, bool> s_mCanDrop = new map<string, bool>();

	//! The prefab is set up for this kind of drop (looked up in its prefab data once): exits for jumpers, a cargo slot for
	//! a pallet
	static bool CanDrop(ResourceName prefab, R3D_EAirDropKind kind)
	{
		bool can;
		string known = kind.ToString() + prefab;
		if (s_mCanDrop.Find(known, can))
			return can;
		Resource res = Resource.Load(prefab);
		if (res && res.IsValid())
		{
			IEntityComponentSource src = SCR_BaseContainerTools.FindComponentSource(res, R3D_ParatroopDropComponent);
			BaseContainerList exits;
			if (src)
				exits = src.GetObjectArray("m_aExits");
			bool way;	// an exit behind no door (the crew only works the ramp) for jumpers, or for cargo (with the place it leaves from set)
			for (int e = 0; exits && e < exits.Count(); e++)
			{
				bool on;
				vector from;
				int door = -1;
				exits.Get(e).Get("m_iDoorIndex", door);
				if (door >= 0)
					continue;
				if (kind == R3D_EAirDropKind.PARA)
				{
					exits.Get(e).Get("m_bPersonnel", on);
					way = way || on;
					continue;
				}
				exits.Get(e).Get("m_bCargo", on);
				exits.Get(e).Get("m_vCargoOffset", from);
				if (on && from != vector.Zero)
					way = true;
			}
			if (kind == R3D_EAirDropKind.PARA)
				can = way;
			else if (way && SCR_BaseContainerTools.FindComponentSource(res, R3D_AircraftCargoComponent))
			{
				IEntityComponentSource slotsSrc = SCR_BaseContainerTools.FindComponentSource(res, SlotManagerComponent);
				BaseContainerList slots;
				if (slotsSrc)
					slots = slotsSrc.GetObjectArray("Slots");
				for (int i = 0; slots && i < slots.Count(); i++)
				{
					typename type;
					bool enabled = true;
					if (slots.Get(i))
						slots.Get(i).Get("Enabled", enabled);
					if (slots.Get(i) && enabled)
						type = slots.Get(i).GetClassName().ToType();
					if (type && type.IsInherited(R3D_LoadableCargoSlot))
						can = true;
				}
			}
		}
		s_mCanDrop.Set(known, can);
		return can;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: why a faction cannot have a drop of this kind now, apart from the caller ("" if it can). Cooldowns
	//! are left to the panel, which shows the time left (GetReadyAt).
	string FactionBlocked(string factionKey, R3D_EAirDropKind kind)
	{
		if (factionKey.IsEmpty())
			return "No faction";
		if (!PickAircraft(factionKey, kind))
			return "No drop aircraft for your faction";
		if (FindFlight(factionKey, kind))
			return string.Format("A %1 is already on the way", KindName(kind));
		if (kind == R3D_EAirDropKind.PARA && m_Settings.SquadFor(factionKey).IsEmpty())
			return "No paratroop squad set for your faction";
		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! Server: a player asks for a drop at a panel. "" when ordered, else why not.
	string Request(int playerId, R3D_VF17PanelComponent panel, R3D_EAirDropKind kind)
	{
		if (!m_bServer || !panel)
			return "Not available";
		IEntity character = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!character)
			return "You must be alive to call it in";
		panel.ServerRefresh(this);
		string why = panel.WhyNot(character, kind);
		if (!why.IsEmpty())
			return why;
		Faction faction = SCR_FactionManager.SGetFaction(character);
		string fk = faction.GetFactionKey();
		string name = KindName(kind);
		bool arms = kind == R3D_EAirDropKind.ARMS;
		if (arms)
			kind = R3D_EAirDropKind.SUPPLY;
		why = FactionBlocked(fk, kind);
		if (!why.IsEmpty())
			return why;
		R3D_AirResupplyAircraft def = PickAircraft(fk, kind);
		R3D_AirDropFlight f = new R3D_AirDropFlight();
		f.m_bArms = arms;
		string err = f.Start(this, playerId, fk, kind, panel, def);
		if (!err.IsEmpty())
		{
			f.Cleanup();
			return err;
		}
		m_aFlights.Insert(f);
		ChimeraWorld world = ChimeraWorld.CastFrom(GetWorld());
		m_mReadyAt.Set(Key(fk, kind), world.GetServerTimestamp().PlusSeconds(m_Settings.m_iCooldownSeconds));
		panel.SetFlight(kind, true);
		foreach (R3D_VF17PanelComponent p : m_aPanels)
		{
			if (p)
				p.ServerRefresh(this);
		}
		string message = string.Format("%1 inbound: %2 to %3's VF-17 panel at %4", name, def.m_sDisplayName, GetGame().GetPlayerManager().GetPlayerName(playerId), Grid(panel.GetOwner().GetOrigin()));
		if (!NotifyFaction(faction, message, playerId))
			R3D_AirResupplySystem.NotifyPlayer(playerId, string.Format("%1 requested", name));
		return "";
	}

	//! Returns whether the requester was among the recipients.
	bool NotifyFaction(Faction faction, string text, int requesterId = 0)
	{
		Print("R3D_AirDrop: " + text, LogLevel.NORMAL);
		if (!faction)
			return false;
		bool notified;
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int id : players)
		{
			if (SCR_FactionManager.SGetPlayerFaction(id) != faction)
				continue;
			R3D_AirResupplySystem.NotifyPlayer(id, text);
			if (id == requesterId)
				notified = true;
		}
		return notified;
	}

	static string Grid(vector p)
	{
		return string.Format("grid %1 %2", Pad3(p[0] / 100), Pad3(p[2] / 100));
	}

	protected static string Pad3(float v)
	{
		int n = Math.Max(0, Math.Floor(v));
		string s = n.ToString();
		while (s.Length() < 3)
			s = "0" + s;
		return s;
	}
}

//------------------------------------------------------------------------------------------------
enum R3D_EAirDropPhase
{
	INBOUND,	//!< on the way to the run-in point at cruise height
	RETURNING,	//!< passed too far beside the panel: flying round for a second run
	RUN_IN,		//!< lined up, descending to drop height, ramp opening
	DROP,		//!< over the panel: releasing
	OUTBOUND,	//!< ramp closing, climbing away, removed off the map
	DONE
}

//! One drop flight (server)
class R3D_AirDropFlight
{
	string m_sFaction;
	R3D_EAirDropKind m_eKind;	// SUPPLY or PARA
	bool m_bArms;				// a supply flight with the weapons and ammunition pallet
	int m_iPlayerId;
	R3D_EAirDropPhase m_ePhase;

	protected IEntity m_Aircraft;
	protected R3D_AutopilotComponent m_AP;
	protected R3D_ParatroopDropComponent m_Drop;
	protected R3D_ToggleAircraftRampAction m_Ramp;
	protected R3D_AirResupplyAircraft m_Def;
	protected R3D_VF17PanelComponent m_Panel;
	protected ref array<IEntity> m_aCrew = {};
	protected ref array<IEntity> m_aTroops = {};
	protected SCR_AIGroup m_Group;
	protected ResourceName m_sSquad;
	protected IEntity m_Wreck;
	protected bool m_bFailed;
	protected ADM_AirplaneInput m_Input;
	protected IEntity m_Pallet;
	protected vector m_vTarget;		// the panel (ground)
	protected vector m_vDir;		// run direction (flat, unit)
	protected float m_fStartedAt;
	protected float m_fPhaseAt;
	protected float m_fReleaseAt = -1;
	protected float m_fRestSince = -1;
	protected bool m_bReleased;
	protected bool m_bLanded;
	protected int m_iDropped;

	static const float OTHER_GAP = 3000;

	R3D_VF17PanelComponent GetPanel()
	{
		return m_Panel;
	}

	string GetName()
	{
		if (m_bArms)
			return R3D_AirDropSystem.KindName(R3D_EAirDropKind.ARMS);
		return R3D_AirDropSystem.KindName(m_eKind);
	}

	IEntity GetAircraft()
	{
		return m_Aircraft;
	}

	//! Still on the way to the panel (nothing dropped yet)
	bool IsInbound()
	{
		return m_ePhase == R3D_EAirDropPhase.INBOUND || m_ePhase == R3D_EAirDropPhase.RUN_IN || m_ePhase == R3D_EAirDropPhase.RETURNING;
	}

	//------------------------------------------------------------------------------------------------
	string Start(R3D_AirDropSystem sys, int playerId, string factionKey, R3D_EAirDropKind kind, R3D_VF17PanelComponent panel, R3D_AirResupplyAircraft def)
	{
		m_sFaction = factionKey;
		m_eKind = kind;
		m_iPlayerId = playerId;
		m_Def = def;
		m_Panel = panel;
		R3D_AirDropSettings st = sys.GetSettings();
		BaseWorld world = GetGame().GetWorld();
		m_vTarget = panel.GetOwner().GetOrigin();
		m_vDir = RunDirection(world);
		// the faction's other drop flight under way: this one comes in 30 degrees off its line, so they keep apart
		R3D_EAirDropKind other = R3D_EAirDropKind.SUPPLY;
		if (kind == R3D_EAirDropKind.SUPPLY)
			other = R3D_EAirDropKind.PARA;
		// and starts far enough back to pass over the panel at least OTHER_GAP metres (about 40 s) after it
		float startDist = st.m_fStartDistance;
		R3D_AirDropFlight otherFlight = sys.FindFlight(factionKey, other);
		if (otherFlight)
		{
			float yaw = (m_vDir.ToYaw() + 30) * Math.DEG2RAD;
			m_vDir = Vector(Math.Sin(yaw), 0, Math.Cos(yaw));
			IEntity otherPlane = otherFlight.GetAircraft();
			if (otherPlane && otherFlight.IsInbound())
				startDist = Math.Max(startDist, vector.DistanceXZ(otherPlane.GetOrigin(), m_vTarget) + OTHER_GAP);
		}

		vector start = m_vTarget - m_vDir * startDist;
		start[1] = Math.Max(world.GetSurfaceY(start[0], start[2]), 0) + st.m_fCruiseHeight;
		start[1] = Math.Max(start[1], m_vTarget[1] + st.m_fCruiseHeight);
		Resource res = Resource.Load(def.m_sPrefab);
		if (!res || !res.IsValid())
			return "Cannot load the drop aircraft";
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(Vector(m_vDir.ToYaw(), 0, 0), sp.Transform);
		sp.Transform[3] = start;
		m_Aircraft = GetGame().SpawnEntityPrefab(res, world, sp);
		if (!m_Aircraft)
			return "The drop aircraft could not be spawned";
		m_AP = R3D_AutopilotComponent.Cast(m_Aircraft.FindComponent(R3D_AutopilotComponent));
		m_Drop = R3D_ParatroopDropComponent.Cast(m_Aircraft.FindComponent(R3D_ParatroopDropComponent));
		if (!m_AP || !m_Drop)
			return "The drop aircraft has no autopilot or no drop equipment";
		m_Ramp = FindRamp(def.m_sRampSignal);
		SeatCrew(def);
		m_AP.SetNoBoarding(true);
		string load;
		if (kind == R3D_EAirDropKind.SUPPLY)
			load = LoadPallet(st);
		else
			load = LoadTroops(st);
		if (!load.IsEmpty())
			return load;
		m_AP.HotStart(def.m_fStartSpeed * m_AP.WeightFactor());
		FlyRoute(st, world);
		m_fStartedAt = world.GetWorldTime() / 1000.0;
		SetPhase(R3D_EAirDropPhase.INBOUND, m_fStartedAt);
		Print(string.Format("R3D_AirDrop: %1 %2 started at %3, run heading %4 to %5", def.m_sDisplayName, R3D_AirDropSystem.KindName(kind), start, Math.Round(m_vDir.ToYaw()), m_vTarget), LogLevel.NORMAL);
		return "";
	}

	//! Into the wind if there is any, else from the south-west: a flat unit vector, the way the aircraft flies over the panel
	protected vector RunDirection(BaseWorld world)
	{
		ChimeraWorld cw = ChimeraWorld.CastFrom(world);
		vector dir = Vector(0.7071, 0, 0.7071);
		if (cw && cw.GetTimeAndWeatherManager())
		{
			TimeAndWeatherManagerEntity tw = cw.GetTimeAndWeatherManager();
			if (tw.GetWindSpeed() > 1)
			{
				// GetWindDirection: where the wind blows from, degrees; flying into it is flying towards that bearing
				float from = tw.GetWindDirection() * Math.DEG2RAD;
				dir = Vector(Math.Sin(from), 0, Math.Cos(from));
			}
		}
		return dir;
	}

	//! In at cruise height to the run-in point, down to drop height over the panel, on past it and out
	protected void FlyRoute(R3D_AirDropSettings st, BaseWorld world)
	{
		array<vector> pts = {};
		float dropAlt = m_vTarget[1] + st.m_fDropHeight;
		vector runIn = m_vTarget - m_vDir * st.m_fRunInDistance;
		runIn[1] = Math.Max(Math.Max(world.GetSurfaceY(runIn[0], runIn[2]), 0) + st.m_fDropHeight, dropAlt);
		vector over = m_vTarget;
		over[1] = dropAlt;
		vector past = m_vTarget + m_vDir * 1500;
		past[1] = Math.Max(Math.Max(world.GetSurfaceY(past[0], past[2]), 0) + st.m_fDropHeight, dropAlt);
		pts.Insert(runIn);
		pts.Insert(over);
		pts.Insert(past);
		m_AP.EngageRoute(pts, st.m_fDropSpeed);
	}

	protected void SetPhase(R3D_EAirDropPhase phase, float now)
	{
		m_ePhase = phase;
		m_fPhaseAt = now;
	}

	//------------------------------------------------------------------------------------------------
	protected string LoadPallet(R3D_AirDropSettings st)
	{
		R3D_AircraftCargoComponent cargo = R3D_AircraftCargoComponent.Find(m_Aircraft);
		if (!cargo)
			return "The drop aircraft has no cargo hold";
		Resource res = Resource.Load(R3D_AirDropCatalog.PalletFor(m_sFaction, m_bArms));
		if (!res || !res.IsValid())
			return "Cannot load the supply pallet";
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform[3] = m_Aircraft.GetOrigin();
		IEntity pallet = GetGame().SpawnEntityPrefab(res, m_Aircraft.GetWorld(), sp);
		// one that could not fall, or too heavy for the aircraft
		bool fit = pallet && pallet.GetPhysics() && pallet.GetPhysics().IsDynamic();
		R3D_AircraftMassComponent weight = R3D_AircraftMassComponent.Cast(m_Aircraft.FindComponent(R3D_AircraftMassComponent));
		if (fit && weight && !weight.CanCarry(pallet.GetPhysics().GetMass()))
			fit = false;
		if (!fit || !cargo.SetCargo(pallet))
		{
			if (pallet)
				SCR_EntityHelper.DeleteEntityAndChildren(pallet);
			return "The supply pallet could not be loaded";
		}
		if (!m_bArms)
			m_bHasSupplies = SetSupplies(pallet, st.m_iSupplies);
		return "";
	}

	//! The members of the faction's rifle squad (its prefab's unit slots), seated in the cargo seats (as many as fit,
	//! at most settings' paratroopers). Their AI stays off until they are down: an AI group on board would take
	//! them out of the seats. The group itself is made on the ground (GiveDefendWaypoint).
	protected string LoadTroops(R3D_AirDropSettings st)
	{
		m_sSquad = st.SquadFor(m_sFaction);
		Resource gres = Resource.Load(m_sSquad);
		if (!gres || !gres.IsValid())
			return "Cannot load the paratroop squad";
		array<ResourceName> slots = {};
		IEntitySource gsrc = gres.GetResource().ToEntitySource();
		if (gsrc)
			gsrc.Get("m_aUnitPrefabSlots", slots);
		if (slots.IsEmpty())
			return "The paratroop squad has no members";
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform[3] = m_Aircraft.GetOrigin();
		BaseCompartmentManagerComponent cm = BaseCompartmentManagerComponent.Cast(m_Aircraft.FindComponent(BaseCompartmentManagerComponent));
		if (!cm)
			return "The drop aircraft has no seats";
		array<BaseCompartmentSlot> all = {};
		cm.GetCompartments(all);
		int i;
		foreach (BaseCompartmentSlot s : all)
		{
			if (m_aTroops.Count() >= st.m_iParatroopers || i >= slots.Count())
				break;
			if (s.GetType() != ECompartmentType.CARGO || s.GetOccupant() || m_Drop.IsCrewSeat(s))
				continue;
			Resource cres = Resource.Load(slots[i]);
			i++;
			if (!cres || !cres.IsValid())
				continue;
			IEntity c = GetGame().SpawnEntityPrefab(cres, m_Aircraft.GetWorld(), sp);
			SCR_CompartmentAccessComponent acc;
			if (c)
				acc = SCR_CompartmentAccessComponent.Cast(c.FindComponent(SCR_CompartmentAccessComponent));
			if (!acc || !acc.MoveInVehicle(s.GetOwner(), s.GetType(), false, s))
			{
				if (c)
					SCR_EntityHelper.DeleteEntityAndChildren(c);
				continue;
			}
			m_aTroops.Insert(c);
		}
		if (m_aTroops.IsEmpty())
			return "No paratrooper could be seated";
		Print(string.Format("R3D_AirDrop: %1 paratroopers seated", m_aTroops.Count()), LogLevel.NORMAL);
		return "";
	}

	//------------------------------------------------------------------------------------------------
	//! Twice a second; false when the flight is over (the system then calls Cleanup)
	bool Tick(R3D_AirDropSystem sys, float now)
	{
		R3D_AirDropSettings st = sys.GetSettings();
		// a supply pallet on its way down or landed is watched even once the aircraft is gone
		if (m_bReleased && m_eKind == R3D_EAirDropKind.SUPPLY && !m_bLanded)
			WatchPallet(sys, now);
		if (m_bReleased && m_eKind == R3D_EAirDropKind.PARA && !m_bLanded)
			WatchTroops(sys, now);
		if (!m_Aircraft || !m_AP)
		{
			if (!m_bReleased && !m_Wreck)
				sys.NotifyFaction(GetFaction(), string.Format("The %1 was lost", GetName()));
			return m_bReleased && !m_bLanded && now - m_fReleaseAt < 180;
		}
		SCR_DamageManagerComponent dmg = SCR_DamageManagerComponent.Cast(m_Aircraft.FindComponent(SCR_DamageManagerComponent));
		if (dmg && dmg.GetState() == EDamageState.DESTROYED)
		{
			if (!m_bReleased)
				sys.NotifyFaction(GetFaction(), string.Format("The %1 aircraft was shot down", GetName()));
			// the wreck stays a while, then goes with its crew (Cleanup)
			m_Wreck = m_Aircraft;
			m_Aircraft = null;
			return m_bReleased && !m_bLanded && now - m_fReleaseAt < 180;
		}
		// whatever happens, a flight ends (its aircraft removed) this long after it started
		if (now - m_fStartedAt > st.m_iFlightTimeoutSeconds + 900)
			return false;
		if (m_ePhase < R3D_EAirDropPhase.DROP && now - m_fStartedAt > st.m_iFlightTimeoutSeconds)
		{
			sys.NotifyFaction(GetFaction(), string.Format("The %1 was called off (took too long)", GetName()));
			return false;
		}

		float along = vector.Dot(Flat(m_Aircraft.GetOrigin()) - Flat(m_vTarget), m_vDir);	// < 0 before the panel
		float speed = Speed();
		switch (m_ePhase)
		{
			case R3D_EAirDropPhase.INBOUND:
			{
				// 1 minute out: ramp down, jump light red
				if (-along < Math.Max(speed, 50) * 60)
				{
					OpenRamp(true);
					SetFlaps(0.5);
					m_Drop.SetJumpLight(R3D_EJumpLight.RED);
					SetPhase(R3D_EAirDropPhase.RUN_IN, now);
					sys.NotifyFaction(GetFaction(), string.Format("The %1 is one minute out", GetName()));
				}
				return true;
			}
			case R3D_EAirDropPhase.RETURNING:
			{
				// well before the panel again (the ramp stays open)
				if (along < -Math.Max(speed, 50) * 20 && vector.Dot(m_Aircraft.GetTransformAxis(2), m_vDir) > 0.5)
					SetPhase(R3D_EAirDropPhase.RUN_IN, now);
				return now - m_fPhaseAt < 600;
			}
			case R3D_EAirDropPhase.RUN_IN:
			{
				// release so the load comes down on the panel: it keeps going about 2 s of the aircraft's speed while
				// the canopy opens
				float lead = speed * (2 + m_Drop.CargoTravelTime());
				if (along > -lead)
				{
					// far beside the panel: round again, once
					vector off = Flat(m_Aircraft.GetOrigin()) - Flat(m_vTarget);
					if ((off - m_vDir * along).Length() > MAX_BESIDE && m_bSecondRun)
					{
						// not somewhere in the woods: home again with everything aboard
						Print("R3D_AirDrop: past the panel twice, too far beside it: no drop", LogLevel.WARNING);
						sys.NotifyFaction(GetFaction(), string.Format("The %1 could not reach the panel and turns back", GetName()));
						m_Drop.SetJumpLight(R3D_EJumpLight.OFF);
						OpenRamp(false);
						SetFlaps(0);
						SetPhase(R3D_EAirDropPhase.OUTBOUND, now);
						FlyOut(st);
						return true;
					}
					if ((off - m_vDir * along).Length() > MAX_BESIDE)
					{
						m_bSecondRun = true;
						Print(string.Format("R3D_AirDrop: %1 m beside the panel: another run", Math.Round((off - m_vDir * along).Length())), LogLevel.NORMAL);
						FlyRoute(st, m_Aircraft.GetWorld());
						SetPhase(R3D_EAirDropPhase.RETURNING, now);
						return true;
					}
					m_Drop.SetJumpLight(R3D_EJumpLight.GREEN);
					SetPhase(R3D_EAirDropPhase.DROP, now);
					Release(now);
					m_fStickTime = 20 + m_Drop.StickTime();
				}
				return true;
			}
			case R3D_EAirDropPhase.DROP:
			{
				if (m_eKind == R3D_EAirDropKind.PARA && m_Drop.IsDropping() && now - m_fPhaseAt < m_fStickTime)
					return true;
				if (m_eKind == R3D_EAirDropKind.PARA)
					JumpLeftovers();
				if (m_Drop.IsCargoLeaving())
					return true;
				if (m_Pallet && m_Drop.LoadedCargo() == m_Pallet)
					NotReleased("stopped on its way out");
				m_Drop.SetJumpLight(R3D_EJumpLight.OFF);
				OpenRamp(false);
				SetFlaps(0);
				SetPhase(R3D_EAirDropPhase.OUTBOUND, now);
				FlyOut(st);
				return true;
			}
			case R3D_EAirDropPhase.OUTBOUND:
			{
				if (along > st.m_fStartDistance)
				{
					DeleteAircraft();
					return !m_bLanded && now - m_fReleaseAt < 180;
				}
				return now - m_fPhaseAt < 600;
			}
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! The pallet is still aboard
	protected void NotReleased(string why)
	{
		Print("R3D_AirDrop: the pallet was not released: " + why, LogLevel.WARNING);
		m_Pallet = null;
		m_bLanded = true;	// nothing to watch
		m_bFailed = true;
		if (m_Panel)
			m_Panel.DropDone();
	}

	protected void Release(float now)
	{
		m_fReleaseAt = now;
		m_bReleased = true;
		if (m_eKind == R3D_EAirDropKind.SUPPLY)
		{
			string why = m_Drop.WhyNoAirdrop();
			m_Pallet = m_Drop.DropCargo();
			if (!m_Pallet)
			{
				NotReleased(why);
			}
		}
		else
		{
			// the green light (SetJumpLight) starts the stick
			m_iDropped = m_Drop.CountPassengers();
			Print(string.Format("R3D_AirDrop: %1 paratroopers on the stick", m_iDropped), LogLevel.NORMAL);
		}
	}

	static const float MAX_BESIDE = 400;	// m
	protected bool m_bSecondRun;
	protected float m_fStickTime = 20;	// s for the squad to leave

	//! Anyone of the squad still aboard after the stick (an exit was busy) goes now
	protected void JumpLeftovers()
	{
		foreach (IEntity t : m_aTroops)
		{
			if (t && m_Drop.IsPassenger(t))
				m_Drop.Jump(t, true);
		}
	}

	//! Include roofs and bridge decks, even when the terrain is far below the load.
	protected bool NearGround(IEntity load)
	{
		vector pos = load.GetOrigin();
		TraceParam trace = new TraceParam();
		trace.Start = pos + Vector(0, 1, 0);
		trace.End = pos - Vector(0, 3, 0);
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		trace.Exclude = load;
		return load.GetWorld().TraceMove(trace, LandingSurface) < 1;
	}

	protected bool LandingSurface(notnull IEntity ent)
	{
		IEntity root = ent.GetRootParent();
		if (TreeEntity.Cast(root) || ChimeraCharacter.Cast(root))
			return false;
		Physics ph = root.GetPhysics();
		return !ph || !ph.IsDynamic();
	}

	protected bool m_bHasSupplies;	// the pallet has carried what was ordered since it was loaded

	//! The pallet has come to rest on the ground. One without a supply store of its own (another mod's) becomes a supply
	//! container.
	protected void WatchPallet(R3D_AirDropSystem sys, float now)
	{
		if (!m_Pallet)
		{
			m_bLanded = true;
			if (m_Panel)
				m_Panel.DropDone();
			return;
		}
		float v = 0;
		if (m_Pallet.GetPhysics())
			v = m_Pallet.GetPhysics().GetVelocity().Length();
		if (v < 0.5 && (now - m_fReleaseAt > 120 || NearGround(m_Pallet)))
		{
			if (m_fRestSince < 0)
				m_fRestSince = now;
		}
		else
			m_fRestSince = -1;
		if (m_fRestSince < 0 || now - m_fRestSince < 3)
			return;
		m_bLanded = true;
		vector mat[4];
		m_Pallet.GetWorldTransform(mat);
		IEntity box = m_Pallet;
		if (!m_bArms && !m_bHasSupplies)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(m_Pallet);
			box = SpawnContainer(mat, sys.GetSettings().m_iSupplies);
		}
		m_Pallet = null;
		Print(string.Format("R3D_AirDrop: pallet down %1 m from the panel: supply container %2 with %3 supplies", Math.Round(vector.DistanceXZ(mat[3], m_vTarget)), box, sys.GetSettings().m_iSupplies), LogLevel.NORMAL);
		if (box && m_bArms)
			sys.NotifyFaction(GetFaction(), string.Format("Weapons drop down at %1", R3D_AirDropSystem.Grid(mat[3])));
		else if (box)
			sys.NotifyFaction(GetFaction(), string.Format("Supply drop down at %1: %2 supplies", R3D_AirDropSystem.Grid(mat[3]), sys.GetSettings().m_iSupplies));
		if (m_Panel)
			m_Panel.DropDone();
	}

	protected bool SetSupplies(IEntity box, int supplies)
	{
		SCR_ResourceComponent rc = SCR_ResourceComponent.FindResourceComponent(box);
		if (!rc)
			return false;
		SCR_ResourceContainer c = rc.GetContainer(EResourceType.SUPPLIES);
		if (!c)
			return false;
		c.SetMaxResourceValue(supplies);
		c.SetResourceValue(supplies);
		return true;
	}

	protected IEntity SpawnContainer(vector mat[4], int supplies)
	{
		Resource res = Resource.Load(R3D_AirDropSystem.CONTAINER_PREFAB);
		if (!res || !res.IsValid())
			return null;
		// upright on the ground where the pallet stopped
		// where the pallet came to rest (on the ground, or a roof or bridge)
		vector p = mat[3];
		p[1] = Math.Max(p[1] - 0.2, GetGame().GetWorld().GetSurfaceY(p[0], p[2]));
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(Vector(Math3D.MatrixToAngles(mat)[0], 0, 0), sp.Transform);
		sp.Transform[3] = p;
		IEntity box = GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), sp);
		if (!box)
			return null;
		SetSupplies(box, supplies);
		return box;
	}

	//! All paratroopers down (or gone): the squad holds the drop zone
	protected void WatchTroops(R3D_AirDropSystem sys, float now)
	{
		if (now - m_fReleaseAt < 120)
		{
			foreach (IEntity t : m_aTroops)
			{
				if (t && ((m_Drop && m_Drop.IsPassenger(t)) || !NearGround(t)))
					return;
			}
		}
		m_bLanded = true;
		GiveDefendWaypoint();
		if (m_Group)
			sys.NotifyFaction(GetFaction(), string.Format("Paratroopers down at %1", R3D_AirDropSystem.Grid(m_vTarget)));
		else
			sys.NotifyFaction(GetFaction(), "The paradrop was lost");
		if (m_Panel)
			m_Panel.DropDone();
	}

	//! The call queue keeps the stragglers and their group after the flight is removed.
	protected static void JoinGroup(SCR_AIGroup group, array<IEntity> troops, int retriesLeft)
	{
		array<IEntity> pending = {};
		bool joined;
		foreach (IEntity t : troops)
		{
			if (!t || GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(t) > 0)
				continue;
			AIControlComponent ai = AIControlComponent.Cast(t.FindComponent(AIControlComponent));
			AIAgent agent = null;
			if (ai)
				agent = ai.GetControlAIAgent();
			if (group && ((agent && agent.GetParentGroup() == group) || group.AddAIEntityToGroup(t)))
			{
				joined = true;
				continue;
			}
			if (group && retriesLeft > 0)
				pending.Insert(t);
			else if (!agent || !agent.GetParentGroup())
				SCR_EntityHelper.DeleteEntityAndChildren(t);
		}
		if (!pending.IsEmpty())
			GetGame().GetCallqueue().CallLater(JoinGroup, 2000, false, group, pending, retriesLeft - 1);
		else if (group && !joined && group.GetAgentsCount() == 0)
			SCR_EntityHelper.DeleteEntityAndChildren(group);
	}

	protected void GiveDefendWaypoint()
	{
		m_Group = FormSquad(m_sSquad, m_vTarget, m_aTroops, m_Drop);
	}

	//! Server: those of the paratroopers who came down alive become a squad that holds the place. Null when none did.
	static SCR_AIGroup FormSquad(ResourceName squad, vector place, notnull array<IEntity> jumped, R3D_ParatroopDropComponent drop)
	{
		array<IEntity> troops = {};
		foreach (IEntity t : jumped)
		{
			if (!t || (drop && drop.IsPassenger(t)))
				continue;
			CharacterControllerComponent ctl = CharacterControllerComponent.Cast(t.FindComponent(CharacterControllerComponent));
			if (ctl && !ctl.IsDead())
				troops.Insert(t);
		}
		if (troops.IsEmpty())
			return null;

		Resource gres = Resource.Load(squad);
		if (!gres || !gres.IsValid())
			return null;
		EntitySpawnParams gp = new EntitySpawnParams();
		gp.TransformMode = ETransformMode.WORLD;
		gp.Transform[3] = place;
		SCR_AIGroup.IgnoreSpawning(true);	// an empty group: the paratroopers who came down join it
		SCR_AIGroup group = SCR_AIGroup.Cast(GetGame().SpawnEntityPrefab(gres, GetGame().GetWorld(), gp));
		SCR_AIGroup.IgnoreSpawning(false);
		JoinGroup(group, troops, 30);	// retry every two seconds for one minute
		if (!group)
			return null;
		Print(string.Format("R3D_AirDrop: %1 of %2 paratroopers formed up in %3", group.GetAgentsCount(), jumped.Count(), group), LogLevel.NORMAL);
		Resource res = Resource.Load(R3D_AirDropSystem.DEFEND_WAYPOINT);
		if (!res || !res.IsValid())
			return group;
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform[3] = place;
		AIWaypoint wp = AIWaypoint.Cast(GetGame().SpawnEntityPrefab(res, GetGame().GetWorld(), sp));
		if (wp)
			group.AddWaypointToGroup(wp);
		return group;
	}

	//------------------------------------------------------------------------------------------------
	protected void FlyOut(R3D_AirDropSettings st)
	{
		BaseWorld world = GetGame().GetWorld();
		vector pos = m_Aircraft.GetOrigin();
		float alt = Math.Max(Math.Max(world.GetSurfaceY(pos[0], pos[2]), 0) + st.m_fCruiseHeight, m_vTarget[1] + st.m_fCruiseHeight);
		m_AP.EngageHold(m_vDir.ToYaw(), alt, m_Def.m_fStartSpeed);
	}

	protected void SetFlaps(float lever)
	{
		if (!m_Input && m_Aircraft)
			m_Input = ADM_AirplaneInput.Cast(m_Aircraft.FindComponent(ADM_AirplaneInput));
		if (m_Input)
			m_Input.SetPilotFlaps(lever);
	}

	protected void OpenRamp(bool open)
	{
		if (!m_Ramp)
			return;
		if (open)
			m_Ramp.SetStateByName(m_Def.OpenState(true));
		else
			m_Ramp.SetStateByName(m_Def.m_sRampClosedState);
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

	//! Crew from the catalog entry, pilot seats first (as the airfield resupply flights)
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
		}
	}

	protected float Speed()
	{
		if (!m_Aircraft.GetPhysics())
			return 0;
		return m_Aircraft.GetPhysics().GetVelocity().Length();
	}

	protected static vector Flat(vector v)
	{
		v[1] = 0;
		return v;
	}

	Faction GetFaction()
	{
		FactionManager fm = GetGame().GetFactionManager();
		if (!fm)
			return null;
		return fm.GetFactionByKey(m_sFaction);
	}

	protected void DeleteAircraft()
	{
		// paratroopers still aboard (never jumped) go with it
		foreach (IEntity t : m_aTroops)
		{
			if (t && m_Drop && m_Drop.IsPassenger(t) && SCR_PossessingManagerComponent.GetPlayerIdFromControlledEntity(t) <= 0)
				SCR_EntityHelper.DeleteEntityAndChildren(t);
		}
		R3D_AirCrew.Remove(m_aCrew, m_Aircraft);
		m_Aircraft = null;
	}

	protected bool m_bOver;

	bool IsOver()
	{
		return m_bOver;
	}

	//! The flight is over: the aircraft and its crew go; a pallet still in its hold goes with it
	void Cleanup()
	{
		m_bOver = true;
		DeleteAircraft();
		// a pallet that never settled
		if (m_Pallet && !m_bLanded)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Pallet);
		m_Pallet = null;
		if (m_Wreck)
			GetGame().GetCallqueue().CallLater(SCR_EntityHelper.DeleteEntityAndChildren, 300000, false, m_Wreck);
		if (m_Panel)
			m_Panel.SetFlight(m_eKind, false);
	}
}
