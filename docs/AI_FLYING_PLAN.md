# R3D AI Flying: Plan

Status: P1-P5 built (autopilot, landing, taxi, takeoff, air resupply, air drops). P7 first version built 2026-12-16: see docs/AIR_MISSIONS.md (Scenario Framework start action included; no airfield mode yet). Written 2026-12-10.

This covers four features and the shared pieces under them:

1. **A-10 close air support (CAS)**: ground troops call in an A-10 strike.
2. **C-130 supply air drop**: a C-130 drops cargo by parachute over a drop zone. This uses the parachute system being integrated this week.
3. **C-130 airfield resupply (Conflict)**: a Captain or above orders a C-130 full of supplies at an ordering point built at an airfield base. The C-130 spawns in the air at the map edge, flies set points, lands, taxis to the supply dump, offloads, then takes off and despawns at the map edge.
4. **Workbench air mission editor**: mission makers and server owners lay out supply, airborne and CAS missions as visual waypoints. Each waypoint stores position, heading, height ASL and action triggers.

Decisions already made:
- The plan lives here in R3D Core.
- AI crew sit in the seats (visible, killable) while a Core autopilot flies.
- The target is Conflict on dedicated multiplayer.
- Cost, cooldown, rank and limits are configurable, with proposed defaults.

---

## 1. What exists today

### In R3D Core
| Area | What is there | File |
|---|---|---|
| Flight model | ADM fixed-wing simulation, engines, wings, control surfaces | `scripts/Game/Aerodynamics/*` |
| Control inputs | `ADM_AirplaneInput.GetInput(ADM_InputType)` is the single read point for every control surface. Terrain awareness already overrides it during a fly-up | `ADM_AirplaneInput.c:71` |
| Player gate | Every input setter returns early unless `IsControlActive()`, which needs the **local player** in a piloting seat. On a dedicated server with an AI pilot it is always false | `ADM_AirplaneInput.c:379` |
| Ground handling | Brakes, parking hold and nosewheel steering run in `EOnSimulate`, only where `RplComponent.IsOwner()` | `ADM_AirplaneInput.c:467` |
| Network | The owner sends its transform every 50 ms; the server rebroadcasts; proxies interpolate | `R3D_NwkPlaneMovementComponent.c` |
| Weapons | Stores release, ripple and group fire through `R3D_StoresFire`, triggered from `WeaponFire` (player input) | `Weapons/R3D_StoresFire.c` |
| Terrain awareness | Down ray, forward ray fan, escape prediction, automatic fly-up. Reusable as the autopilot's safety net and terrain sensor | `Cockpit/R3D_TerrainAwarenessComponent.c` |
| Aircraft systems | Power, APU, engine start, gear, ramp states, cargo slot loading | `Vehicles/Miscellaneous/R3D_Toggle*.c`, `R3D_LoadAircraftCargoAction.c` |
| Editor | No Workbench plugins or tools, and no waypoint, route or air-drop code | — |

### In the test projects
- **Flying code (`H:\R3D\R3D_C130_Test\Scripts\Game\R3D_C130Test.c`):**
  - `TickTakeoff` (line 7532): ramp close, power, APU and engine start, flaps, run-up, brake release, rotation and climb.
  - `FlyBankAlt` (line 7863): an altitude-to-climb-rate-to-pitch controller with a trim integrator, plus a bank controller.
  - `TickCircuit`: level-off, timed turns and line intercept.
  - All of these work in game. They are the starting point for the Core autopilot.
  - Sign conventions are known: C-130 elevator pull is −1, aileron +1 rolls right.
- **No landing autopilot exists anywhere yet.** Approach, flare, touchdown, rollout, braking and taxi are the largest new flight work.
- **A-10:** the A-10 tests (`H:\R3D\R3D_A10_TakeoffTest`) cover takeoff, the GAU-8, Mk82 stores and multiplayer stores firing.

### C-130 specifics
- **Cargo:** the C-130 has a `MainCargo` slot (`R3D_LoadableCargoSlot`), jumpmaster seats (`JumpmasterL/R`), a jump seat, and ramp states (Closed, Level, Down).
- **Supplies:** it has **no Conflict supply container**. The editor traits say `TRAIT_SUPPLYSTORAGE_LARGE`, but there is no `SCR_ResourceComponent`.
- **Missing parachute work:** Zelik's parachute work was **not found**. I searched:
  - every R3D Core branch and commit;
  - the ZSF_CORE and ZSF_ASSETS repos, their branches and the ZSF_CORE stash;
  - every file under `H:\R3D`;
  - the ProjectRedlineMods org code search.

  The plan therefore defines a small interface the parachute system plugs into (section 6).

### What vanilla gives us (and does not)
Vanilla has no AI that can fly a fixed-wing aircraft or a helicopter:
- `AIHelicopterMovementComponent` is an empty class.
- The autopilot helpers are marked obsolete.
- The only scripted flight is `SCR_HelicopterCinematicFlyComponent`, which nudges velocity.

So **all flying is ours**. What vanilla does give us is good:
- **AI crew spawning:** `BaseCompartmentSlot.SpawnCharacterInCompartment`, `SpawnDefaultOccupants`.
- **Conflict supplies:** `SCR_ResourceComponent`, the consumer/generator/container classes, `SCR_CampaignMilitaryBaseComponent.AddSupplies`.
- **Rank:** `SCR_CharacterRankComponent.GetCharacterRank`, `SCR_ECharacterRank.CAPTAIN`.
- **Build gating:** the building budgets `RANK_CAPTAIN` and `CAMPAIGN` (supply cost), with `COOLDOWN`.
- **Requests:** the faction commander request menu and `SCR_MapCommandCursor`, for picking a map point.
- **Map markers.**
- **Editor tooling:** World Editor drawing and tool APIs.

Appendix A has the exact API references.

---

## 2. Architecture

