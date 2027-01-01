//! What an AI flight ordered for a placed aircraft needs to know of that aircraft (Arma Reforger). Each aircraft mod ships its
//! own .conf of this class and adds it with a modded R3D_FlightProfiles. An aircraft without one can still be flown: height
//! and crew then come from its air resupply entry, and it has no attacks.
[BaseContainerProps(configRoot: true)]
class R3D_FlightProfile
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Aircraft prefab; its variants (paint, loadout) use this profile too", "et")]
	ResourceName m_sPrefab;

	[Attribute("", UIWidgets.EditBox, "Name in messages")]
	string m_sDisplayName;

	[Attribute("350", UIWidgets.EditBox, "Speed on the way, km/h")]
	float m_fSpeedKmh;

	[Attribute("0.4", UIWidgets.EditBox, "Engine power share for fuel estimates at mission speed, including margin", "0 1 0.01")]
	float m_fCruisePower;

	[Attribute("600", UIWidgets.EditBox, "Height above the ground on the way, metres")]
	float m_fHeight;

	[Attribute("", UIWidgets.ResourceNamePicker, "Character seated as its crew", "et")]
	ResourceName m_sCrewPrefab;

	[Attribute("", UIWidgets.EditBox, "Faction key it flies for when nothing in the world says so")]
	string m_sFaction;

	[Attribute("240", UIWidgets.EditBox, "Cargo and paratroop run: speed, km/h (0: it drops nothing)")]
	float m_fDropSpeedKmh;

	[Attribute("200", UIWidgets.EditBox, "Cargo and paratroop run: height above the drop zone, metres")]
	float m_fDropHeight;

	[Attribute(desc: "The attacks it can fly, first one is used unless another is chosen")]
	ref array<ref R3D_FlightAttack> m_aAttacks;

	[Attribute(desc: "Stores a game master can choose for it: whole weapon racks")]
	ref array<ref R3D_FlightLoadout> m_aLoadouts;

	[Attribute("", UIWidgets.EditBox, "Left orbit radii for side systems, metres. First is the default. Empty keeps ordinary flight tasks.")]
	ref array<float> m_aSideRadii;

	[Attribute("0", UIWidgets.EditBox, "Height above the marker on a side orbit, metres (0: cruise height)")]
	float m_fSideHeight;

	[Attribute("0", UIWidgets.EditBox, "Speed on a side orbit, km/h (0: cruise speed)")]
	float m_fSideSpeedKmh;

	[Attribute(desc: "Side systems for Loiter and Attack, in Game Master order. First is the default.")]
	ref array<ref R3D_FlightSideOption> m_aSideOptions;

	bool HasSideOrbit()
	{
		return m_aSideRadii && !m_aSideRadii.IsEmpty() && m_aSideRadii[0] > 0 && m_aSideOptions && !m_aSideOptions.IsEmpty();
	}

	//! Only Loiter uses the side systems. A Patrol still needs a conventional pass.
	bool CanEngage(bool allowSide = true)
	{
		if (allowSide && HasSideOrbit())
			return true;
		return m_aAttacks && !m_aAttacks.IsEmpty() && m_aAttacks[0] && m_aAttacks[0].m_Attack;
	}
}

//! A choice for an aircraft with an R3D_SideMountComponent.
[BaseContainerProps(), BaseContainerCustomTitleField("m_sName")]
class R3D_FlightSideOption
{
	[Attribute("", UIWidgets.EditBox, "Name in Game Master")]
	string m_sName;

	[Attribute("", UIWidgets.EditBox, "Aircraft slot. Empty selects all systems.")]
	string m_sSlot;
}

//! A weapon rack with its stores
[BaseContainerProps(), BaseContainerCustomTitleField("m_sName")]
class R3D_FlightLoadout
{
	[Attribute("", UIWidgets.EditBox, "Name the game master sees")]
	string m_sName;

	[Attribute("", UIWidgets.ResourceNamePicker, "The rack for the aircraft's weapon rack slot", "et")]
	ResourceName m_sRack;
}

//! One way an aircraft attacks: its weapon and how the run is flown
[BaseContainerProps(), BaseContainerCustomTitleField("m_sName")]
class R3D_FlightAttack
{
	[Attribute("", UIWidgets.EditBox, "Name the game master sees")]
	string m_sName;

	[Attribute(desc: "The run")]
	ref R3D_AirAction_Attack m_Attack;
}

