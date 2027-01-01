//! Game Master: an entry point, where aircraft called in from off the map come from (Arma Reforger). Placed anywhere, best near
//! the edge of the map; the aircraft appears further out, away from the middle of the map. With it selected, the command bar
//! gives tasks as for a placed aircraft: each order brings one aircraft, which leaves again the way it came or lands (Park).
//! Which aircraft, its stores and side are the entry point's properties.

[ComponentEditorProps(category: "R3D/AirOps", description: "Game master: where aircraft called in from off the map come from")]
class R3D_EditableFlightEntryComponentClass : SCR_EditableSystemComponentClass
{
}

class R3D_EditableFlightEntryComponent : SCR_EditableSystemComponent
{
	[Attribute("6", UIWidgets.EditBox, "How far out from here the aircraft appears, km"), RplProp()]
	protected float m_fDistanceKm;

	[Attribute("0", UIWidgets.EditBox, "Height above the ground it appears at, metres (0: the aircraft's usual height)"), RplProp()]
	protected float m_fHeight;

	[RplProp()]
	protected int m_iAircraft;	// in R3D_FlightProfiles.GetAircraft

	[RplProp()]
	protected int m_iLoadout = -1;	// -1: as its prefab has it

	[RplProp()]
	protected string m_sSide;	// empty: the aircraft's usual one

	protected ref array<ref R3D_FlightTask> m_aTasks = {};	// server: for the next one

	//------------------------------------------------------------------------------------------------
	int GetAircraftIndex() { return m_iAircraft; }
	int GetLoadout() { return m_iLoadout; }
	string GetSide() { return m_sSide; }
	float GetDistanceKm() { return m_fDistanceKm; }
	float GetHeight() { return m_fHeight; }

	//! Every machine
	ResourceName GetAircraftPrefab()
	{
		array<ResourceName> all = {};
		R3D_FlightProfiles.GetAircraft(all);
		if (!all.IsIndexValid(m_iAircraft))
			return "";
		return all[m_iAircraft];
	}

	//! Server
	void Set(int aircraft, int loadout, string side, float distanceKm, float height)
	{
		bool changed = aircraft != m_iAircraft;
		if (changed)
			loadout = -1;	// another aircraft's stores
		m_iAircraft = aircraft;
		if (changed)
		{
			ResourceName prefab = GetAircraftPrefab();
			foreach (R3D_FlightTask task : m_aTasks)
			{
				if (task.m_Point)
					task.m_Point.SetAircraftPrefab(prefab);
			}
		}
		m_iLoadout = loadout;
		m_sSide = side;
		m_fDistanceKm = distanceKm;
		m_fHeight = height;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void AddTask(notnull R3D_FlightTask task)
	{
		if (task.m_eTask == R3D_EFlightTask.PARK)
		{
			foreach (R3D_FlightTask old : m_aTasks)
			{
				if (old.m_eTask != R3D_EFlightTask.PARK)
					continue;
				if (old.m_Point)
					old.m_Point.RemoveMarker();
				m_aTasks.RemoveItemOrdered(old);
				break;
			}
		}
		m_aTasks.Insert(task);
	}

	void RemoveTask(R3D_FlightTask task)
	{
		m_aTasks.RemoveItemOrdered(task);
	}

	//! Where it appears: out from the middle of the map
	vector GetSpawnPosition()
	{
		vector mins, maxs;
		GetGame().GetWorldEntity().GetWorldBounds(mins, maxs);
		vector pos = GetOwner().GetOrigin();
		vector away = pos - (mins + maxs) * 0.5;
		away[1] = 0;
		if (away.Length() < 1)
			away = "0 0 1";
		away.Normalize();
		vector from = pos + away * (m_fDistanceKm * 1000);
		float height = m_fHeight;
		if (height <= 0)
			height = R3D_FlightProfiles.For(GetAircraftPrefab()).m_fHeight;
		// clear of the ground all the way in to the entry point
		float ground = Math.Max(GetGame().GetWorld().GetSurfaceY(from[0], from[2]), GetGame().GetWorld().GetSurfaceY(pos[0], pos[2]));
		from[1] = Math.Max(ground, 0) + height;
		return from;
	}

	//! The last marker takes its order immediately, before the placement delay.
	array<ref R3D_FlightTask> TakeOrder()
	{
		array<ref R3D_FlightTask> tasks = m_aTasks;
		m_aTasks = {};
		return tasks;
	}

	void CallIn(int playerId = 0)
	{
		if (Replication.IsServer())
			Submit(TakeOrder(), playerId);
	}

	void Submit(notnull array<ref R3D_FlightTask> tasks, int playerId)
	{
		if (!Replication.IsServer() || tasks.IsEmpty() || !GetOwner())
			return;
		string side = m_sSide;
		string why = R3D_PlannedFlight.Call(GetAircraftPrefab(), GetSpawnPosition(), tasks, side, m_iLoadout, playerId);
		if (why.IsEmpty())
			return;
		R3D_AirResupplySystem.NotifyPlayer(playerId, why);
		foreach (R3D_FlightTask t : tasks)
		{
			if (t.m_Point)
				t.m_Point.RemoveMarker();
		}
	}

	override void OnDelete(IEntity owner)
	{
		foreach (R3D_FlightTask t : m_aTasks)
		{
			if (t.m_Point)
				t.m_Point.RemoveMarker();
		}
		m_aTasks.Clear();
		super.OnDelete(owner);
	}
}
