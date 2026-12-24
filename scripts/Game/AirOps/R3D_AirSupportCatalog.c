//! One aircraft offered through the air support radio. Flight settings belong in its mission template.
[BaseContainerProps(configRoot: true)]
class R3D_AirSupportAircraft
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Aircraft prefab with an autopilot and flight controls", "et")]
	ResourceName m_sPrefab;

	[Attribute("", UIWidgets.EditBox, "Name shown on the radio and in flight updates")]
	string m_sDisplayName;

	[Attribute(desc: "Faction keys allowed to request this aircraft. Leave empty for all factions.")]
	ref array<string> m_aFactions;

	[Attribute("0", UIWidgets.EditBox, "Higher priorities win when several aircraft serve the same faction")]
	int m_iPriority;

	[Attribute("", UIWidgets.ResourceNamePicker, "Character prefab for the crew", "et")]
	ResourceName m_sCrewPrefab;

	[Attribute("", UIWidgets.ResourceNamePicker, "Mission prefab derived from the base air support route", "et")]
	ResourceName m_sMissionPrefab;

	bool m_bHasMissiles;	// read from the mission's Attack action when the entry is loaded

	bool UsableBy(string factionKey)
	{
		return !m_aFactions || m_aFactions.IsEmpty() || m_aFactions.Contains(factionKey);
	}
}

//! Aircraft mods extend CollectConfigs with a modded class. Call super first, then insert the mod's .conf.
class R3D_AirSupportCatalog
{
	protected static ref array<ref R3D_AirSupportAircraft> s_aAircraft;

	void CollectConfigs(notnull array<ResourceName> configs);

	protected static bool IsPrefabOfType(ResourceName prefab, typename expected)
	{
		if (prefab.IsEmpty())
			return false;
		typename type = SCR_BaseContainerTools.GetContainerClassName(prefab).ToType();
		return type && type.IsInherited(expected);
	}

	//! The radio needs four waypoints and one Attack action, at the second: it sets that action from the request.
	//! Notes whether the aircraft carries missiles.
	protected static string CheckRoute(R3D_AirSupportAircraft aircraft)
	{
		Resource res = Resource.Load(aircraft.m_sMissionPrefab);
		BaseContainerList points = res.GetResource().ToEntitySource().GetObjectArray("m_aWaypoints");
		if (!points || points.Count() < 4)
			return "the mission needs four waypoints: " + aircraft.m_sMissionPrefab;
		BaseContainer attack;
		int attackAt, attacks;
		for (int p = 0; p < points.Count(); p++)
		{
			BaseContainerList actions = points.Get(p).GetObjectArray("m_aActions");
			if (!actions)
				continue;
			for (int i = 0; i < actions.Count(); i++)
			{
				typename type = actions.Get(i).GetClassName().ToType();
				if (!type || !type.IsInherited(R3D_AirAction_Attack))
					continue;
				attack = actions.Get(i);
				attackAt = p;
				attacks++;
			}
		}
		if (attacks != 1 || attackAt != 1)
			return "the mission needs one Attack action, at the second waypoint: " + aircraft.m_sMissionPrefab;
		int weapon;
		float gunSpeed;
		string missiles;
		int missileCount;
		attack.Get("m_eWeapon", weapon);
		attack.Get("m_fGunSpeed", gunSpeed);
		attack.Get("m_sMissileGroup", missiles);
		// friendly smoke is protected by where the rounds land, which needs the gun's values
		if (weapon != R3D_EAirAttackWeapon.TRIGGER_HELD || gunSpeed <= 0)
			return "the Attack action needs a gun (trigger held) and its muzzle speed: " + aircraft.m_sMissionPrefab;
		attack.Get("m_iMissiles", missileCount);
		aircraft.m_bHasMissiles = !missiles.IsEmpty() && missileCount > 0;
		return "";
	}

	//! Reject unusable entries before priority selection so another mod can still serve the faction.
	protected static string Validate(R3D_AirSupportAircraft aircraft)
	{
		if (!aircraft)
			return "expected an R3D_AirSupportAircraft config";
		if (aircraft.m_sDisplayName.IsEmpty())
			return "missing display name";
		if (aircraft.m_sPrefab.IsEmpty())
			return "missing aircraft prefab";
		Resource prefab = Resource.Load(aircraft.m_sPrefab);
		if (!prefab || !prefab.IsValid())
			return "cannot load aircraft prefab " + aircraft.m_sPrefab;
		if (!SCR_BaseContainerTools.FindComponentSource(prefab, R3D_AutopilotComponent) ||
			!SCR_BaseContainerTools.FindComponentSource(prefab, ADM_AirplaneInput))
			return "aircraft requires R3D_AutopilotComponent and ADM_AirplaneInput on " + aircraft.m_sPrefab;
		if (!IsPrefabOfType(aircraft.m_sCrewPrefab, ChimeraCharacter))
			return "missing or invalid crew character prefab " + aircraft.m_sCrewPrefab;
		if (!IsPrefabOfType(aircraft.m_sMissionPrefab, R3D_AirMissionEntity))
			return "expected an R3D_AirMissionEntity prefab " + aircraft.m_sMissionPrefab;
		return CheckRoute(aircraft);
	}

	static array<ref R3D_AirSupportAircraft> GetAll()
	{
		if (s_aAircraft)
			return s_aAircraft;
		s_aAircraft = {};
		array<ResourceName> configs = {};
		R3D_AirSupportCatalog catalog = new R3D_AirSupportCatalog();
		catalog.CollectConfigs(configs);
		foreach (ResourceName res : configs)
		{
			if (res.IsEmpty())
			{
				Print("R3D_AirSupportCatalog received an empty config path", LogLevel.WARNING);
				continue;
			}
			Resource config = BaseContainerTools.LoadContainer(res);
			BaseContainer source;
			if (config && config.IsValid() && config.GetResource())
				source = config.GetResource().ToBaseContainer();
			if (!source)
			{
				Print("R3D_AirSupportCatalog cannot load " + res, LogLevel.WARNING);
				continue;
			}
			R3D_AirSupportAircraft aircraft = R3D_AirSupportAircraft.Cast(BaseContainerTools.CreateInstanceFromContainer(source));
			string why = Validate(aircraft);
			if (!why.IsEmpty())
			{
				Print(string.Format("R3D_AirSupportCatalog skipped %1 (%2)", res, why), LogLevel.WARNING);
				continue;
			}
			s_aAircraft.Insert(aircraft);
		}
		return s_aAircraft;
	}

	//! Keep the first matching entry on a tie, as in the resupply catalog.
	static R3D_AirSupportAircraft FindFor(string factionKey)
	{
		R3D_AirSupportAircraft best;
		foreach (R3D_AirSupportAircraft aircraft : GetAll())
		{
			if (aircraft.UsableBy(factionKey) && (!best || aircraft.m_iPriority > best.m_iPriority))
				best = aircraft;
		}
		return best;
	}
}