//! The profiles aircraft mods offer:
//!   modded class R3D_FlightProfiles
//!   {
//!       override void CollectConfigs(notnull array<ResourceName> configs)
//!       {
//!           super.CollectConfigs(configs);
//!           configs.Insert("{GUID}Configs/R3D/Flights/MyAircraft.conf");
//!       }
//!   }
class R3D_FlightProfiles
{
	void CollectConfigs(notnull array<ResourceName> configs);

	//! The prefab an entity in the world was made from (its nearest one when it was changed there)
	static ResourceName PrefabOf(IEntity entity)
	{
		if (!entity || !entity.GetPrefabData())
			return "";
		ResourceName prefab = entity.GetPrefabData().GetPrefabName();
		if (prefab.IsEmpty())
			prefab = SCR_BaseContainerTools.GetPrefabResourceName(entity.GetPrefabData().GetPrefab());
		return prefab;
	}

	//! The aircraft that can be called in from off the map: those with a profile and those of the air resupply catalog.
	//! The same order on every machine.
	static void GetAircraft(notnull array<ResourceName> prefabs)
	{
		prefabs.Clear();
		array<ResourceName> configs = {};
		R3D_FlightProfiles profiles = new R3D_FlightProfiles();
		profiles.CollectConfigs(configs);
		foreach (ResourceName config : configs)
		{
			Resource res = BaseContainerTools.LoadContainer(config);
			if (!res || !res.IsValid())
				continue;
			ResourceName prefab;
			res.GetResource().ToBaseContainer().Get("m_sPrefab", prefab);
			if (!prefab.IsEmpty() && !prefabs.Contains(prefab))
				prefabs.Insert(prefab);
		}
		foreach (R3D_AirResupplyAircraft supply : R3D_AirResupplyCatalog.GetAll())
		{
			if (!prefabs.Contains(supply.m_sPrefab))
				prefabs.Insert(supply.m_sPrefab);
		}
	}

	//! A fresh copy of the profile for an aircraft (its attacks keep what happens during a flight, so no two share one).
	//! Never null: an aircraft without a profile gets one from its air resupply entry or plain values.
	static R3D_FlightProfile For(ResourceName prefab)
	{
		array<ResourceName> configs = {};
		R3D_FlightProfiles profiles = new R3D_FlightProfiles();
		profiles.CollectConfigs(configs);
		R3D_FlightProfile best;
		int bestDepth = int.MAX;
		foreach (ResourceName config : configs)
		{
			Resource res = BaseContainerTools.LoadContainer(config);
			if (!res || !res.IsValid())
			{
				Print("R3D_FlightProfiles: cannot load " + config, LogLevel.WARNING);
				continue;
			}
			BaseContainer source = res.GetResource().ToBaseContainer();
			ResourceName of;
			source.Get("m_sPrefab", of);
			int depth = Depth(prefab, of);
			if (depth < 0 || depth >= bestDepth)
				continue;
			R3D_FlightProfile profile = R3D_FlightProfile.Cast(BaseContainerTools.CreateInstanceFromContainer(source));
			if (!profile)
				continue;
			best = profile;
			bestDepth = depth;
		}
		if (best)
			return best;
		best = new R3D_FlightProfile();
		best.m_sPrefab = prefab;
		best.m_sDisplayName = FilePath.StripExtension(FilePath.StripPath(prefab));
		best.m_fSpeedKmh = 350;
		best.m_fCruisePower = 0.4;
		best.m_fHeight = 600;
		best.m_fDropSpeedKmh = 240;
		best.m_fDropHeight = 200;
		R3D_AirResupplyAircraft supply = R3D_AirResupplyCatalog.FindForPrefab(prefab);
		if (!supply)
			return best;
		best.m_sDisplayName = supply.m_sDisplayName;
		best.m_fSpeedKmh = supply.m_fStartSpeed;
		best.m_fHeight = supply.m_fCruiseHeight;
		best.m_sCrewPrefab = supply.m_sCrewPrefab;
		if (supply.m_aFactions && !supply.m_aFactions.IsEmpty())
			best.m_sFaction = supply.m_aFactions[0];
		return best;
	}

	//! How many steps up from prefab its ancestor `of` is (0: the same); -1: no ancestor of it
	protected static int Depth(ResourceName prefab, ResourceName of)
	{
		if (of.IsEmpty() || prefab.IsEmpty())
			return -1;
		if (prefab == of)
			return 0;
		Resource res = Resource.Load(prefab);
		if (!res || !res.IsValid())
			return -1;
		BaseContainer source = res.GetResource().ToBaseContainer();
		int depth;
		while (source)
		{
			if (source.GetResourceName() == of)
				return depth;
			source = source.GetAncestor();
			depth++;
		}
		return -1;
	}
}
