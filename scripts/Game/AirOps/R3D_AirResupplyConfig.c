//! An aircraft an aircraft mod offers for airfield resupply flights. Each aircraft mod ships its own .conf of this class
//! and adds it with a modded R3D_AirResupplyCatalog (see there), so several aircraft mods load side by side without
//! overriding anything shared.
[BaseContainerProps(configRoot: true)]
class R3D_AirResupplyAircraft
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Aircraft prefab (needs R3D_AutopilotComponent; R3D_AircraftMassComponent for its weight)", "et")]
	ResourceName m_sPrefab;

	[Attribute("", UIWidgets.EditBox, "Name players see")]
	string m_sDisplayName;

	[Attribute(UIWidgets.EditBox, desc: "Faction keys that use it (US, USSR, FIA ...); empty: every faction")]
	ref array<string> m_aFactions;

	[Attribute("0", UIWidgets.EditBox, "Higher wins when several aircraft suit one faction")]
	int m_iPriority;

	[Attribute("300", UIWidgets.EditBox, "Speed at the hot start, km/h: set your aircraft's own")]
	float m_fStartSpeed;

	[Attribute("600", UIWidgets.EditBox, "Height above the ground on the way in and out, metres")]
	float m_fCruiseHeight;

	[Attribute("", UIWidgets.ResourceNamePicker, "Character seated as its crew (empty: flown without a crew)", "et")]
	ResourceName m_sCrewPrefab;

	[Attribute("2", UIWidgets.EditBox, "How many crew when m_aCrewSeats is empty: pilot seats first, then the other non-cargo seats")]
	int m_iCrew;

	[Attribute(desc: "Seats the crew sit in, by compartment unique name (e.g. Pilot, Copilot, a loadmaster seat); empty: m_iCrew in the pilot seats first")]
	ref array<string> m_aCrewSeats;

	[Attribute("", UIWidgets.EditBox, "Signal of the cargo ramp (its R3D_ToggleAircraftRampAction), opened at the supply dump; empty: no ramp")]
	string m_sRampSignal;

	[Attribute("Down", UIWidgets.EditBox, "Ramp state (R3D_RampState Name) for offloading")]
	string m_sRampOpenState;

	[Attribute("", UIWidgets.EditBox, "Ramp state (R3D_RampState Name) for dropping in flight; empty: the same as for offloading")]
	string m_sRampDropState;

	//! The ramp state that opens it, in the air or on the ground
	string OpenState(bool inFlight)
	{
		if (inFlight && !m_sRampDropState.IsEmpty())
			return m_sRampDropState;
		return m_sRampOpenState;
	}

	[Attribute("Closed", UIWidgets.EditBox, "Ramp state (R3D_RampState Name) for taxiing and flight")]
	string m_sRampClosedState;

	[Attribute("8", UIWidgets.EditBox, "Seconds the ramp takes to move fully (its animation; the signal itself changes at once)")]
	float m_fRampSeconds;

	[Attribute("20", UIWidgets.EditBox, "Radius of its turn on the ground, metres (set your aircraft's own; 0: it does not turn round): arriving at the supply dump from the far side, it turns 90 degrees off the taxilane so the ramp faces the dump, and back onto it after the offload")]
	float m_fGroundTurnRadius;

	//! How many fly it
	int CrewCount()
	{
		if (m_sCrewPrefab.IsEmpty())
			return 0;
		if (m_aCrewSeats && !m_aCrewSeats.IsEmpty())
			return m_aCrewSeats.Count();
		return m_iCrew;
	}

	bool UsableBy(string factionKey)
	{
		if (!m_aFactions || m_aFactions.IsEmpty())
			return true;
		return m_aFactions.Contains(factionKey);
	}
}

//! The aircraft available for resupply flights. An aircraft mod adds its own:
//!   modded class R3D_AirResupplyCatalog
//!   {
//!       override void CollectConfigs(notnull array<ResourceName> configs)
//!       {
//!           super.CollectConfigs(configs);
//!           configs.Insert("{GUID}Configs/R3D/AirResupply/MyAircraft.conf");
//!       }
//!   }
class R3D_AirResupplyCatalog
{
	protected static ref array<ref R3D_AirResupplyAircraft> s_aAircraft;

	//! Aircraft mods insert their R3D_AirResupplyAircraft configs here (call super first)
	void CollectConfigs(notnull array<ResourceName> configs);

