# AI flights for the Game Master (Arma Reforger)

Use the aircraft's command bar to send it on a mission. A ground departure or landing needs a [configured airfield](AIRFIELDS.md)
with a usable runway and taxiways. An aircraft called in from an entry point can also leave without landing.

## Quick use

1. Open the Entity Browser with **Tab**. Search for the aircraft, for example **A-10**, and click its card.
2. Move the preview to clear tarmac near a taxiway. Hold **Left Shift** and move the mouse to turn it, then click to place it.
3. Double-click the aircraft to choose its ordnance, repair state and AI crew. Click **Save and close** after making changes.
4. With the aircraft selected, click a task on the command bar, then left-click its destination. For an A-10 mission,
   choose **Attack** and click open ground at the target. If placement is refused, move the cursor clear of trees and steep surfaces.

Takeoff and return are automatic. The crew starts the engines, taxis to the runway, flies the mission, lands, returns to the
original parking spot and shuts down. Leave space for the final turn. The pilot may use a nearby heading if space is tight.
The Game Master who ordered the flight receives a message when it returns or if the order fails.

## Plan a route

Place any ground instructions **before the first flight task**. These points wait for the flight order.

| Command | Where to click |
|---|---|
| Taxi via | Click near each taxiway junction in order. The pilot follows the nearest taxiway nodes. |
| Take off here | Click near the threshold at the departure end of the runway. |
| Land and park here | Click a parking spot on this or another airfield. Double-click the marker to set **Heading**. |

For several tasks, hold **Left Ctrl** while clicking each point. Place the last task without Ctrl to launch, or queue all
the tasks and set **AI flight** to **Fly** in the aircraft properties. For example, place **Taxi via**, **Take off here**
and **Land and park here**, then Ctrl-click a **Fly over** point and click a second **Fly over** point without Ctrl.

Double-click a task marker to edit its settings. The available tasks depend on the aircraft.

| Task | Settings |
|---|---|
| Fly over | Height and speed |
| Circle | Height, speed and circling time |
| Attack | Attack with, Attack what, Passes and Heading |
| Drop supplies, Drop weapons, Drop paratroopers | Height, speed and Heading |

Plan drops before departure. A flight can carry one cargo pallet and one paratroop group. The hold must be empty to load
a pallet. Changing a task in the air cannot add a new load.

Drag a marker to move it or delete it to cancel that task. During flight, Ctrl-click adds a task and a plain click on a new
flight task replaces the remaining flight tasks. The pilot changes course between tasks. Delete the last flight task or
choose **Come home** to recall the aircraft. A takeoff or landing already in progress may need to finish first.

## Properties of an aircraft

| Property | What it does |
|---|---|
| AI flight | Waiting, Fly (starts the points placed with Ctrl), Come home |
| Ordnance | A full, fresh set of stores. The choices are the aircraft's own |
| Repair state | Undamaged, light or heavy damage |
| AI crew | None, pilot only, full crew |

Set ordnance and crew while parked. Players must leave before the loadout can be changed. The mission supplies a crew if
the pilot seat is empty. A player at the controls prevents an AI departure.

## Aircraft from off the map

1. Place an **Aircraft entry point** from the Entity Browser near the map edge. Double-click it and choose **Aircraft**.
2. After changing aircraft, reopen the properties to see its ordnance choices. Set **Side**, **Height** and **Appears**.
   **Right here** uses the marker's location. The other choices place it 3, 6 or 10 km farther from the map centre.
3. Select the entry point. For a landing, place **Land and park here** first. Otherwise the aircraft leaves through its
   entry location after the last task.
4. Give the entry point one or more tasks. Finish with a click without Ctrl. Each finished order calls in one aircraft.

## For aircraft mods

An aircraft with an air resupply entry can use its crew and cruise defaults. Drops also need the aircraft's drop
component. To supply a flight profile, register its configuration from the aircraft mod.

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

The `.conf` is an `R3D_FlightProfile` with prefab, name, speed, height, crew, side, drop speed and height, `m_aAttacks`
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
