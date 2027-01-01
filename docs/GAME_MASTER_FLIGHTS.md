# AI flights for the Game Master (Arma Reforger)

Use the aircraft's command bar to send it on a mission. A ground departure or landing needs a [configured airfield](AIRFIELDS.md)
with a usable runway and taxiways. An aircraft called in from an entry point can also leave without landing.

## Quick use

1. Open the Entity Browser with **Tab**. Search for the aircraft, for example **A-10**, and click its card.
2. Move the preview to clear tarmac near a taxiway. Hold **Left Shift** and move the mouse to turn it, then click to place it.
3. Setup is optional. Double-click the aircraft to change fuel, ordnance, repair state or AI crew. Click **Save and close**.
4. With the aircraft selected, click a task on the command bar, then left-click its destination. For an A-10 mission,
   choose **Attack** and click open ground at the target. If placement is refused, move the cursor clear of trees and steep surfaces.

Takeoff and return are automatic. The crew starts the engines, taxis to the runway, flies the mission, lands, returns to the
original parking spot and shuts down. Leave space for the final turn. The pilot may use a nearby heading if space is tight.
The Game Master who ordered the flight receives a message when it returns or if the order fails.

## Fuel and return

For a simple mission, leave **Fuel** alone. A parked aircraft with no players aboard fills its tanks when the
Game Master launches the flight. A call from an entry point always starts full. Queuing points, a refused launch,
changes in flight and recall add no fuel. Ordinary air missions and player aircraft keep their usual fuel behaviour.

To choose a lighter load, change **Vehicle → Fuel** while parked. The percentage shows the fuel actually on board,
rounded to a whole percent. Saving a change sets every tank to that share of its capacity, including 0%.
That aircraft then keeps its remaining fuel between flights. Set **Fuel** again to refuel it. Opening setup or
changing only the crew or stores leaves automatic filling in effect on an aircraft whose fuel was never set.
Full tanks add weight. Check runway length when carrying a heavy load.

The pilot checks fuel before takeoff and during the flight. If the return already needs all available fuel, the
pilot refuses the ground departure. On reaching the return reserve, the pilot cancels remaining air tasks and
tells the Game Master how many litres are left. The aircraft keeps its landing destination
or flies back off the map. If it is still taxiing out, it goes back to its starting place. The estimate allows for
the trip back and a turn. For landings it also budgets one approach and rollout, then a taxi at near-idle
power, with a target of 10% of tank capacity left at parking. A second approach may need more fuel.

### Estimated time on full tanks

These are **full-to-empty** estimates in steady level flight at 600 m with the standard 8× consumption setting,
the base loadout, crew and no cargo. They use the mod's sampled lift and drag curves, engine thrust and fuel flow,
and the change in mass as fuel is used. A mission also needs fuel for departure, turns, the task and return.

| Aircraft | Mission speed | Tanks | Mean use | Full to empty |
|---|---:|---:|---:|---:|
| Su-25 | 450 km/h | 3,790 L | 3.21 L/s | 19.7 min |
| A-10 | 450 km/h | 6,000 L | 1.52 L/s | 66.0 min |
| C-130J-30 | 290 km/h | 28,500 L | 4.71 L/s | 100.9 min |
| C-130J | 290 km/h | 28,500 L | 4.63 L/s | 102.5 min |
| An-12B | 290 km/h | 27,940 L | 4.61 L/s | 100.9 min |

## Plan a route

Place ground instructions **before the first flight task**. The pilot takes the latest taxi and takeoff instructions
when the flight starts. Their markers then disappear. To change them, recall the aircraft and plan a new departure.

| Command | Where to click |
|---|---|
| Taxi via | Click near each taxiway junction in order. The pilot follows the nearest taxiway nodes. |
| Take off here | Click near the threshold at the departure end of the runway. |
| Land and park here | Click a parking spot on this or another airfield. Double-click the marker to set **Heading**. |

