//! Shows cargo being offloaded over an aircraft's ramp: each pallet rolls aft along the bay floor from its slot to the
//! ramp hinge, down the lowered ramp to the ground, then off to one side. The server only replicates when the offload
//! started and how many pallets; every machine that draws (players, not a dedicated server) moves its own local, physics-
//! free copies of the pallet prop on that shared timeline, so all players see the same pallets at the same time.
//! The pallets stay where they were set down for a while (m_fLingerSeconds), also after the aircraft has gone.
//! The aircraft's own setup (slots, ramp points, prop) is data on this component in the aircraft prefab.
class R3D_CargoOffloadComponentClass : ScriptGameComponentClass
{
}

class R3D_CargoOffloadComponent : ScriptGameComponent
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Prop shown as one pallet of cargo (visual only: spawned locally, physics removed)", "et")]
	protected ResourceName m_sPalletPrefab;

	[Attribute(desc: "Pallet slots on the bay floor, aircraft model space (first is offloaded first: put the aftmost first)")]
	protected ref array<vector> m_aSlots;

	[Attribute("0 0 0", UIWidgets.EditBox, "Top of the ramp (hinge), on the floor, aircraft model space")]
	protected vector m_vRampTop;

	[Attribute("0 0 0", UIWidgets.EditBox, "Foot of the lowered ramp, aircraft model space (height is taken from the ground)")]
	protected vector m_vRampFoot;

	[Attribute(desc: "Where pallets are set down, aircraft model space (height from the ground); used in turn")]
	protected ref array<vector> m_aDropSpots;

	[Attribute("6", UIWidgets.EditBox, "Seconds one pallet takes from its slot to where it is set down")]
	protected float m_fPalletSeconds;

	[Attribute("180", UIWidgets.EditBox, "Seconds the set-down pallets stay before they are removed")]
	protected float m_fLingerSeconds;

	[Attribute("250", UIWidgets.EditBox, "Supplies one pallet stands for")]
	protected int m_iSuppliesPerPallet;

	[Attribute("0 0 0", UIWidgets.EditBox, "Inside of the aircraft for finding players on board: low corner, aircraft model space, ramp included (both corners 0 0 0: only seated players and those moving with the aircraft are found)")]
	protected vector m_vInsideMin;

	[Attribute("0 0 0", UIWidgets.EditBox, "Inside of the aircraft: high corner, aircraft model space")]
	protected vector m_vInsideMax;

	[Attribute("0 0 0", UIWidgets.EditBox, "Clear spot on the ground where players found on board are put before the ramp closes, aircraft model space (0 0 0: 5 m behind the aircraft)")]
	protected vector m_vClearSpot;

	[RplProp(onRplName: "OnOffloadRpl")]
	protected int m_iPallets;
	[RplProp(onRplName: "OnOffloadRpl")]
	protected float m_fInterval;
	[RplProp(onRplName: "OnOffloadRpl")]
	protected WorldTimestamp m_Start;
	[RplProp(onRplName: "OnOffloadRpl")]
	protected int m_iOffloadId;
	[RplProp(onRplName: "OnOffloadRpl")]
	protected float m_fStopAt = -1;	// seconds after the start the offload was stopped (pallets not yet set down vanish)

	protected ref array<IEntity> m_aProps = {};
	protected ref array<vector> m_aDropWorld = {};
	protected vector m_vFootWorld;
	protected int m_iShownId = -1;

	//------------------------------------------------------------------------------------------------
	//! Server: start offloading `pallets` pallets, one every `interval` seconds, from now
	void StartOffload(int pallets, float interval)
	{
		if (!Replication.IsServer())
			return;
		m_iPallets = Math.Min(pallets, SlotCount());
		m_fInterval = Math.Max(interval, 0.5);
		m_Start = ChimeraWorld.CastFrom(GetOwner().GetWorld()).GetServerTimestamp();
		m_iOffloadId++;
		m_fStopAt = -1;
		Replication.BumpMe();
		OnOffloadRpl();
	}

	int GetSuppliesPerPallet()
	{
		return Math.Max(m_iSuppliesPerPallet, 1);
	}

	//! A world point is inside (or on the ramp of) the aircraft
	bool IsInside(vector world)
	{
		if (m_vInsideMin == vector.Zero && m_vInsideMax == vector.Zero)
			return false;	// not set
		vector l = GetOwner().CoordToLocal(world);
		for (int a = 0; a < 3; a++)
		{
			if (l[a] < m_vInsideMin[a] || l[a] > m_vInsideMax[a])
				return false;
		}
		return true;
	}

	//! The clear spot behind the aircraft, on the ground
	vector GetClearSpot()
	{
		vector spot = m_vClearSpot;
		if (spot == vector.Zero)	// not set: 5 m behind the aircraft
		{
			vector mins, maxs;
			GetOwner().GetBounds(mins, maxs);
			spot[2] = mins[2] - 5;
		}
		vector p = GetOwner().CoordToParent(spot);
		p[1] = GetOwner().GetWorld().GetSurfaceY(p[0], p[2]);
		return p;
	}

	//! Server: stop the offload now (e.g. the base was lost): pallets already set down stay, the rest vanish
	void StopOffload()
	{
		if (!Replication.IsServer() || m_iPallets <= 0)
			return;
		m_fStopAt = ChimeraWorld.CastFrom(GetOwner().GetWorld()).GetServerTimestamp().DiffMilliseconds(m_Start) / 1000.0;
		Replication.BumpMe();
		OnOffloadRpl();
	}

	//! Pallet i is shown: set down before any stop
	protected bool Shown(int i)
	{
		return m_fStopAt < 0 || PalletDownAt(i) <= m_fStopAt;
	}

	//! Most pallets this aircraft can show
	int SlotCount()
	{
		if (!m_aSlots)
			return 0;
		return m_aSlots.Count();
	}

	//! Seconds after the start at which pallet i is set down
	float PalletDownAt(int i)
	{
		return i * m_fInterval + m_fPalletSeconds;
	}

	//! Seconds from the start until the last pallet is set down
	float Duration(int pallets, float interval)
	{
		if (pallets <= 0)
			return 0;
		return (pallets - 1) * Math.Max(interval, 0.5) + m_fPalletSeconds;
	}

	//! Pallets in the current (or last) offload
	//! Pallets this machine is moving right now (local props; once all are set down they are handed to the leftovers
	//! and no longer counted here)
	int GetShownCount()
	{
		int n;
		foreach (IEntity e : m_aProps)
		{
			if (e)
				n++;
		}
		return n;
	}

	int GetPalletCount()
	{
		return m_iPallets;
	}

	float GetPalletSeconds()
	{
		return m_fPalletSeconds;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnOffloadRpl()
	{
		if (System.IsConsoleApp())
			return;	// a dedicated server draws nothing
		SetEventMask(GetOwner(), EntityEvent.FRAME);
	}

	override event protected bool OnTicksOnRemoteProxy()
	{
		return true;
	}

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (m_iPallets > 0)
			OnOffloadRpl();
	}

	//! Pallet i's world transform at `t` seconds after the start
	protected void PalletTransform(int i, float t, out vector mat[4])
	{
		IEntity owner = GetOwner();
		owner.GetWorldTransform(mat);
		float local = t - i * m_fInterval;
		vector slot = owner.CoordToParent(m_aSlots[i]);
		vector top = owner.CoordToParent(m_vRampTop);
		vector foot = m_vFootWorld;
		vector drop = m_aDropWorld[i % m_aDropWorld.Count()];
		float dBay = vector.Distance(slot, top);
		float dRamp = vector.Distance(top, foot);
		float dOut = vector.Distance(foot, drop);
		float total = dBay + dRamp + dOut;
		float s = Math.Clamp(local / Math.Max(m_fPalletSeconds, 0.01), 0, 1) * total;
		vector p;
		if (s <= dBay)
			p = slot + (top - slot) * (s / Math.Max(dBay, 0.01));
		else if (s <= dBay + dRamp)
			p = top + (foot - top) * ((s - dBay) / Math.Max(dRamp, 0.01));
		else
			p = foot + (drop - foot) * ((s - dBay - dRamp) / Math.Max(dOut, 0.01));
		mat[3] = p;
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (m_iPallets <= 0 || m_sPalletPrefab.IsEmpty() || SlotCount() == 0)
			return;
		ChimeraWorld world = ChimeraWorld.CastFrom(owner.GetWorld());
		float t = world.GetServerTimestamp().DiffMilliseconds(m_Start) / 1000.0;
		if (t < 0)
			return;
		if (m_iShownId != m_iOffloadId)
		{
			// a machine that joins or sees the aircraft after the offload is over shows nothing (the aircraft may have moved)
			if (t > Duration(m_iPallets, m_fInterval) + 1)
			{
				m_iShownId = m_iOffloadId;
				ClearEventMask(owner, EntityEvent.FRAME);
				return;
			}
			SpawnProps();
		}
		if (m_aProps.IsEmpty())
		{
			ClearEventMask(owner, EntityEvent.FRAME);	// all set down before, or none to show
			return;
		}
		bool moving;
		foreach (int i, IEntity e : m_aProps)
		{
			if (!e)
				continue;
			if (!Shown(i))
			{
				SCR_EntityHelper.DeleteEntityAndChildren(e);
				m_aProps[i] = null;
				continue;
			}
			vector mat[4];
			PalletTransform(i, t, mat);
			e.SetWorldTransform(mat);
			e.Update();
			if (t < PalletDownAt(i))
				moving = true;
		}
		if (!moving)
		{
			// all set down: they stay put (no longer follow the aircraft) and are removed later
			R3D_CargoOffloadLeftovers.Keep(m_aProps, m_fLingerSeconds);
			m_aProps = {};
			ClearEventMask(owner, EntityEvent.FRAME);
		}
	}

	protected void SpawnProps()
	{
		m_iShownId = m_iOffloadId;
		IEntity owner = GetOwner();
		Resource res = Resource.Load(m_sPalletPrefab);
		if (!res || !res.IsValid())
			return;
		BaseWorld world = owner.GetWorld();
		// ground points fixed when the offload starts (the aircraft stands still)
		m_vFootWorld = OnGround(owner.CoordToParent(m_vRampFoot));
		m_aDropWorld.Clear();
		if (m_aDropSpots)
		{
			foreach (vector d : m_aDropSpots)
				m_aDropWorld.Insert(OnGround(owner.CoordToParent(d)));
		}
		if (m_aDropWorld.IsEmpty())
			m_aDropWorld.Insert(m_vFootWorld);
		for (int i = 0; i < m_iPallets; i++)
		{
			EntitySpawnParams sp = new EntitySpawnParams();
			sp.TransformMode = ETransformMode.WORLD;
			owner.GetWorldTransform(sp.Transform);
			sp.Transform[3] = owner.CoordToParent(m_aSlots[i]);
			IEntity e = GetGame().SpawnEntityPrefabLocal(res, world, sp);
			if (!e)
				continue;
			R3D_CargoOffloadLeftovers.NoPhysics(e);
			m_aProps.Insert(e);
		}
	}

	protected vector OnGround(vector p)
	{
		p[1] = GetOwner().GetWorld().GetSurfaceY(p[0], p[2]);
		return p;
	}

	override void OnDelete(IEntity owner)
	{
		// pallets still on their way when the aircraft goes: leave them where they are
		R3D_CargoOffloadLeftovers.Keep(m_aProps, m_fLingerSeconds);
		m_aProps = {};
		super.OnDelete(owner);
	}
}

