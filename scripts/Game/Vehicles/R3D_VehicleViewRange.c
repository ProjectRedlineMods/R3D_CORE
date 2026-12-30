//! Arma Reforger: vehicles are sent to a player's machine from further out than the normal network range (about 1.2 km).
//! Server only. Each vehicle, and everyone in it, within the range of a player is kept on that player's machine
//! (RplComponent.EnableStreamingConNode); past the range the normal streaming decides again.
//! Prefabs/Vehicles/Core/Vehicle_Base.et lets the game draw vehicles that are small on the screen. See docs/VIEW_RANGE.md.

//! Server settings in $profile:R3D/ViewRange.json, written with these values at the first start, read at each game start
class R3D_VehicleViewRangeSettings
{
	static const string FOLDER = "$profile:R3D";
	static const string FILE = "$profile:R3D/ViewRange.json";

	float m_fVehicles = 3000;	// m, 0: normal game
	int m_iMaxPerPlayer = 150;	// no more than this many vehicles and people in them kept for one player

	void Load()
	{
		if (!FileIO.FileExists(FILE))
		{
			Write();
			return;
		}
		JsonLoadContext ctx = new JsonLoadContext();
		if (!ctx.LoadFromFile(FILE))
		{
			Print("R3D_VehicleViewRange: cannot read " + FILE + ", defaults used", LogLevel.WARNING);
			return;
		}
		// a value left out of the file keeps its default
		ctx.ReadValue("vehicles", m_fVehicles);
		ctx.ReadValue("maxPerPlayer", m_iMaxPerPlayer);
		m_fVehicles = Math.Clamp(m_fVehicles, 0, 10000);
		m_iMaxPerPlayer = Math.ClampInt(m_iMaxPerPlayer, 0, 2000);
	}

	protected void Write()
	{
		FileIO.MakeDirectory(FOLDER);
		PrettyJsonSaveContext ctx = new PrettyJsonSaveContext();
		if (!ctx.WriteValue("vehicles", m_fVehicles) || !ctx.WriteValue("maxPerPlayer", m_iMaxPerPlayer) || !ctx.SaveToFile(FILE))
			Print("R3D_VehicleViewRange: cannot write " + FILE, LogLevel.WARNING);
	}
}

class R3D_VehicleViewRangeEntry
{
	IEntity m_Entity;	// null once deleted
	bool m_bCharacter;
	ref set<int> m_aKeptFor = new set<int>();	// player ids
}

class R3D_VehicleViewRange
{
	static const float LET_GO = 1.1;	// let go past this times the range, so nothing flickers at the edge
	static const int TICK = 200;		// ms
	static const int PARTS = 5;			// every entity is looked at once in this many ticks

	protected static ref R3D_VehicleViewRange s_Instance;
	protected static ref array<ref R3D_VehicleViewRangeEntry> s_aEntries;	// made on first use

	protected ref R3D_VehicleViewRangeSettings m_Settings = new R3D_VehicleViewRangeSettings();
	protected ref map<int, int> m_mKept = new map<int, int>();	// player id, entities kept for them
	protected ref array<int> m_aIds = {};
	protected ref array<vector> m_aAt = {};
	protected ref array<IEntity> m_aWho = {};
	protected int m_iPart;

	static void Register(notnull IEntity entity, bool character)
	{
		if (!Replication.IsServer() || !GetGame().InPlayMode())
			return;
		if (!s_aEntries)
			s_aEntries = {};
		R3D_VehicleViewRangeEntry entry = new R3D_VehicleViewRangeEntry();
		entry.m_Entity = entity;
		entry.m_bCharacter = character;
		s_aEntries.Insert(entry);
	}

	static void Start()
	{
		Stop();
		if (!Replication.IsServer() || !Replication.IsRunning())
			return;
		s_Instance = new R3D_VehicleViewRange();
		s_Instance.m_Settings.Load();
		Print(string.Format("R3D_VehicleViewRange: vehicles %1 m, at most %2 per player", s_Instance.m_Settings.m_fVehicles, s_Instance.m_Settings.m_iMaxPerPlayer), LogLevel.NORMAL);
		GetGame().GetCallqueue().CallLater(s_Instance.Tick, TICK, true);
	}

