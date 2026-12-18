# R3D air missions (Arma Reforger, Enfusion)

An air mission is an AI-flown aircraft route placed in a world in the World Editor (or saved as a prefab template).
It spawns the aircraft and crew at the first waypoint, flies the waypoints on `R3D_AutopilotComponent`, and does
each waypoint's actions in order when it gets there. This is P7 of `docs/AI_FLYING_PLAN.md`; CAS (P6) builds on it.

Code: `scripts/Game/AirOps/R3D_AirMission.c` (runtime, plus the World Editor drawing under `#ifdef WORKBENCH`),
`scripts/WorkbenchGame/AirOps/R3D_AirMissionTool.c` (the tool). Templates: `Prefabs/AirOps/Missions/`
(written by `R3D_CORE_ART/AirMissions/make_templates.py`).

## Placing one

1. World Editor: tool **R3D Air Mission** (plane icon), press **New mission here**, or drop a template prefab.
2. Set **Aircraft** (a prefab with `R3D_AutopilotComponent`; crew, ramp and timings come from its air resupply
   catalog entry when it has one), **Faction**, optional **Cargo** (loaded in the hold), optional **Paratroopers**
   (a group prefab seated in the cargo seats) and the start mode.
3. With the mission selected, click the terrain to add waypoints at the end of the route.
   - Ctrl+click inserts into the nearest leg. Delete removes the waypoint nearest the mouse.
   - Shift+wheel raises or lowers the waypoint nearest the mouse.
   - All edits are undoable (Ctrl+Z).
4. Each waypoint: name, position (relative to the mission entity, so moving or rotating the entity moves the whole
   route), altitude AGL or ASL, speed on the leg into it, and a list of actions.

## In the viewport

- Each waypoint: a sphere at its altitude, a stalk and a disc on the ground, and a label with its altitude,
  speed, time from the start (T+m:ss, straight legs) and its actions.
- Legs are green, red when they fail a check. The problems are listed above the first waypoint.
- Right-click the mission (context menu): **check route** (prints the problems), **preview flight** (a ghost
  aircraft flies the route at 4x), **print waypoint ETAs**. The tool has the same buttons.

## Checks

Terrain clearance along each leg (least `m_fMinClearance`, default 60 m; legs to or from a point on the ground
are skipped), climb and descent gradient, whether each turn fits its legs at the leg speed and `m_fBankDeg`, a
straight run-in of 2 km before Drop cargo and Paradrop, runways named in Land and Takeoff exist in this world,
and the leg into Land is within 60 degrees of the runway heading.

## Actions

| Action | Does | Done when |
|---|---|---|
| SetSpeed | speed for the following legs | at once |
| SetFlaps | flap lever 0..1 | at once |
| SetRamp | ramp to the open/closed state (or a named state) | ramp time passed |
| Orbit | circle the waypoint (radius 0: twice the turn radius) | seconds passed |
| Wait | hold heading and altitude | seconds passed |
| JumpLight | jump light OFF / RED / GREEN | at once |
| DropCargo | release the cargo in the hold | at once |
| Paradrop | green light: every passenger jumps | the stick is out (30 s cap) |
| Land | land on an airfield runway (tried twice if called off) | stopped on the runway |
| Taxi | taxi to an airfield taxi node or spot (e.g. Supply dump) | arrived |
| Takeoff | taxi to the runway's line-up spot, take off (rejected: mission ends) | climbing out |
| Notify | message to a faction's players | at once |
| Despawn | remove aircraft and crew, end | - |

New actions: subclass `R3D_AirAction` (Begin, Update returning true when done, Describe, Check,
WantsStraightRun). P6 adds the attack action here.

## Starting

`GAME_START` (after the start delay) or `MANUAL`: call `R3D_AirMissionEntity.StartMission()` on the server
(returns "" or why not). `GetRun()` gives the flight: aircraft, autopilot, waypoint index, `IsOver()`.
A mission removes its aircraft after the last waypoint (`m_bDespawnAtEnd`), on Despawn, or at `m_fMaxSeconds`.

### Calling in CAS as a player

For a placed radio or interaction point, add `R3D_RequestAirMissionAction` to its user actions and
set the action's mission name to the name of a placed `MANUAL` mission. The server checks the
requesting character's player ID and faction. Scripts with the caller's character can use
`mission.RequestMission(user)`. A server request handler that already validated the player
can pass its own server-resolved ID to `mission.StartMission(playerId)`.

The flight credits its gun and store damage to that player by ID, including after a respawn.
A plain `StartMission()` or automatic flight has no requesting player. For a Scenario Framework
action, enable **Player request** only when the activating object is the requesting character.
An event that passes a radio or trigger as its object should use the user action above instead.

## Templates

- `R3D_AirMission_DropRun.et`: entity on the drop zone, heading = run direction. Entry 9 km out, run-in with
  flaps, ramp and red light, drop cargo and paradrop at the zone, close up, leave, despawn. Loads an airdrop pallet.
- `R3D_AirMission_CAS.et`: entity on the target, heading = attack direction. Entry, orbit at the IP, pass over
  the target with the Attack action, egress, despawn. Set the aircraft (A-10 / Su-25).

Both start MANUAL. Network: everything runs on the server; the aircraft replicates as usual, the mission
entity itself sends nothing.

Scenario Framework: action **R3D_ScenarioFrameworkActionStartAirMission** starts a mission by entity name
(or a getter), so a trigger or task can call in a flight.

Test: `R3D_AirDrop_Test`, `run_airdrop_test.ps1 -Mode r3dAirMissionTest` (Conflict Arland): the drop run template
(pallet and 8 paratroopers) and a scripted land, taxi to the supply dump and takeoff mission. 19/19 passed 2026-12-16.
