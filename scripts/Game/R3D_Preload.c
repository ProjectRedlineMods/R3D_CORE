//! The first-time cost of an aircraft is paid when the game starts instead of in play.
//!
//! The first entity of a big prefab that a game creates loads its meshes, materials and the rest: the first large aircraft to
//! stream in to a client took about 100 ms, one frame, and every one after it about 5 ms for the rest of the session
//! (the engine keeps them once loaded). A dedicated server pays it too: a stick of paratroopers' first canopies
//! held a server frame for 30-45 ms. So when the game starts, every machine creates each registered prefab once, out of
//! sight and not replicated, one a frame, and deletes it the next frame (a server before any player has joined).
//!
//! Core registers its parachutes and pallet. An aircraft mod registers its own prefabs with a modded class that calls
//! super, so the lists of several mods add up:
//!
//!   modded class R3D_Preload
//!   {
//!       override void CollectPrefabs(notnull array<ResourceName> prefabs)
//!       {
//!           super.CollectPrefabs(prefabs);
//!           prefabs.Insert("{GUID}Prefabs/Vehicles/FixedWing/MyAircraft/MyAircraft.et");
//!       }
//!   }
//!
//! Register a base prefab, not every variant: variants share its meshes, and each one loaded here stays in memory.
class R3D_Preload
{
	protected static ref R3D_Preload s_Instance;

	static const float HEIGHT = 2000;	// metres above the middle of the map
	static const float MIN_CLEARANCE = 200;	// at least this far above the ground there, whatever the map's ceiling

	protected ref array<ResourceName> m_aPrefabs = {};
	protected int m_iNext;
	protected IEntity m_Created;
	protected BaseWorld m_World;	// the world being preloaded

	//------------------------------------------------------------------------------------------------
	//! The prefabs to load once. Core: the parachute canopies and the cargo pallet. Aircraft mods add theirs (see above).
	void CollectPrefabs(notnull array<ResourceName> prefabs)
	{
		R3D_ParachuteCatalog.CollectPrefabs(prefabs);	// what the settings use now
		prefabs.Insert(R3D_AirDropSystem.PALLET_PREFAB);
		foreach (R3D_AirDropFaction faction : R3D_AirDropCatalog.GetAll())
		{
			if (!faction.m_sPallet.IsEmpty() && !prefabs.Contains(faction.m_sPallet))
				prefabs.Insert(faction.m_sPallet);
			if (!faction.m_sArms.IsEmpty() && !prefabs.Contains(faction.m_sArms))
				prefabs.Insert(faction.m_sArms);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Called each time a game starts (R3D_Game.c): a new world is preloaded afresh (prefabs already loaded cost only a
	//! few milliseconds), and an earlier run that has not finished is stopped
	static void Start()
	{
		if (s_Instance)
			s_Instance.Stop();
		s_Instance = new R3D_Preload();
		s_Instance.CollectPrefabs(s_Instance.m_aPrefabs);
		if (s_Instance.m_aPrefabs.IsEmpty())
			return;
		GetGame().GetCallqueue().CallLater(s_Instance.Step, 0, true);
	}

	//------------------------------------------------------------------------------------------------
	protected void Stop()
	{
		GetGame().GetCallqueue().Remove(Step);
		if (m_Created)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Created);
		m_Created = null;
	}

	//------------------------------------------------------------------------------------------------
	//! Once a frame: deletes the last one made, then makes the next
	protected void Step()
	{
		if (m_Created)
		{
			SCR_EntityHelper.DeleteEntityAndChildren(m_Created);
			m_Created = null;
		}
		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return;	// the world is still loading
		if (!m_World)
			m_World = world;
		if (world != m_World || m_iNext >= m_aPrefabs.Count())
		{
			Stop();	// done, or the world it was preloading has gone
			return;
		}
		ResourceName prefab = m_aPrefabs[m_iNext];
		m_iNext++;
		Resource res = Resource.Load(prefab);
		if (!res || !res.IsValid())
		{
			Print("R3D_Preload: prefab not found: " + prefab, LogLevel.WARNING);
			return;
		}
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.MatrixIdentity4(sp.Transform);
		sp.Transform[3] = OutOfSight(world);
		m_Created = GetGame().SpawnEntityPrefabLocal(res, world, sp);
		if (!m_Created)
			return;
		// loaded by now; for its one frame it is neither drawn nor simulated
		m_Created.ClearFlags(EntityFlags.VISIBLE, true);
		Physics ph = m_Created.GetPhysics();
		if (ph)
			ph.SetActive(ActiveState.INACTIVE);
	}

	//------------------------------------------------------------------------------------------------
	//! High above the middle of the map: HEIGHT above the ground, kept inside the map's bounds, but never less than
	//! MIN_CLEARANCE above the ground
	protected vector OutOfSight(BaseWorld world)
	{
		vector mins, maxs;
		world.GetBoundBox(mins, maxs);
		vector p = (mins + maxs) * 0.5;
		float ground = world.GetSurfaceY(p[0], p[2]);
		p[1] = Math.Max(Math.Min(ground + HEIGHT, maxs[1] - 100), ground + MIN_CLEARANCE);
		return p;
	}
}