	static void Stop()
	{
		if (s_Instance && GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(s_Instance.Tick);
		s_Instance = null;
	}

	//! For mission scripts and tests: another range from now on (server), m, 0: normal game
	static void SetRange(float vehicles)
	{
		if (s_Instance)
			s_Instance.m_Settings.m_fVehicles = Math.Clamp(vehicles, 0, 10000);
	}

	//! A connection that is gone needs no call to undo, and the same id can come back on a new one
	static void Forget(int playerId)
	{
		if (s_aEntries)
		{
			foreach (R3D_VehicleViewRangeEntry entry : s_aEntries)
			{
				int i = entry.m_aKeptFor.Find(playerId);
				if (i != -1)
					entry.m_aKeptFor.Remove(i);
			}
		}
		if (s_Instance)
			s_Instance.m_mKept.Remove(playerId);
	}

	protected void LookAtPlayers()
	{
		m_aIds.Clear();
		m_aAt.Clear();
		m_aWho.Clear();
		PlayerManager players = GetGame().GetPlayerManager();
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (int id : ids)
		{
			IEntity who = players.GetPlayerControlledEntity(id);
			PlayerController controller = players.GetPlayerController(id);
			// the host of a listen server has everything already
			if (!who || !controller || controller.GetRplIdentity() == RplIdentity.Local())
				continue;
			m_aIds.Insert(id);
			m_aAt.Insert(who.GetOrigin());
			m_aWho.Insert(who);
		}
	}

	//! People count only while they sit in a vehicle: the game does not draw people on foot past about 1 km
	protected float RangeOf(notnull R3D_VehicleViewRangeEntry entry)
	{
		if (!entry.m_bCharacter)
			return m_Settings.m_fVehicles;
		ChimeraCharacter character = ChimeraCharacter.Cast(entry.m_Entity);
		if (!character || !character.IsInVehicle())
			return 0;
		return m_Settings.m_fVehicles;
	}

	protected void Tick()
	{
		if (!s_aEntries)
			return;
		if (m_iPart == 0)
		{
			for (int i = s_aEntries.Count() - 1; i >= 0; i--)
			{
				if (s_aEntries[i].m_Entity)
					continue;
				foreach (int id : s_aEntries[i].m_aKeptFor)
					Count(id, -1);
				s_aEntries.Remove(i);
			}
		}
		LookAtPlayers();
		for (int i = m_iPart; i < s_aEntries.Count(); i += PARTS)
			Update(s_aEntries[i]);
		m_iPart = (m_iPart + 1) % PARTS;
	}

	protected void Count(int id, int change)
	{
		int n;
		m_mKept.Find(id, n);
		m_mKept.Set(id, n + change);
	}

	protected void Update(notnull R3D_VehicleViewRangeEntry entry)
	{
		if (!entry.m_Entity)
			return;
		float range = RangeOf(entry);
		if (range <= 0 && entry.m_aKeptFor.IsEmpty())
			return;
		RplComponent rpl = RplComponent.Cast(entry.m_Entity.FindComponent(RplComponent));
		if (!rpl || !rpl.Id().IsValid())
			return;
		vector here = entry.m_Entity.GetOrigin();
		foreach (int i, int id : m_aIds)
		{
			bool kept = entry.m_aKeptFor.Contains(id);
			float limit = range;
			if (kept)
				limit *= LET_GO;
			bool keep = limit > 0 && m_aWho[i] != entry.m_Entity && vector.DistanceSq(m_aAt[i], here) < limit * limit;
			if (keep == kept)
				continue;
			int n;
			m_mKept.Find(id, n);
			if (keep && n >= m_Settings.m_iMaxPerPlayer)
				continue;
			// the engine counts these calls: exactly one (true) for each (false)
			rpl.EnableStreamingConNode(GetGame().GetPlayerManager().GetPlayerController(id).GetRplIdentity(), !keep);
			if (keep)
			{
				entry.m_aKeptFor.Insert(id);
				Count(id, 1);
			}
			else
			{
				entry.m_aKeptFor.Remove(entry.m_aKeptFor.Find(id));
				Count(id, -1);
			}
		}
	}
}

modded class Vehicle
{
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		// R3D aircraft have a range of their own: m_fStreamRange, 3000 m
		if (!FindComponent(R3D_NwkPlaneMovementComponent))
			R3D_VehicleViewRange.Register(this, false);
	}
}

modded class SCR_ChimeraCharacter
{
	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		R3D_VehicleViewRange.Register(this, true);
	}
}

modded class SCR_BaseGameMode
{
	protected override void OnGameStart()
	{
		super.OnGameStart();
		R3D_VehicleViewRange.Start();
	}

	protected override void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		super.OnPlayerDisconnected(playerId, cause, timeout);
		R3D_VehicleViewRange.Forget(playerId);
	}
}