Choose a parking space within 1,500 m of a permanent taxi node. The server reserves room for the aircraft and checks
for parked vehicles. If another vehicle blocks the space before the final taxi, the pilot stops and you receive a
message. You can move or delete the parking marker until landing begins. The marker then disappears and the parking
space is fixed. If a change is refused in flight, the previous destination still applies.

For several tasks, hold **Left Ctrl** while clicking each point. Place the last task without Ctrl to launch, or queue all
the tasks and set **AI flight** to **Fly** in the aircraft properties. For example, place **Taxi via**, **Take off here**
and **Land and park here**, then Ctrl-click a **Fly over** point and click a second **Fly over** point without Ctrl.

Double-click a task marker to edit its settings. The available tasks depend on the aircraft.

| Task | Settings |
|---|---|
| Fly over | Height and speed |
| Loiter | Radius, Height, Speed, Time on station and optional Engage |
| Patrol | Area size, Height, Speed, Time on station and optional Engage |
| Attack | Attack with, Attack what, Passes and Heading |
| Drop supplies, Drop weapons, Drop paratroopers | Height, speed and Heading |

Plan drops before departure. A flight can carry one cargo pallet and one paratroop group. The hold must be empty to load
a pallet. Changing a task in the air cannot add a new load. Cancelling during the run-in closes the ramp, switches off
the jump light and retracts the flaps. A release already under way finishes first. Passengers who jumped still form
their group if you delete the marker. Each **Fly over** point with speed left at its default uses the aircraft's
profile speed, even after a custom speed.

Drag a marker to move it or delete it to cancel that task. During flight, **Ctrl-click** queues new air tasks.
Finish the sequence in one of two ways.

- **Replace** the remaining flight tasks by clicking the final task without Ctrl. The earlier Ctrl-clicks come first.
- **Append** the queued points to the current route by setting **AI flight** to **Fly**.

The pilot changes course between tasks. Delete the last active flight task or choose **Come home** to recall
the aircraft. A takeoff or landing already in progress may need to finish first. Deleting a waiting aircraft
also clears its queued points.

## Loiter and Patrol

1. Select a parked aircraft or an **Aircraft entry point**. For an entry flight that should land, place
   **Land and park here** first. Otherwise an entry flight leaves the way it came.
2. Click **Loiter** or **Patrol**, then click the centre in the terrain view. A plain click launches the flight.
   To set up a parked aircraft before launch, hold **Left Ctrl** for the click and set **AI flight** to **Fly** when ready.
3. Double-click the marker. Choose the size, **Height** above ground at the centre, **Speed** and **Time on station**.
   Click **Save and close**. Check the outline in the terrain view or on the Game Master map. Drag the marker to move it.

| Command | What the outline means | Sizes in km | Default |
|---|---|---|---|
| Loiter | The cyan circle shows the requested orbit. **Radius** is the distance from its centre. | 2, 2.5, 3, 4, 5 | 2.5 km radius |
| Patrol | The amber square is aligned with the map. **Area size** is the full length of one side. | 2, 4, 6, 8, 10, 12 | 8 km per side |

Both default to **2 minutes** and the aircraft's usual height and speed. You can also choose 1, 5, 10 or 20 minutes.
If the requested time exceeds the fuel budget, the ordering Game Master sees the estimated maximum remaining
time on station in minutes and seconds when submitting the order. Saving a change to a live station checks it
again. The estimate includes departure and climb-out, straight travel between task points and time still owed
at earlier stations. Tight circles use more fuel than straight flight. The warning uses the same return budget
as recall, from the planned centre or the aircraft's current position on station. The first station that exceeds
the budget is reported. Detours and Engage passes may use more fuel. The order stays as entered and the
pilot returns at the reserve if necessary.

The server shares the settings with other Game Masters. Edits to the active marker keep the time already flown.
For example, changing 5 minutes to 2 after 90 seconds leaves 30 seconds. If the new time has already elapsed,
the pilot moves on. A course change pauses the clock until the aircraft rejoins the pattern.
On completion the aircraft continues to its next task or returns automatically. Delete the marker to end the task early.

### Turns and the boundary

