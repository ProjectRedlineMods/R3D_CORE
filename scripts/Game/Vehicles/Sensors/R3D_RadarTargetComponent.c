[ComponentEditorProps(category: "R3D/Radar", description: "Can be found by an R3D_RadarComponent. How large it looks to a radar from each side")]
class R3D_RadarTargetComponentClass : ScriptComponentClass
{
}

//! Something a radar can find: an aircraft, a helicopter, a ship. A radar reaches its full range for size 1; 16 times the
//! size is found from twice as far, a sixteenth from half as far. Set in the aircraft's own mod. The game's helicopters are
//! found without it, as size 1.
class R3D_RadarTargetComponent : ScriptComponent
{
	[Attribute("1 1 1", UIWidgets.EditBox, "Size seen from the side, from above or below, and from ahead or behind (1: found at the radar's full range)")]
	protected vector m_vSize;

	//! Its size seen from a world position
	float GetSizeFrom(vector from)
	{
		vector dir = GetOwner().VectorToLocal(vector.Direction(GetOwner().GetOrigin(), from).Normalized());
		return Math.AbsFloat(dir[0]) * m_vSize[0] + Math.AbsFloat(dir[1]) * m_vSize[1] + Math.AbsFloat(dir[2]) * m_vSize[2];
	}

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		R3D_RadarTargets.Add(owner);
	}
}

//! Everything a radar can find (server)
class R3D_RadarTargets
{
	//! Still there to be found: neither deleted nor destroyed
	static bool IsThere(IEntity target)
	{
		if (!target || target.IsDeleted())
			return false;
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.GetDamageManager(target);
		return !damage || damage.GetState() != EDamageState.DESTROYED;
	}

	protected static ref array<IEntity> s_aAll = {};

	//! Server: a mod can add an entity without the component; it counts as size 1. It drops out when it is deleted.
	static void Add(IEntity entity)
	{
		if (entity && GetGame() && GetGame().InPlayMode() && Replication.IsServer() && !GetAll().Contains(entity))
			s_aAll.Insert(entity);
	}

	//! Do not change the list
	static array<IEntity> GetAll()
	{
		for (int i = s_aAll.Count() - 1; i >= 0; i--)
		{
			if (!s_aAll[i])
				s_aAll.Remove(i);
		}
		return s_aAll;
	}

	static float GetSizeFrom(IEntity entity, vector from)
	{
		R3D_RadarTargetComponent target = R3D_RadarTargetComponent.Cast(entity.FindComponent(R3D_RadarTargetComponent));
		if (target)
			return Math.Max(target.GetSizeFrom(from), 0);
		return 1;
	}

	//! World position of its middle
	static vector GetCentre(IEntity entity)
	{
		vector mins, maxs;
		entity.GetBounds(mins, maxs);
		return entity.CoordToParent((mins + maxs) * 0.5);
	}
}

//! The game's helicopters, and those other mods build on them
modded class SCR_HelicopterDamageManagerComponent
{
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		R3D_RadarTargets.Add(owner);
	}
}