	static array<ref R3D_AirResupplyAircraft> GetAll()
	{
		if (s_aAircraft)
			return s_aAircraft;
		s_aAircraft = {};
		array<ResourceName> configs = {};
		R3D_AirResupplyCatalog catalog = new R3D_AirResupplyCatalog();
		catalog.CollectConfigs(configs);
		foreach (ResourceName res : configs)
		{
			Resource r = BaseContainerTools.LoadContainer(res);
			if (!r || !r.IsValid())
			{
				Print("R3D_AirResupplyCatalog: cannot load " + res, LogLevel.WARNING);
				continue;
			}
			R3D_AirResupplyAircraft a = R3D_AirResupplyAircraft.Cast(BaseContainerTools.CreateInstanceFromContainer(r.GetResource().ToBaseContainer()));
			if (!a || a.m_sPrefab.IsEmpty())
				continue;
			if (!R3D_AircraftLandingProfile.Get(a.m_sPrefab))
			{
				Print("R3D_AirResupplyCatalog: " + a.m_sPrefab + " has no R3D_AutopilotComponent or no RigidBody mass: not used", LogLevel.WARNING);
				continue;
			}
			s_aAircraft.Insert(a);
		}
		return s_aAircraft;
	}

	//! The entry for this prefab, else for the nearest prefab it inherits from (paint variants use the settings of the
	//! aircraft they are made from), or null
	static R3D_AirResupplyAircraft FindForPrefab(ResourceName prefab)
	{
		array<ref R3D_AirResupplyAircraft> all = GetAll();
		Resource res = Resource.Load(prefab);
		if (!all || all.IsEmpty() || !res || !res.IsValid())
			return null;
		BaseContainer source = res.GetResource().ToBaseContainer();
		while (source)
		{
			ResourceName name = source.GetResourceName();
			foreach (R3D_AirResupplyAircraft a : all)
			{
				if (a.m_sPrefab == name)
					return a;
			}
			source = source.GetAncestor();
		}
		return null;
	}

	//! Best aircraft for a faction (highest priority), or null
	static R3D_AirResupplyAircraft FindFor(string factionKey)
	{
		R3D_AirResupplyAircraft best;
		foreach (R3D_AirResupplyAircraft a : GetAll())
		{
			if (a.UsableBy(factionKey) && (!best || a.m_iPriority > best.m_iPriority))
				best = a;
		}
		return best;
	}
}

//! Server settings for the resupply flights. Defaults here; a server owner overrides any of them in
//! $profile:R3D/AirResupply.json, e.g. { "cooldownSeconds": 900, "maxSupplies": 1000 }
class R3D_AirResupplySettings
{
	static const string FILE = "$profile:R3D/AirResupply.json";

	int m_iCooldownSeconds = 600;	// per base, from the moment a flight is ordered
	int m_iMaxSupplies = 1500;		// most supplies per flight (also capped by what the aircraft can land with there)
	int m_iMaxFlightsPerFaction = 1;
	int m_iMinRank = SCR_ECharacterRank.CAPTAIN;
	bool m_bNeedSupplyDepot = true;
	int m_iFlightTimeoutSeconds = 1800;	// a flight that has not delivered by then is called off
	int m_iOffloadSeconds = 60;		// at the supply dump from the ramp opening until it closes again

	void Load()
	{
		if (!FileIO.FileExists(FILE))
			return;
		JsonLoadContext ctx = new JsonLoadContext();
		if (!ctx.LoadFromFile(FILE))
		{
			Print("R3D_AirResupplySettings: cannot read " + FILE, LogLevel.WARNING);
			return;
		}
		ctx.ReadValue("cooldownSeconds", m_iCooldownSeconds);
		ctx.ReadValue("maxSupplies", m_iMaxSupplies);
		ctx.ReadValue("maxFlightsPerFaction", m_iMaxFlightsPerFaction);
		ctx.ReadValue("minRank", m_iMinRank);
		ctx.ReadValue("needSupplyDepot", m_bNeedSupplyDepot);
		ctx.ReadValue("flightTimeoutSeconds", m_iFlightTimeoutSeconds);
		ctx.ReadValue("offloadSeconds", m_iOffloadSeconds);
		Print(string.Format("R3D_AirResupplySettings: %1 read: cooldown %2 s, %3 supplies, %4 flights per faction, rank %5", FILE, m_iCooldownSeconds, m_iMaxSupplies, m_iMaxFlightsPerFaction, m_iMinRank), LogLevel.NORMAL);
	}
}