```
                 Conflict / Scenario Framework / Game Master / Workbench mission
                                         │  (requests, validated on the server)
                                         ▼
 ┌──────────────────────── R3D_AirOpsManager (server GameSystem) ────────────────────────┐
 │ queue, limits, cooldowns, costs, spawn, despawn, map markers, notifications, XP       │
 └─────────────┬───────────────────────────────┬─────────────────────────────────────────┘
               │ creates                       │ reads
               ▼                               ▼
   R3D_AirTask (CAS / AirDrop /        R3D_FlightPlan (waypoints + actions)
   AirlandResupply / Airborne / Custom)  R3D_AirfieldData (runways, taxi, dump, patterns)
               │ drives
               ▼
 ┌──────────── on the aircraft prefab ─────────────────────────────────────────────────┐
 │ R3D_AircrewComponent    spawns and keeps the AI crew, bail-out, crew death → abort   │
 │ R3D_AutopilotComponent  flight director: modes, guidance and control laws → inputs  │
 │ R3D_TerrainAwareness    already built: sensing and the safety fly-up (has priority)  │
 │ R3D_AirCargoComponent   supplies container, drop and offload, parachute interface    │
 │ ADM_AirplaneInput       GetInput(): TAWS override > autopilot override > player      │
 └──────────────────────────────────────────────────────────────────────────────────────┘
```

Principles:
- **Server only.** The aircraft is owned by the server while AI fly it. The autopilot runs only where `RplComponent.IsOwner()` is true. Clients see it through `R3D_NwkPlaneMovementComponent`, unchanged.
- **One input seam.** The autopilot never presses keys. `ADM_AirplaneInput.GetInput()` asks, in priority order: TAWS fly-up, then autopilot, then player. Ground controls (brakes, steering, parking brake, reverse) and gear, flaps, ramp and weapon release get the same treatment through new autopilot-aware setters. This replaces the test-only `R3D_TestSet*` hooks with a real Core API.
- **Data, not code, per aircraft.** Control-law gains, pull and roll signs, approach speeds, flap schedules and drop speeds live in an `R3D_AutopilotProfile` config on each aircraft prefab, so the A-10, C-130 and later aircraft share one autopilot.
- **Everything is a flight plan.** CAS, air drop, airfield resupply and editor missions all compile to the same waypoint list with actions. The request systems only choose and fill a template.

---

## 3. Core building blocks

### 3.1 `R3D_AutopilotComponent` (flight director)
This is a server-side component on each AI-capable aircraft.

**Input contract.** It exposes `bool OverridesInput(ADM_InputType)` and `float GetInput(ADM_InputType)`, mirroring TAWS. New `ADM_AirplaneInput` setters, `SetAutopilotGround(...)` and `SetAutopilotSystems(...)`, cover:
- wheel brake, parking brake and nosewheel steering;
- thrust (set directly, not as a rate) and reverse;
- gear, flaps, speed brake;
- the weapon-release request (section 3.6).

**Modes** (a state machine; each mode outputs bank, pitch and speed targets):

| Mode | Purpose | Notes |
|---|---|---|
| `HOT_START` | Spawned in the air | Engines running at once (needs an ADM "hot start": RPM set without the start sequence), gear up, flaps up, trim set, initial velocity along the heading |
| `TAKEOFF` | Promote `TickTakeoff` | Line-up, run-up, roll, rotate at Vr, climb, gear up, flaps up |
| `TRACK` | Fly to the next waypoint | Lateral: line intercept with turn anticipation (lead turns using the turn radius). Vertical: climb or descend at a profile rate to the waypoint altitude. Speed: auto-throttle |
| `ORBIT` | Hold over a point | For CAS loiter and drop-zone holds |
| `ATTACK` | CAS runs | Section 3.6 |
| `DROP_RUN` | Air drop | Slow to drop speed, open the ramp, hold altitude and heading, release at the computed release point |
| `APPROACH` | To a runway | Downwind/base or straight-in, line-up on the final approach course, 3° glidepath, gear and flaps schedule, speed reduced to Vapp |
| `LAND` | Flare, touchdown, rollout | Flare from a set radar altitude, idle, de-rotate, brakes plus reverse, hold the centreline using nosewheel steering and rudder |
| `TAXI` | Ground movement | Follow airfield taxi points at a set speed; turn on the nosewheel; stop at the parking point |
| `GO_AROUND` | Unstable approach | Full power, climb, back into the pattern. Triggers on centreline or glidepath error, speed, or an obstacle |

**Control laws:**
- **Source:** start from the test code (`FlyBankAlt`: altitude to climb rate to pitch with a trim integrator, plus bank).
- **Outer loops to add:**
  - heading and track to bank;
  - speed to throttle;
  - glidepath to target vertical speed;
  - centreline to heading.
- **Inner loops** stay pitch and bank to elevator and aileron with rate damping.
- **Gains, limits and signs** come from `R3D_AutopilotProfile`.

**Sensing:**
- Position and velocity come from physics. Attitude comes from the transform.
- Radar altitude and the terrain ahead come from **R3D_TerrainAwareness** (expose its terrain samples).
- The vertical guidance gets a **terrain floor**: the commanded altitude is never below the highest terrain on the next N km of the route plus a margin. This is the fix for the hill that the circuit test hit.

**Safety:**
- A TAWS fly-up always wins.
- A stall guard adds power and lowers the nose.
- Bank and g limits come from the profile.
- If the aircraft is damaged (an engine or a control surface lost), the aircraft aborts to "RTB/Despawn", or the crew bail out on a fatal hit.

### 3.2 `R3D_AircrewComponent`
- **Spawning:** on the server, spawn the pilot (and co-pilot) with `BaseCompartmentSlot.SpawnCharacterInCompartment(prefab, group)`, in one `SCR_AIGroup` for the faction.
  - Crew prefabs per faction are configurable. The US default is `Character_US_HeliPilot.et`, which has the coveralls and the SPH-4 helmet.
