# Airfields for AI aircraft (Arma Reforger)

AI aircraft land, taxi, park and take off on airfields that Core knows. It ships Arland, Everon, Kolguyev and Chernarus.
A map or scenario mod adds its own in one of two ways, without changing Core.

## With markers in the world

The World Editor tool **R3D Airfield Markers** makes a polyline shape with an `R3D_AirfieldMarkerEntity` below it. Every marker of
one airfield has the same `m_sAirfield` name.

| `m_eType` | Shape |
|---|---|
| RUNWAY | closed, around the paved runway; both directions are made from it |
| TOUCHDOWN_ZONE | closed, on the runway where aircraft should touch down (optional) |
| TAXILANE | line along a taxiway's centreline, as far as aircraft may taxi; paved width in `m_fWidth` |
| TURNOFF | line from the runway's centreline to a taxilane |
| APRON | closed, around a parking area; `m_eSpot` says what for: PARKING or SUPPLY_DUMP |

Lines meet where their points are within 6 m, or where one ends within 15 m of the other. Markers replace a config with the same
airfield name.

## With a config

Make a `.conf` of type `R3D_AirfieldData`. Core's `Configs/Airfields/Arland.conf` is a complete example.

- `m_aWorlds`: part of the world's file path, for example `Arland`. Empty means every world.
- `m_aRunways`: one entry for each direction, named by its heading (07 and 25).
- `m_aTaxiNodes`: points on the centrelines and what they connect to.
- `m_aSpots`: PARKING, SUPPLY_DUMP and RUNWAY_HOLD, each on a taxi node.

Add it in script. A later airfield of the same name takes the place of an earlier one:

```cs
modded class R3D_Airfields
{
	override void CollectConfigs(notnull array<ResourceName> configs)
	{
		super.CollectConfigs(configs);
		configs.Insert("{GUID}Configs/MyMod/MyAirfield.conf");
	}
}
```

`R3D_AirfieldExport.Write(R3D_Airfields.Find("My airfield"), "$profile:MyAirfield.conf")` writes an airfield made from markers as
a config. `R3D_Airfields.Register` adds one that a script makes while the game runs.

## What uses it

- Supply flights in Conflict need a base near a runway with a SUPPLY_DUMP spot.
- Land, Taxi and Takeoff in [air missions](AIR_MISSIONS.md) name the airfield, runway and spot.
- A landing without a runway name takes the airfield's first one open for landing.