Loiter circles left, using the aircraft's minimum turn radius if the requested circle is too small.
Circular Patrol turns right. The pilot approaches along a tangent in the direction of the turn. After a
resize that puts the aircraft inside the circle, it turns out to meet the new radius. For either circle
the clock waits for the aircraft to be within 5% of the planned radius and 30 m of the ordered altitude,
tracking the tangent and banking in the correct direction. Once established, the first turn counts.

Patrol starts turning **before** each inset corner. The pilot allows for true speed at the selected height, the
aircraft's bank limit, time to roll into the turn and drift during the first diagonal turn. On an 8 km square at
600 m above Arland, an A-10 at 450 km/h aims about 1,720 m inside each edge and starts turning about 1,840 m
before each aim point.

On smaller squares the pilot first reduces speed. A speed below the aircraft's calculated minimum is raised.
The minimum accounts for climb-out speed, the speed needed to retract flaps and the extra lift needed in a bank
at the current weight. When four legs no longer fit, the pilot flies a clockwise circle around the marker.
If the circle lacks room, the ordering Game Master sees the **minimum side length** at submission or on saving
an edit. The order still runs with the tightest safe circle. The amber outline stays at the size you selected.

At completion the Game Master sees two maximum distances outside the square, rounded up to metres.

- **On station** includes the first corner and every subsequent turn. A zero means every sampled position was
  inside. The server samples about four times a second and measures to the nearest edge or corner.
- **Joining** includes the inbound leg and any return to the pattern after moving the marker or an Engage pass.
  The station clock waits for the inset route near the centre or for the aircraft to settle onto the circle
  near its tangent. Leaving the outline after that counts against the on-station result. Separate Engage passes
  and the trip home contribute to neither distance.

### Choosing a Patrol size

These are **offline estimates for Arma Reforger**, in metres, with full tanks, standard crew, no extra cargo,
default speed, a 600 m height setting at Arland (2,850 east, 2,025 north) and 300 seconds in calm air.
**Calm minimum** is the smallest whole-metre side containing that simulated track. **GM minimum** includes
tracking room around the autopilot's minimum circle. Use the GM value when placing the marker. The last four
columns give peak distance outside **on station** for each selected side, rounded to the nearest metre.

| Aircraft | Calm minimum | GM minimum | 2 km | 4 km | 6 km | 8 km |
|---|---:|---:|---:|---:|---:|---:|
| A-10 | 1,704 | 1,855 | 0 | 0 | 0 | 0 |
| Su-25 | 1,542 | 1,676 | 0 | 0 | 0 | 0 |
| C-130J-30 | 2,731 | 2,999 | 365 | 0 | 0 | 0 |
| C-130J | 2,660 | 2,920 | 330 | 0 | 0 | 0 |
| An-12B | 2,486 | 2,729 | 243 | 0 | 0 | 0 |

The model uses the A-10's logged turn response for all five aircraft with their own bank and speed settings.
Actual tracks can vary with wind, terrain, load and fuel burn. The pilot recalculates the pattern on arrival.
For a full transport, choose at least **4 km** from the menu. If a boundary matters, allow extra room for joining.

### Engage targets found there

**Off** is the default for each marker. The setting appears only on aircraft with a configured first attack.
With it **On**, the pilot checks the marked circle or square for eligible opposing ground units. The pilot uses
the first profile action once per matching unit, then rejoins the circuit. A pass can take the aircraft outside the
outline. The station clock pauses for the pass and rejoin. The next search waits for another 30 seconds on station.

Switch **Engage targets found there** off to stop the action and resume the circuit. The same happens if the unit
leaves the area or stops qualifying. The pilot finishes levelling before changing course.

## Properties of an aircraft

| Property | What it does |
|---|---|
| AI flight | Waiting, Fly (starts the points placed with Ctrl), Come home |
| Vehicle → Fuel | Current tank percentage. Change it while parked to choose the fuel load |
| Ordnance | A full, fresh set of stores. The choices are the aircraft's own |
| Repair state | Undamaged, light or heavy damage |
| AI crew | None, pilot only, full crew |