- **Keeping the crew seated:** call `AIControlComponent.DeactivateAI()` after seating. The characters stay killable, but vanilla AI never asks them to dismount. Vanilla AI would otherwise pull them out because:
  - the aircraft is a "car" to vanilla;
  - `SCR_AIVehicleCombatActivity` dismounts crews of unarmed vehicles;
  - fire damage triggers a get-out.
  - Pin the group's lifecycle to manual so dormancy code leaves it alone.
- **Faction:** the crew set the aircraft's faction through `SCR_VehicleFactionAffiliationComponent`, so enemy AI and AA engage it. `UnitType Aircraft` is already set.
- **Loss of the pilot:** if the pilot dies, the autopilot keeps flying only if `m_bAutopilotWithoutPilot` is set (default false, so the aircraft goes down). If both pilots die, control is lost and the aircraft crashes.
- **Bail-out:** on a fatal hit, `EjectOccupant(forceEject, ejectOnTheSpot)` plus the parachute interface (section 6) for each crew member.
- **Despawn:** delete the crew and the aircraft together at the map edge.

### 3.3 `R3D_FlightPlan` and `R3D_AirWaypoint` (shared data)
```
[BaseContainerProps()] class R3D_AirWaypoint
  vector  m_vPosition        // world XZ, Y = altitude (meaning set by m_eAltRef)
  vector  m_vAngles          // heading (yaw) at the point; for runway, drop and attack points
  R3D_EAltRef m_eAltRef      // ASL | AGL | RUNWAY (relative to the airfield)
  float   m_fSpeedKmh        // 0 = profile default
  float   m_fRadius          // completion radius / fly-by vs fly-over
  R3D_EWaypointTurn m_eTurn  // FLY_BY (anticipate) | FLY_OVER
  ref array<ref R3D_AirAction> m_aActions   // run in order on arrival (or at lead distance)
```
Actions (`R3D_AirAction`, `[BaseContainerProps()]` subclasses, in the same style as the Scenario Framework actions):
- **Aircraft configuration:** `SetGear`, `SetFlaps`, `SetLights`, `SetRamp(Closed/Level/Down)`, `SetSpeed`, `SetAltitude`.
- **Holding:** `Orbit(seconds | until event)`, `Wait`.
- **Cargo:** `DropCargo(slot | all, stick spacing)` and `Paradrop(troops)`.
- **Weapons:** `Attack(target, weapon, pattern)`.
- **Airfield:** `Approach(airfield, runway)`, `Land`, `Taxi(airfield, to: dump | parking | runway)`, `OffloadSupplies(amount | all)`, `Takeoff(airfield, runway)`.
- **Despawn:** `Despawn`.
- **Hooks:** `FireScenarioFrameworkAction` / `RunScenarioFrameworkLayer`, so missions can chain into Scenario Framework logic. `Notify(faction, text)` for messages.

A plan is `array<ref R3D_AirWaypoint>` plus aircraft prefab, faction, crew, cargo and entry/exit rules (spawn at the map edge along a bearing, or at a named point).

### 3.4 `R3D_AirfieldData` (airfields in Core)
Neither vanilla map gives us usable airfield data:
- There is no airfield base type: `SCR_EServicePointType` has `HELIPAD` but no runway.
- Runways are **roads** of type `ROADT_RUNWAY`, but `BaseRoad` does not expose its type. Only `GetWidth()` and `GetPoints()` are available, through `ChimeraAIWorld.GetRoadNetworkManager().GetRoadsInAABB/GetClosestRoad`.

Plan:
- **An `R3D_AirfieldEntity` prefab per vanilla airfield.**
  - Shipped in Core and placed in a Core world layer, or found by name.
  - Each is a `R3D_AirfieldData` config (`.conf`) selected by world.
  - Fields:
    - `m_sName`, plus runways (each with both thresholds, width, elevation, usable length, preferred direction, approach and departure points);
    - taxi network points;
    - the supply-dump point and heading;
    - parking points;
    - the pattern altitude and side;
    - the arrival and departure map-edge bearings.
- **Arland:** the runway is known from the tests:
  - start about `927.7, 39.1, 2641.7`, heading 75°;
  - about 400 m behind and 900 m ahead are usable (about 1,300 m).
  - It is short for a C-130: assault landing with full flaps and max braking. The runway capture needs a precise threshold and stop point.
- **Everon:** capture in Workbench with the editor tool's runway detect (section 7). It reads the widest, longest straight road near the airfield from the road network, then snaps thresholds to the ends. Coordinates are not guessed here.
- The same tool lets server owners add airfields on modded maps. Those airfields then appear to the ordering point automatically.
- **Wind:** none for now (the flight model has no wind). Pick the runway direction from the configured preferred direction, or from the arrival bearing.

### 3.5 `R3D_AirOpsManager` (server GameSystem)
- Server-only `GameSystem`, in the same style as vanilla `SCR_SuppliesTransportSystem`.
- **Owns the queue:** at most N aircraft airborne per faction, and per type (defaults: 1 C-130 and 1 A-10 per faction).
- **Checks:** cooldowns (per faction and per player, using `WorldTimestamp` like `SCR_CampaignNetworkComponent`), cost, and rank. It re-checks everything on the server.
- **Spawn:** the map edge comes from the world/terrain bounds, along the arrival bearing, out of sight and at least 1 km from players.
- **Lifecycle:**
  - Timeouts: abort if a task takes longer than its budget, so a stuck C-130 can't block the queue forever.
  - Cleanup: despawn once the aircraft is back at the edge.
  - Refunds: partial refund on abort, configurable.
- **Map markers:** use `SCR_MapMarkerManagerComponent`.
  - A dynamic marker on the aircraft for its own faction (optional).
  - A `DOT_CIRCLE` on the drop or CAS zone.
- **Messages and XP:** notifications and `SCR_XPHandlerComponent.AwardXP` with `CUSTOM_n` rewards.

