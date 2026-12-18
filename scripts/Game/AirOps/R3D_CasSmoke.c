//! A friendly identification signal only. This helper never selects an attack point or releases a weapon.
class R3D_CasSmoke
{
	static const int NONE = 0;
	static const int GREEN = 1;
	static const int RED = 2;
	static const int VIOLET = 3;
	static const int YELLOW = 4;
	static const int WHITE = 5;

	static const float FRIEND_RADIUS = 20;
	protected int m_iColor;
	protected ref array<vector> m_aSignals = {};

	static string Name(int color)
	{
		switch (color)
		{
			case GREEN: return "Green";
			case RED: return "Red";
			case VIOLET: return "Violet";
			case YELLOW: return "Yellow";
			case WHITE: return "White";
		}
		return "None";
	}

	//! Use the native canister identities. Generic smoke effects, flares and smoke rounds are not identification signals.
	protected static int CanisterColor(string prefab)
	{
		if (prefab.EndsWith("Prefabs/Weapons/Grenades/M18/Smoke_M18_Green.et"))
			return GREEN;
		if (prefab.EndsWith("Prefabs/Weapons/Grenades/M18/Smoke_M18_Red.et") || prefab.EndsWith("Prefabs/Weapons/Grenades/M18/Smoke_M18_Red_Repeating.et"))
			return RED;
		if (prefab.EndsWith("Prefabs/Weapons/Grenades/M18/Smoke_M18_Violet.et") || prefab.EndsWith("Prefabs/Weapons/Grenades/M18/Smoke_M18_Violet_Repeating.et"))
			return VIOLET;
		if (prefab.EndsWith("Prefabs/Weapons/Grenades/M18/Smoke_M18_Yellow.et"))
			return YELLOW;
		if (prefab.EndsWith("Prefabs/Weapons/Grenades/Smoke_ANM8HC.et"))
			return WHITE;
		return NONE;
	}

	protected bool Collect(IEntity entity)
	{
		if (!entity || entity.GetParent())
			return true;
		TimerTriggerComponent timer = TimerTriggerComponent.Cast(entity.FindComponent(TimerTriggerComponent));
		if (!timer || !timer.WasTriggered() || !entity.GetPrefabData())
			return true;
		if (CanisterColor(entity.GetPrefabData().GetPrefabName()) != m_iColor)
			return true;
		InventoryItemComponent item = InventoryItemComponent.Cast(entity.FindComponent(InventoryItemComponent));
		if (!item || !item.GetParentSlot())
			m_aSignals.Insert(entity.GetOrigin());
		return true;
	}

	protected void Scan(vector centre, float radius, int color)
	{
		m_iColor = color;
		GetGame().GetWorld().QueryEntitiesBySphere(centre, radius, Collect, null, EQueryEntitiesFlags.DYNAMIC);
	}

	//! Only the server verifies a declared color. A signal requires a triggered canister still present in
	//! the world and a living friendly nearby. Never query the world recursively from a query callback.
	static bool Find(Faction faction, vector centre, float radius, int color, out vector mark)
	{
		mark = vector.Zero;
		if (!Replication.IsServer() || !faction || radius <= 0 || color < GREEN || color > WHITE)
			return false;
		R3D_CasSmoke search = new R3D_CasSmoke();
		search.Scan(centre, radius, color);
		bool found;
		float nearest = radius;
		foreach (vector signal : search.m_aSignals)
		{
			float distance = vector.Distance(centre, signal);
			if (distance > nearest || !R3D_AirAction_Attack.RadioFriendliesNear(faction, signal, FRIEND_RADIUS))
				continue;
			mark = signal;
			nearest = distance;
			found = true;
		}
		return found;
	}
}
