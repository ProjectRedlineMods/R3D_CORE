//! Which canopy a faction uses: one for its jumpers, one for its cargo. Listed in a .conf of R3D_ParachuteSet; a mod
//! adds factions (or replaces Core's choice for one) by shipping its own .conf and naming it in a modded
//! R3D_ParachuteCatalog (see there), so nothing shared is overridden and no aircraft names a canopy itself.
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sFactionKey")]
class R3D_ParachuteChoice
{
	[Attribute("", UIWidgets.EditBox, "Faction key (US, USSR, FIA, ...); empty: every faction without an entry of its own")]
	string m_sFactionKey;

	[Attribute("", UIWidgets.ResourceNamePicker, "Canopy for a jumper (a prefab with ZEL_ParachuteComponent and a seat)", "et")]
	ResourceName m_sPersonnelCanopy;

	[Attribute("", UIWidgets.ResourceNamePicker, "Canopy for airdropped cargo (a prefab with ZEL_ParachuteComponent)", "et")]
	ResourceName m_sCargoCanopy;
}

[BaseContainerProps(configRoot: true)]
class R3D_ParachuteSet
{
	[Attribute(desc: "Canopies by faction")]
	ref array<ref R3D_ParachuteChoice> m_aChoices;
}

//! The canopies in use, by faction. A mod adds its own set:
//!   modded class R3D_ParachuteCatalog
//!   {
//!       override void CollectConfigs(notnull array<ResourceName> configs)
//!       {
//!           super.CollectConfigs(configs);
//!           configs.Insert("{GUID}Configs/MyMod/MyParachutes.conf");
//!       }
//!   }
//! Later sets win over earlier ones for the same faction key.
class R3D_ParachuteCatalog
{
	static const ResourceName CORE_SET = "{6BC4B0BADDB7F3AA}Configs/R3D/Parachutes/R3D_Parachutes.conf";

	protected static ref map<string, ref R3D_ParachuteChoice> s_mChoices;

	void CollectConfigs(notnull array<ResourceName> configs)
	{
		configs.Insert(CORE_SET);
	}

	protected static void Load()
	{
		s_mChoices = new map<string, ref R3D_ParachuteChoice>();
		array<ResourceName> configs = {};
		R3D_ParachuteCatalog catalog = new R3D_ParachuteCatalog();
		catalog.CollectConfigs(configs);
		foreach (ResourceName res : configs)
		{
			Resource r = BaseContainerTools.LoadContainer(res);
			if (!r || !r.IsValid())
			{
				Print("R3D_ParachuteCatalog: cannot load " + res, LogLevel.WARNING);
				continue;
			}
			R3D_ParachuteSet parachuteSet = R3D_ParachuteSet.Cast(BaseContainerTools.CreateInstanceFromContainer(r.GetResource().ToBaseContainer()));
			if (!parachuteSet || !parachuteSet.m_aChoices)
				continue;
			foreach (R3D_ParachuteChoice choice : parachuteSet.m_aChoices)
			{
				if (!choice)
					continue;
				// a later set changes only the canopies it names: one that sets a faction's cargo canopy keeps the
				// personnel canopy an earlier set gave that faction
				R3D_ParachuteChoice had;
				if (s_mChoices.Find(choice.m_sFactionKey, had))
				{
					if (!choice.m_sPersonnelCanopy.IsEmpty())
						had.m_sPersonnelCanopy = choice.m_sPersonnelCanopy;
					if (!choice.m_sCargoCanopy.IsEmpty())
						had.m_sCargoCanopy = choice.m_sCargoCanopy;
				}
				else
					s_mChoices.Set(choice.m_sFactionKey, choice);
			}
		}
	}

	//! The faction's entry, else the one for every other faction (empty key), else null
	static R3D_ParachuteChoice Find(string factionKey)
	{
		if (!s_mChoices)
			Load();
		R3D_ParachuteChoice choice;
		if (s_mChoices.Find(factionKey, choice))
			return choice;
		if (s_mChoices.Find("", choice))
			return choice;
		return null;
	}

	//! Every canopy the settings name, once each
	static void CollectPrefabs(notnull array<ResourceName> into)
	{
		if (!s_mChoices)
			Load();
		foreach (string key, R3D_ParachuteChoice choice : s_mChoices)
		{
			if (!choice.m_sPersonnelCanopy.IsEmpty() && !into.Contains(choice.m_sPersonnelCanopy))
				into.Insert(choice.m_sPersonnelCanopy);
			if (!choice.m_sCargoCanopy.IsEmpty() && !into.Contains(choice.m_sCargoCanopy))
				into.Insert(choice.m_sCargoCanopy);
		}
	}

	//! Canopy for a jumper of this faction; `fallback` when the catalog has none
	static ResourceName Personnel(string factionKey, ResourceName fallback = "")
	{
		R3D_ParachuteChoice choice = Find(factionKey);
		if (choice && !choice.m_sPersonnelCanopy.IsEmpty())
			return choice.m_sPersonnelCanopy;
		return fallback;
	}

	//! Canopy for this faction's cargo; `fallback` when the catalog has none
	static ResourceName Cargo(string factionKey, ResourceName fallback = "")
	{
		R3D_ParachuteChoice choice = Find(factionKey);
		if (choice && !choice.m_sCargoCanopy.IsEmpty())
			return choice.m_sCargoCanopy;
		return fallback;
	}

	//! Faction key of a character, a vehicle or a prop with an affiliation ("" when it has none)
	static string FactionOf(IEntity entity)
	{
		if (!entity)
			return "";
		FactionAffiliationComponent fac = FactionAffiliationComponent.Cast(entity.FindComponent(FactionAffiliationComponent));
		if (!fac)
			return "";
		Faction faction = fac.GetAffiliatedFaction();
		if (!faction)
			faction = fac.GetDefaultAffiliatedFaction();
		if (!faction)
			return "";
		return faction.GetFactionKey();
	}
}
