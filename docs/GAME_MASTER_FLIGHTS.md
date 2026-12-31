# AI flights for the Game Master (Arma Reforger)

A Game Master can send any placed aircraft with an autopilot on a flight, set it up first, and call aircraft in from off the
map. Nothing has to be prepared in the scenario beyond an airfield the AI knows (`AIRFIELDS.md`).

## Quick use

1. Place an aircraft on the tarmac and select it.
2. Click a task on the command bar (Attack, Drop supplies, Drop weapons, Drop paratroopers, Circle, Fly over) and then the place.

The aircraft gets a crew, starts up, taxies out, takes off, does the task, comes back, lands and taxies to where it was parked.
The Game Master who gave the order gets a message when it is back, or why it could not go.

## In detail

- **Several tasks**: Ctrl + click places a point and waits for more. The last click without Ctrl starts the flight. The
  aircraft does them in the order they were placed.
- **Change it under way**: move a point, delete it, or place new ones. A new task without Ctrl replaces those left; with Ctrl
  it is added. With no points left the aircraft comes home.
- **Properties of a point**: attack with, attack what, passes, run-in direction, circling time, height, speed.
- **Taxi via**: a point on the taxiway the aircraft goes over on its way to the runway (Ctrl for several).
- **Take off here**: the aircraft uses the runway end nearest to the point.
- **Land and park here**: the flight ends here instead of where it started, also at another airfield.

Place the taxi, takeoff and parking points before the task: the task starts the flight.

## Properties of an aircraft

| Property | What it does |
|---|---|
| AI flight | Waiting, Fly (starts the points placed with Ctrl), Come home |
| Ordnance | A full, fresh set of stores. The choices are the aircraft's own |
| Repair state | Undamaged, light or heavy damage |
| AI crew | None, pilot only, full crew |

Ordnance and crew cannot be changed while the aircraft flies, ordnance not with a player aboard either.

## Aircraft from off the map

Place an **Aircraft entry point** (content browser, objects), best near the edge of the map. Its properties say which aircraft
comes, its stores and side, how far out it appears (0 to 10 km, away from the middle of the map) and how high. Select it and give
it a task as above: each order brings one aircraft. It leaves again the way it came, or lands with a **Land and park here** point.

## For aircraft mods

An aircraft with an air resupply entry can already fly tasks and drops. For attacks and stores add a flight profile:

```
modded class R3D_FlightProfiles
{
	override void CollectConfigs(notnull array<ResourceName> configs)
	{
		super.CollectConfigs(configs);
		configs.Insert("{GUID}Configs/R3D/Flights/MyAircraft.conf");
	}
}
```

The `.conf` is an `R3D_FlightProfile`: prefab, name, speed, height, crew, side, drop speed and height, `m_aAttacks`
(`R3D_AirAction_Attack`, the first is the usual one) and `m_aLoadouts` (weapon racks for the aircraft's `SCR_WeaponRackSlotInfo`).
Variants of the prefab use the nearest profile up their inheritance.

## From script

```
R3D_FlightTask task = new R3D_FlightTask();
task.m_eTask = R3D_EFlightTask.ORBIT;
task.m_vPosition = place;
string why = R3D_PlannedFlight.Order(aircraft, {task});	// server; "" when it is on its way
```

`R3D_PlannedFlight.Call` does the same with an aircraft that is spawned in the air. `GetOnState()` tells how it goes on.