### 3.6 CAS (A-10 attack logic)
- **Weapon gate:** add `RequestAutopilotFire(weaponGroup)` to `ADM_AirplaneInput`, so `UpdateWeaponFire` and `R3D_StoresFire` can be triggered without the player gate. The weapon owner must be the pilot character, which `R3D_StoresFire.GetPilot` already handles.
- **Patterns:**
  - **Gun strafe:**
    - Roll in from about 1,500 m AGL at 30° dive, from about 3 km out.
    - Aim with gravity drop and lead for the GAU-8 muzzle velocity.
    - Fire bursts between about 1,200 and 800 m slant range.
    - Pull off at about 300 m AGL at 4 g.
  - **Mk82 level or dive bomb:** the release point comes from a fast ballistic prediction (Euler integration with the bomb's drag). This is the same math as a CCIP calculation, run backwards for the release point.
- **Run axis:** chosen to avoid friendly positions, or a "final attack heading" from the request. Re-attack count comes from the request (`passes`, `weapons`).
- **Targeting:**
  - The default is the **map point** from the request, with a target-area radius.
  - Optionally, when a target is in the area, the aircraft attacks the nearest enemy vehicle or group it can see. Use perception (`PerceptionComponent`) or a server-side query of enemy entities in the radius, plus line of sight.
- **Friendly-fire guard:** abort or hold fire if friendlies are within the danger-close radius of the impact point. The default is 150 m for the gun and 300 m for Mk82. Configurable, and it can be overridden by "danger close" in the request.
- **Vanilla reference:** `SCR_AirstrikePrototype` (projectiles from above) is a fallback for a "no-aircraft" mode on servers that don't want flying AI.

### 3.7 `R3D_AirCargoComponent` (C-130)
- **Supplies container:**
  - An `SCR_ResourceComponent` on the C-130, or better on a cargo part in `MainCargo`.
  - Use consumer and generator configs in the same style as vanilla `Consumer_HelicopterUnload.conf` / `Generator_HelicopterUnload.conf` (`VEHICLE_UNLOAD` / `VEHICLE_LOAD`, range about 25–40 m).
  - Players can also unload by hand with the vanilla `SCR_ResourceContainerVehicleUnloadAction`.
- **Automatic offload:**
  - The `SCR_UnloadSuppliesWaypoint` pattern: the aircraft's `VEHICLE_UNLOAD` consumer plus the base's DEFAULT generator.
  - A `CallLater` loop transfers chunks (for example 250 every 2 s) while the ramp is down at the dump, so players see the depot fill.
  - The base needs storage capacity at the dump (a supply depot), or the generator has nowhere to put it.
  - Do not use the partial branch of `SCR_ResourceSystemHelper.SimpleResourceTransfer`: it has a bug.
- **Air drop:** one drop item per pallet. Each spawns at the ramp with the aircraft's velocity and goes through the parachute interface. On landing the pallet becomes a vanilla supply crate holding N supplies (an `SCR_ResourceComponent` container with `m_eOnEmptyBehavior DELETE`), so players load it into trucks or a depot as usual.

---

## 4. The four features

### 4.1 A-10 close air support
**Request:**
- **Menu entry:** "Request Close Air Support" in the **faction commander / support request menu**. Subclass `SCR_FactionCommanderBaseMenuHandler` and add an entry config, or add a map radial entry via `SCR_MapRadialUI.GetOnMenuInitInvoker()` for servers without commanders.
- **Picking the point:** an `SCR_MapCommandCursor` subclass. Its `CanExecuteCommand(vector)` checks range from friendly bases, map bounds and danger close.
- **Options:** weapons (gun / bombs / both), passes (1–3), attack heading (auto / chosen), and a "danger close" acknowledgement.
- **Validation on the server:** the client sends `[RplRpc Reliable Server] RpcAsk_RequestAirTask(type, pos, heading, options)` on an `R3D_AirOpsPlayerComponent` (a PlayerController component). The server re-checks rank, cooldown, cost and limits, then queues the task.
- **Defaults** (all configurable):
  - rank Lieutenant;
  - 300 supplies from the requesting player's nearest friendly base, or the player supply allocation;
  - 10-minute faction cooldown;
  - 1 A-10 airborne per faction.

**Flight:**
1. Hot start at the map edge on the bearing nearest the target, at 2,500 m AGL, 600 km/h.
2. TRACK to the initial point (IP) 6 km from the target, then ORBIT if the queue requires it.
3. ATTACK passes.
4. Egress to the map edge and despawn.

Marker: the CAS zone circle for the requesting faction and a "CAS inbound, ETA x" notification.

**Done when:**
- The A-10 arrives, completes the passes on a test target and leaves.
- No friendly is hit when one is inside the guard radius.
- It is shot down by enemy AA AI.
- All of this works on a dedicated server with two clients.

### 4.2 C-130 supply air drop
**Request:** the same menu as CAS, using "Request Supply Drop" and a drop-zone cursor. Options are the amount (bundles of 250), smoke at the drop zone, and the run heading.
- **Defaults:** rank Lieutenant; the cost equals the supplies dropped plus a delivery fee; 15-minute cooldown.

**Flight:**
1. Hot start at the edge.
2. TRACK to an entry point 8 km out at 1,200 m AGL.
3. Descend to the drop altitude: 150–200 m AGL for static-line style, set by the parachute system.
4. Ramp Level, then Down at 1 minute out, and slow to the drop speed (C-130: about 240 km/h, flaps 50%).
5. DROP_RUN: release pallets at the computed release point. The release point accounts for the forward throw before the canopy opens, using the parachute system's opening model.
6. Ramp closed, climb and egress.

**Done when:**
- Pallets land within 150 m of the drop zone on flat ground.
- The supplies can be loaded into a truck.
- Nothing spawns inside terrain.
- It works on dedicated multiplayer.

### 4.3 C-130 airfield resupply (Conflict)
**Ordering point prefab (`R3D_AirResupplyTerminal`):**
- A composition (a radio or operations table) buildable at any base, but **usable only when the base's area contains an `R3D_AirfieldEntity` runway**.
- Placement rank: give the prefab's `SCR_EditableEntityUIInfo` the **`RANK_CAPTAIN` budget**. The vanilla building budget editor then blocks lower ranks with "rank too low". It also gets a `CAMPAIGN` budget (build cost).
- To add it to the building menu, add it to each faction's **COMPOSITION entity catalog** with `SCR_EntityCatalogEditorData` for the building mode and a `SERVICE_*`/`TRAIT_LOGISTICS` label. Those faction catalog `.conf` files were not in the dumps: find the exact paths in Workbench, then mod them in Core.
- Its component `R3D_AirResupplyTerminalComponent : SCR_MilitaryBaseLogicComponent` auto-links to its base, follows base faction changes, and finds the airfield and the base's `SUPPLY_DEPOT` service.
- **Action:** a user action "Order C-130 resupply" (with an amount choice).
  - The action uses `SCR_CharacterRankComponent.GetCharacterRank(user)`, needs Captain or above, and checks `!= INVALID` (INVALID ranks as highest).
  - It is shown greyed out with a reason (rank, cooldown, no airfield, base contested, aircraft already inbound).
  - The server re-validates through an RPC.

**Cost model** (proposed default; all configurable):
- **Free supplies with a long cooldown** (an "air bridge" from HQ): 1,500 supplies per sortie, 20-minute cooldown per base, 1 C-130 at a time per faction.
- Alternative: charge from the faction HQ's stock and move them, so it isn't free supply generation.

**Flight:**
1. Hot start at the edge on the airfield's arrival bearing.
2. TRACK the arrival route (the airfield's approach points, terrain-floored).
3. APPROACH and LAND.
4. TAXI to the supply dump point and stop.
5. Ramp Down.
6. Offload loop into the depot (section 3.7); a players-nearby check pauses the taxi.
7. Ramp Closed.
8. TAXI to the runway, TAKEOFF, depart, and despawn at the edge.

**Notifications:**
- "Supply flight inbound to <base>, ETA".
- "Landed".
- "Offloading x/y".
- "Departed".

The base's supplies counter rises live. XP: `SUPPLIES_DELIVERED`-style XP to the orderer, at a reduced rate.

**Done when:**
- On Arland in Conflict, a Captain builds the terminal and orders.
- The C-130 lands, stops at the dump, the base gains the supplies, and it departs and despawns.
- A Private cannot place it or order.
- It works with two clients on a dedicated server.
- Ground runway incursions, such as a vehicle on the runway, cause a go-around. See risk R4.

### 4.4 Airborne operations (later phase)
These are the same as the air drop, but:
- paratroopers board the cargo seats, as players at an ordering point or as AI groups;
- they are ejected in a stick at a set spacing over the drop zone, through the parachute interface;
- player paratroopers get a "Jump" action while the ramp is Down and the jump light is green, in the same style as the C-130's existing jumpmaster seats.

---

## 5. Multiplayer and performance
- **Ownership:** AI aircraft are server-owned. Check the ownership hand-off if a player takes the seat of an AI aircraft. The default is to lock the pilot seats with `SetCompartmentAccessible(false)` while the AI fly.
- **Network:** `R3D_NwkPlaneMovementComponent` sends 20 updates a second, using unreliable RPCs through the server. That is fine for one or two aircraft, but measure bandwidth with 60+ players. An option is to lower the rate when the aircraft is far from every player.
- **Autopilot load:**
  - The autopilot runs every frame on the server only, for at most a few aircraft.
  - TAWS traces stay at 5 Hz.
  - The terrain floor uses height-map samples (`GetSurfaceY`), not traces, along the route every 2 s.
- **Streaming:** check that the server simulates the aircraft at the map edge with no players near, and that proxies get it when it comes into range.
- **Persistence:** none in the first version. Tasks in flight are lost on a server restart and refunded.

---

## 6. Parachute interface (for Zelik's system)
Core defines only this. The parachute system implements it in its own mod or in Core later.
```
class R3D_ParachuteProvider                // registered by the parachute mod at game start
  bool DeployCargo(IEntity cargo, vector releaseVelocity, R3D_ParachuteParams p);
  bool DeployCharacter(IEntity character, vector releaseVelocity, R3D_ParachuteParams p);
  float GetOpeningDelay(R3D_ParachuteParams p);   // s from release to canopy open
  float GetDescentRate(float massKg);             // m/s under canopy, for the release-point maths
class R3D_ParachuteParams { bool m_bStaticLine; float m_fOpenAltitudeAgl; ResourceName m_sCanopyPrefab; }
static R3D_AirDrop.SetProvider(R3D_ParachuteProvider p)   // a fallback provider does a simple drag-limited fall
```
**Questions for tomorrow:**
- How does the parachute system attach to a cargo entity and to a character?
- Is it physics-driven (drag) or an animation and velocity clamp?
- Does it replicate the canopy itself?

The answers decide whether drops spawn the canopy on the server only.

---

## 7. Workbench air mission editor

### 7.1 What the user does
1. Drop an **`R3D_AirMission`** entity into the world, or start the **R3D Air Mission tool** from the World Editor toolbar.
2. Click on the terrain to add waypoints. Each click adds `R3D_AirWaypoint` N at the clicked XZ, with the height set by the tool panel:
   - "AGL 300 m" (stored as ASL = terrain + 300), or
   - "ASL 500 m", or
   - "Runway".
   - Shift+wheel raises or lowers the selected point. Ctrl+click inserts between points. Delete removes.
3. Pick a waypoint and edit it in the property panel: speed, turn type and **actions**. The action array uses the same `R3D_AirAction` classes as the runtime, with dropdowns.
4. Move points with the gizmo, which updates position and heading.
5. **Validate:**
   - terrain clearance along every leg, using samples along the 3D path against `GetTerrainSurfaceY`;
   - turn radius versus speed and bank (can the aircraft make the turn);
   - climb gradient versus the aircraft profile;
   - runway alignment for Land actions;
   - drop-run length.

   Problems show as red segments and a list.
6. **Preview:** a ghost aircraft runs along the route at speed in the editor viewport (kinematic, not physics) to show timing and the ETA at each point.
7. **Trigger:** missions start from a Scenario Framework action (`R3D_SFAction_StartAirMission`), a trigger, the game start, a Game Master button, or a server command.

### 7.2 How it's built (Workbench API)
- **Storage:** `R3D_AirMission : GenericEntity` (or a component), holding these fields:
  - `[Attribute()] ref array<ref R3D_AirWaypoint> m_aWaypoints`.
  - In `R3D_AirWaypoint`, `[Attribute(params: "inf inf purpose=coords space=world anglesVar=m_vAngles")] vector m_vPosition` and the matching `purpose=angles` field. This is the vanilla `SCR_EditorLinkComponent` pattern and gives move and rotate gizmos per waypoint.
  - The data loads into script members at runtime with no `IEntitySource`. That works on a dedicated server, unlike shape point data.
- **Drawing:** `_WB_AfterWorldUpdate` with `_WB_GetAfterWorldUpdateSpecs` returning `CALL_WHEN_ENTITY_VISIBLE`. It draws:
  - the route polyline (`Shape.CreateLines`);
  - altitude stalks from each point to the ground (`CreateLine`, or `CreateCylinder` as in `SCR_ScenarioFrameworkSlotWaypoint`);
  - heading arrows (`CreateArrow`);
  - completion-radius discs (`CreateCircle`);
  - labels with `DebugTextWorldSpace.Create` showing number, ASL/AGL, speed and actions;
  - colour by validation;
  - all with `ShapeFlags.ONCE | NOZBUFFER` for the selected mission, and dimmed otherwise.
- **Recompute:** `_WB_OnKeyChanged` recomputes the validation.
- **Tool:** `R3D_AirMissionTool : WorldEditorTool` (`[WorkbenchToolAttribute(...)]`).
  - Mouse events use `m_API.TraceWorldPos(x, y, ...)` to find the terrain point.
  - Edits go through `BeginEntityAction` / `CreateObjectArrayVariableMember(src, null, "m_aWaypoints", "R3D_AirWaypoint", i)` / `SetVariableValue(...)` / `EndEntityAction`, so everything is undoable. The template is vanilla `SCR_ShapeBrushTool`.
  - `MeasureTool` is the simplest example of tracing and live lines.
- **Context menu:** `_WB_GetContextMenuItems` / `_WB_OnContextMenu` on the mission entity: "Add point at camera", "Reverse route", "Snap last point to runway", "Validate", "Preview".
- **Airfield authoring:** the same tool has an "Airfield" mode that creates an `R3D_AirfieldEntity`.
  - "Detect runway" reads `GetRoadsInAABB` around the selected area and picks the widest straight road.
  - It places the thresholds, which the user can drag.
  - The user then clicks the taxi points, the dump point and the parking points.
- **Files:** Workbench-only code goes in `scripts/WorkbenchGame/R3D/AirOps/`. Runtime classes go in `scripts/Game/AirOps/`.

### 7.3 Templates
Missions can be saved as prefabs, for example `R3D_AirMission_CAS_Template.et` and `R3D_AirMission_Airland_Arland.et`. The runtime request systems (section 4) build their flight plans from these templates plus the request data:
- the airfield's arrival route;
- the CAS IP placement;
- the drop-run geometry.

That way server owners can change routes without code.

### 7.4 Game Master (later)
- **Editable mission:** an `SCR_EditableEntityComponent` on `R3D_AirMission`, plus custom `SCR_BaseEditorAttribute`s for waypoint height and actions. This follows `SCR_AIWaypointArtillerySupportShotCountAttribute`.
- **In-game route lines:** in the style of `SCR_WaypointLinesEditorUIComponent`.

---

## 8. Phases and tests
Every in-game test keeps a camera on the aircraft, uses the existing test harness style, and runs headless where possible. New test switches follow `-r3d*`.

| Phase | Build | Test (pass criteria) |
|---|---|---|
| **P1 Autopilot core** | `R3D_AutopilotComponent`, profile config, input seam in `ADM_AirplaneInput` (replaces the `R3D_TestSet*` hooks), HOT_START, TRACK, ORBIT, speed control, terrain floor | C-130 and A-10 spawned hot at the Arland edge fly a 6-point route over hills within ±30 m altitude and ±150 m track; no TAWS fly-up on a valid route |
| **P2 Approach and landing** | APPROACH, LAND, GO_AROUND, TAXI, TAKEOFF (promoted), Arland airfield data | 5 out of 5 C-130 landings stop on the Arland runway, taxi to a point within 10 m and take off again; a forced go-around works |
| **P3 Aircrew and multiplayer** | `R3D_AircrewComponent`, seat locks, crew loss, bail-out hook, `R3D_AirOpsManager` skeleton, edge spawn and despawn | Dedicated server with 2 clients: aircraft visible and smooth on both; killing the pilot downs the aircraft; despawn cleans up crew and aircraft |
| **P4 Airfield resupply (Conflict)** | Supplies container and offload, terminal prefab, catalog entries, rank, cooldown and cost, notifications, Everon airfield captured | Conflict Arland: the full order-to-despawn cycle, base supplies +1,500; rank and cooldown gating verified |
| **P5 Air drop** | Parachute interface plus the integration with your system, drop-run, pallets to crates, request menu and cursor | Drops land within 150 m of the drop zone and can be loaded into a truck |
| **P6 CAS** | Autopilot fire API, gun and Mk82 patterns, targeting, danger-close guard, request menu | A-10 hits a target vehicle with both weapon types; holds fire with a friendly inside the guard radius |
| **P7 Workbench editor** | `R3D_AirMission`, drawing, tool, validation, preview, Scenario Framework action, airfield mode | A mission authored in Workbench runs identically in game; the validation catches a leg through a hill |
| **P8 Airborne operations and Game Master** | Paratroopers, jump light and actions; Game Master editing | — |

P1 and P2 are the critical path: everything else depends on a reliable autopilot and landing. P7 can start in parallel after P1, because the data classes come first.

---

## 9. Risks and open points
- **R1 Landing a C-130 on Arland's short runway.** Needs a precise glidepath and flare, plus reverse and max braking. If the margins are too thin, the fallback is an assault-landing profile with a steeper approach and a touchdown zone right at the threshold. This is the highest technical risk; prototype it first in P2.
- **R2 Ground handling.** The aircraft run on vanilla wheeled physics (`ADM_AirplaneControllerComponent : CarControllerComponent`). Taxi turns, brake fade and nosewheel limits need tuning. Vanilla AI group despawn code can apply the handbrake and stop the engine on "car" vehicles (`SCR_AIGroup.StopVehicleDrivenBy` skips only the vanilla helicopter and airplane controllers). Guard against it by keeping the AI deactivated and the crew group out of the dormancy logic.
- **R3 Hot start.** ADM engines have a start sequence. Spawning in the air needs an instant-running API (set RPM, fuel flow and prop state). This is small but needs care with the engine damage and fuel code.
- **R4 Runway incursions.** Stationary vehicles or large debris on the runway (people on foot do not count). Ray or overlap check the touchdown zone and the rollout on short final, and go around if it is blocked. After 2 attempts the drop is cancelled with no refund.
- **R5 Building catalog paths.** The faction COMPOSITION catalog `.conf` files and the commander menu configs were not in the dumps. Locate them in Workbench before P4 and P5.
- **R6 Dumps versus the installed game.** The vanilla script dumps look current (1.9-era classes are present), but verify the signatures against the installed game when coding.
- **R7 Ownership.** It is inferred, not confirmed, that the server simulates an AI-piloted aircraft. Verify in P3 with an ownership log, because the autopilot must run on the owner.
- **R8 Parachute system details** (section 6).
- **R9 Balance.** Free airlifted supplies could swamp the Conflict economy. Start with long cooldowns and one aircraft per faction, and let server owners tune them.

**Decisions (from the "R3D Flight Systems" Google Doc, 2026-12-10).** The doc has the full answers; these are the ones that change the plan.
- **Reviews:** run the codex agent on every commit, review only (it spots errors and suggests; it does not edit). Performance, especially network traffic, is vital: stress test after each feature.
- **Modes:** all of Conflict SP, Game Master, Scenario Framework and custom scenarios; dedicated and single player first. English only, localisable later. Enemy markers off by default, with mission and server settings.
- **Player autopilot:** players get it too, through the C-130 console autopilot controls and the MFD; it can be switched off from the dash to take over.
- **AI-piloted seats:** the mission maker sets pilot and/or co-pilot. With only one AI pilot a player may sit in the other seat but gets the controls only if the AI pilot is incapacitated. Co-pilot takes over immediately when the pilot dies; with both dead the aircraft keeps its rough heading while descending (a random bank on some), then crashes. No bail-out. No refund for a shot-down aircraft.
- **Heights:** 50 m terrain clearance when navigating freely (done); scripted heights and paths are flown exactly, TAWS is the only net.
- **Hard landings:** damage for players and AI alike (gear and airframe above about 3 m/s sink, gear collapse above about 5 m/s, over-g in the air). Mission makers set damage per part (engines, wings, gear, fuel tanks).
- **Spawning:** event aircraft spawn at the map edge; mission makers may also spawn at an airfield or at a position and height, on or off, with fuel, loadout and damage values.
- **Airfields:** settings for every vanilla airfield, and a data format mission makers fill in for modded maps. Landing direction follows the arrival direction. Taxi path points per airfield, editable by mission makers. After offload: take off and leave by the map edge.
- **Blocked runway:** stationary vehicles and large debris (anything big enough to do damage); players and AI on foot do not count. Two landing attempts, then the drop is cancelled, no refund.
- **Resupply (Conflict):** 10 minute cooldown default (server setting) for resupply and paradrop; 1,500 supplies per flight; 1 C-130 per faction. Terminal: a supply-point composition (container, radio table, antenna, half netting), only at bases with a runway and a supply depot; anyone builds, Captain and up orders. XP like supply delivery. A player-flown C-130 offloaded at the supply point pays out like a truck. AI ground crew to unload is a nice-to-have.
- **Supply dump at the airfield:** the caller builds it, a prefab placeable only on the airfield tarmac. Drop zone marker: a build-anywhere marker (a VS-17 panel if one exists, else a helipad), buildable by anyone with the supplies.
- **CAS:** officers with long-range radios (team radios cannot call it); grid plus direction, smoke for now, laser later. Target type: troops, vehicle, structure or general area (any enemy within range). Real-world danger-close distances per weapon; inside them it asks for approval through a radio menu. Strikes until weapons or fuel run out, or cancelled by radio. Loadout: two AGM-65 racks, Mk82 on the rest, full GAU-8. 500 supplies, 5 minute cooldown per faction.
- **Optional mods:** server owners and mission makers list the mods and aircraft available and enter each aircraft's parameters. An aircraft without them does not work and a warning says which fields are missing; with no aircraft available the call-in is greyed out.
- **Editor:** both Workbench and Game Master tools; AGL and ASL both shown with tooltips; missions start from any trigger; reusable prefab templates are very important (sharing); routes drawn as a solid off-white dotted line with open-circle points.
- **Airborne:** troops board through the door or walk in; a player needs a parachute to survive the jump (without one they fall). Static line later. AI squad drops are a call-in, like the resupply drop.
- **Airfield landing capacity (2026-12-10):** every airfield has its runway length and approach (threshold, heading, glide slope, final length, obstacles). Runway length, approach and the aircraft decide how many supplies a landing flight may carry: the max landing weight comes from the autopilot's stop prediction (flare float, brakes, reverse against weight); supplies = (that weight - empty - reserve fuel - crew) / 1.25 kg, at most the max payload. Tests on Arland (1,200 m): about 37 t lands and stops at 871 m; 51.6 t and 59 t would overrun, so the autopilot goes around and calls the landing off.
- **Still open:** the parachute system (the user is waiting for its author's files), so feature 3 waits; radio types to check; aircraft weight from supplies and payload (asked 2026-12-10).

---

## Appendix A: API references (vanilla, from `H:\R3D\backup\vanilla_dumps`)

**Crew and AI**
- `BaseCompartmentSlot.SpawnCharacterInCompartment(ResourceName, inout AIGroup, ResourceName groupPrefab)`.
- `SpawnDefaultCharacterInCompartment`, `EjectOccupant(forceEject, ejectUnconsciously, out ejectedImmediately, ejectOnTheSpot)`, `SetCompartmentAccessible(bool)`.
- `SCR_BaseCompartmentManagerComponent.SpawnDefaultOccupants(array<ECompartmentType>)` (asynchronous) and `GetOnDoneSpawningDefaultOccupants()`.
- `AIControlComponent.ActivateAI/DeactivateAI`, `AIAgent.SetPermanentLOD/PreventMaxLOD`.
- `SCR_AIGroup.AddAIEntityToGroup`, `InitFactionKey`.
- `SCR_AIGroupUtilityComponent.RemoveUsableVehicle`, `SetCombatMode`.

**Supplies**
- `SCR_ResourceComponent.FindResourceComponent(IEntity)`, `GetConsumer/GetGenerator(EResourceGeneratorID, EResourceType)`.
- `SCR_ResourceConsumer.RequestAvailability/RequestConsumtion`, `SCR_ResourceGenerator.RequestGeneration`.
- `SCR_CampaignMilitaryBaseComponent.AddSupplies(int)`, `GetSupplies/GetSuppliesMax`, `GetServiceByType(SCR_EServicePointType.SUPPLY_DEPOT)`.
- Patterns: `SCR_UnloadSuppliesWaypoint`, `SCR_ResourceContainerVehicleUnloadAction`.
- Configs: `Consumer_HelicopterUnload.conf`, `Generator_HelicopterUnload.conf`.

**Bases and building**
- `SCR_GameModeCampaign.GetInstance().GetBaseManager()`: `FindClosestBase`, `GetBases`.
- `SCR_MilitaryBaseLogicComponent` (auto-registers with bases).
- `SCR_CampaignBuildingProviderComponent` (`m_iRank`, budgets, `SetPlayerCooldown`).
- `EEditableEntityBudget.CAMPAIGN / COOLDOWN / RANK_CAPTAIN(150)`.
- `SCR_EntityCatalogManagerComponent.GetFilteredEditorPrefabs(EEntityCatalogType.COMPOSITION, ...)`.

**Ranks and XP**
- `SCR_CharacterRankComponent.GetCharacterRank(IEntity)`. `SCR_ECharacterRank` runs `... LIEUTENANT, CAPTAIN, MAJOR ...`; `INVALID` is the highest value.
- `SCR_XPHandlerComponent.IsXpSystemEnabled()`, `AwardXP(playerId, SCR_EXPRewards.CUSTOM_n, ...)`.

**Requests and map**
- `SCR_FactionCommanderBaseMenuHandler` (`CanEntryBeShown/Selected`, `OnCommandIssued(faction, playerId, position, hovered, group)`), `SCR_FactionCommanderPlayerComponent` RPC pattern.
- `SCR_MapCommandCursor` (`ShowCursor`, `CanExecuteCommand`, `GetOnCommandExecuted`).
- `SCR_MapRadialUI.GetOnMenuInitInvoker()`.
- `SCR_MapMarkerManagerComponent.InsertStaticMarkerByType(DOT_CIRCLE, ...)` and `InsertDynamicMarker`.
- Cooldown pattern: `SCR_CampaignNetworkComponent.GetLastRequestTimestamp` plus `SCR_CampaignFactionManager.GetRankRequestCooldown`.

**Airfields**
- `ChimeraAIWorld.GetRoadNetworkManager()`: `GetRoadsInAABB`, `GetClosestRoad`.
- `BaseRoad.GetWidth/GetPoints`.
- `RoadType.ROADT_RUNWAY`; the type is not exposed on `BaseRoad`.

**Workbench**
- Entity hooks: `GenericEntity._WB_AfterWorldUpdate/_WB_GetAfterWorldUpdateSpecs/_WB_OnKeyChanged/_WB_GetContextMenuItems/_WB_OnContextMenu/_WB_OnCreate`.
- Drawing: `Shape.CreateLines/CreateArrow/CreateCylinder/CreateCircle` with `ShapeFlags.ONCE|NOZBUFFER`, and `DebugTextWorldSpace.Create`.
- Tools: `WorldEditorTool` (mouse and key events, `m_API`), `WorldEditorAPI.TraceWorldPos`, `BeginEntityAction/EndEntityAction`, `CreateObjectArrayVariableMember`, `SetVariableValue(src, path, key, value)`.
- Attribute params: `purpose=coords space=world anglesVar=...`.
- Vanilla templates: `SCR_ShapeBrushTool`, `MeasureTool`, `SCR_Position`, `SCR_ScenarioFrameworkSlotWaypoint`, `SCR_EditorLinkComponent`.

**Air support references**
- `SCR_AirstrikePrototype`, `SCR_BarrageEffectsModule`, `SCR_FireSupportRequestedTaskEntity`, `SCR_AIWaypointArtillerySupport`.