Set ordnance and crew while parked. Players must leave before the loadout can be changed. The mission supplies a crew if
the pilot seat is empty. A player at the controls or an autopilot already in use prevents an AI departure.
A refused start leaves the existing crew and cargo in place.

## Aircraft from off the map

1. Place an **Aircraft entry point** from the Entity Browser near the map edge. Double-click it and choose **Aircraft**.
2. After changing aircraft, reopen the properties to see its ordnance choices. Set **Side**, **Height** and **Appears**.
   **Right here** uses the marker's location. The other choices place it 3, 6 or 10 km farther from the map centre.
3. Select the entry point. For a landing, place **Land and park here** first. Otherwise the aircraft leaves on the
   entry side of the map. If the spawn lies inside or close to the edge, the exit point extends beyond that edge.
4. Give the entry point one or more tasks. Finish with a click without Ctrl. Each finished order calls in one aircraft.
   Deleting that last marker during the short placement delay cancels only its order.

After the last task the aircraft enters **RETURNING**. A landing starts within 1 km of the approach point. A departing
aircraft must be outside the map and within 1 km of its exit before normal removal. **HOME** confirms departure or
parking. A player aboard prevents removal.

The server checks the mod's flight limits separately from the map edge. A transit leg that makes less than 50 m
of progress in four minutes triggers a return attempt. After repeated failed returns, an entry aircraft can leave
instead of landing. If the flight ends **STOPPED** inside the map, the aircraft stays in the world.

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
Variants use the nearest profile in their prefab ancestry. Flight messages and the mission start log use its display
name. For example, the short **C-130J** has its own profile even though it shares a resupply entry with the **C-130J-30**.

`m_fCruisePower` is the engine power fraction used to estimate fuel at mission speed. It defaults to 0.4.
The Su-25 uses 0.2 at 450 km/h, allowing some margin above the estimated 0.173 needed in level flight at full
weight with the base loadout. This setting affects planning only. It does not command the throttle.
For a landing, the planner allows 15 seconds to turn, then travel to the approach at mission speed.
Approach and rollout use 85% of cruise power for 120 seconds plus the time to cover 9 km at mission speed.
Taxi adds 240 seconds at idle. The planner also sets aside 10% of tank capacity. An off-map exit uses a
45-second turn allowance and travel to the exit. Before takeoff the planner allows 45 seconds at full power.
Station estimates from parking include another 70 seconds at cruise power for climb-out and the turn back.

## From script

```
R3D_FlightTask loiter = new R3D_FlightTask();
loiter.m_eTask = R3D_EFlightTask.ORBIT; // the existing Circle task
loiter.m_vPosition = place;
loiter.m_fRadius = 3000;
loiter.m_fSeconds = 120;

R3D_FlightTask patrol = new R3D_FlightTask();
patrol.m_eTask = R3D_EFlightTask.PATROL;
patrol.m_vPosition = place;
patrol.m_fAreaSize = 8000;
patrol.m_fHeight = 600;
patrol.m_fSeconds = 300;
patrol.m_bEngage = false;
string why = R3D_PlannedFlight.Order(aircraft, {loiter, patrol});
```

Call `Order` on the server. It uses the same fuel rules as a Game Master order. Use `R3D_AircraftSetup.SetFuel(aircraft, 0.75)`
before ordering to choose 75% explicitly. `R3D_AircraftSetup.GetFuel(aircraft)` returns the live fraction, or -1
if there are no tanks. An empty string from `Order` means the flight started. `R3D_PlannedFlight.Call` starts an aircraft in
the air. After changing a task in script, call its marker's `SettingsChanged()` or, for a task without a marker,
`flight.TaskChanged(task)`. Use `GetOnState()` for flight status. On the server, `m_fStationSeconds` holds elapsed
time on the task. `m_fMaxOutside` holds the on-station Patrol result in metres and `m_fJoinOutside` the separate
joining result. `m_Patrol.m_fMinSide` gives the current planned minimum for Patrol. Reusing a task in another order copies its
settings. For separate live edits or progress tracking, keep a separate task object per aircraft.