//! Pallets set down by R3D_CargoOffloadComponent: kept for a while after the aircraft has left, then removed
class R3D_CargoOffloadLeftovers
{
	protected static ref array<IEntity> s_aProps = {};
	protected static ref array<int> s_aUntil = {};	// ms, tick counts

	static void Keep(array<IEntity> props, float seconds)
	{
		if (!props || props.IsEmpty())
			return;
		int until = System.GetTickCount() + Math.Round(seconds * 1000);
		foreach (IEntity e : props)
		{
			if (!e)
				continue;
			s_aProps.Insert(e);
			s_aUntil.Insert(until);
		}
		GetGame().GetCallqueue().Remove(Sweep);
		GetGame().GetCallqueue().CallLater(Sweep, 5000, true);
	}

	static void Sweep()
	{
		int now = System.GetTickCount();
		for (int i = s_aProps.Count() - 1; i >= 0; i--)
		{
			if (s_aProps[i] && s_aUntil[i] - now > 0)
				continue;
			if (s_aProps[i])
				SCR_EntityHelper.DeleteEntityAndChildren(s_aProps[i]);
			s_aProps.Remove(i);
			s_aUntil.Remove(i);
		}
		if (s_aProps.IsEmpty())
			GetGame().GetCallqueue().Remove(Sweep);
	}

	//! A visual-only prop: no collisions (the aircraft taxis past it, players walk through it)
	static void NoPhysics(IEntity e)
	{
		Physics ph = e.GetPhysics();
		if (ph)
			ph.Destroy();
		IEntity ch = e.GetChildren();
		while (ch)
		{
			NoPhysics(ch);
			ch = ch.GetSibling();
		}
	}
}
