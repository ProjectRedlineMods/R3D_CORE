# R3D air missions (Arma Reforger, Enfusion)

An air mission is an AI-flown aircraft route placed in a world in the World Editor (or saved as a prefab template).
It spawns the aircraft and crew at the first waypoint, flies the waypoints on `R3D_AutopilotComponent`, and does
each waypoint's actions in order when it gets there.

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
| DropCargo | the cargo in the hold rolls out and is let go; first at its waypoint, it starts early enough to leave the ramp there | when it has left |
| Paradrop | green light: every passenger jumps | the stick is out (30 s cap) |
| Land | land on an airfield runway (tried twice if called off) | stopped on the runway |
| Taxi | taxi to an airfield taxi node or spot (e.g. Supply dump) | arrived |
| Takeoff | taxi to the runway's line-up spot, take off (rejected: mission ends) | climbing out |
| Engines | parked: engines off, or on again | off at once; on when they idle |
| Attack | passes on the waypoint or a target found near it, with the selected weapon group | passes flown or timed out; a flight called by radio also when no target or ammunition is left |
| Notify | message to a faction's players | at once |
| Despawn | remove aircraft and crew, end | - |

New actions: subclass `R3D_AirAction` (Begin, Update returning true when done, Stop when the flight ends
during the action, Describe, Check, WantsStraightRun).

## Starting

`GAME_START` (after the start delay) or `MANUAL`: call `R3D_AirMissionEntity.StartMission()` on the server
(returns "" or why not). With `m_bStartOnGround` it starts parked at the first waypoint, engines off, for a Takeoff action there. `GetRun()` gives the flight: aircraft, autopilot, waypoint index, `IsOver()`.
A mission removes its aircraft after the last waypoint (`m_bDespawnAtEnd`), on Despawn, or at `m_fMaxSeconds`.

### Calling in CAS as a player

Equip a backpack radio and select **Close air support** on the radio wheel or the map wheel.
The caller must be a Lieutenant or higher in a faction that has a support aircraft. A team radio
alone does not qualify. Core has no support aircraft of its own: an aircraft mod can add one, see
[Adding a support aircraft](#adding-a-support-aircraft).

1. Enter a **six-digit grid**, easting first. Both `013 022` and `013022` select the same 100 m
   square. The map wheel fills the field from the cursor. The server uses the center of the square.
2. Choose **Area**, **Troops**, **Vehicles / convoy** or **Building**. Use **Fly over to identify**
   to make a first pass without firing. The pilot searches the square on approach and leaves if
   there is no matching target. A vehicle first located in the square can be tracked as it moves
   up to 150 m from the center. For buildings, choose the square carefully. An intact building may
   have no faction, so the pilot cannot determine its occupants' intentions.
3. Select the **attack heading** and **egress heading** separately. Each is the direction of travel.
   Choose gun only or, if the aircraft has them, allow missiles against vehicles for Area and Vehicles / convoy. Choose one to
   three attack passes or repeat until recall, ammunition depletion, fuel reserve (10%) or the sortie
   limit (16 passes or two hours). Select **Request support**.
4. If warned about friendlies, review the grid and use **Approve danger close** only if you intend
   to waive the normal friendly hold. The hold is 150 m with the gun and 300 m with missiles enabled.
   The initial check includes another 150 m for moving targets. Approval expires after 20 seconds.
   Changing the request requires a new check.
5. To identify friendlies with smoke, select **Close to throw smoke**, throw a smoke grenade using
   the normal controls, then reopen the radio and request support again. The form saves the settings
   for 90 seconds. In the warning, pick the **Friendly smoke** color and select **Identify friendly smoke**.
   The server checks for a matching activated canister within 20 m of a friendly. Confirm the
   identification before approving. The pilot keeps a 50 m hold around that friendly mark even after
   approval. It covers the target and where the rounds are predicted to land, so a burst that drifts
   towards the mark stops. Smoke never designates a target.
6. Reopen the menu to see flight status and cooldown. The caller can select **Recall**, shown with the aircraft's name. If the
   caller disconnects, dies, changes sides or no longer qualifies, any player who could request the
   flight can recall it. A flight whose caller stays disconnected for two minutes returns by itself.
   The friendly CAS map marker clears on recall or departure. Closing the menu leaves a flight running.

Conflict defaults to **500 supplies** from the nearest friendly base that can pay the full cost and a
**five-minute faction cooldown** from launch. Each faction can have one radio flight active at a
time, including the return leg. A failed launch, including one where no pilot could be seated, refunds the cost and starts no
cooldown. Recall does not refund. The server ignores requests sent faster than about one per second. Scenarios without a supply economy
skip the debit. Override the defaults in the server profile's `R3D_CAS.json` with
`{"supplies": 500, "cooldownSeconds": 300}`.

### Adding a support aircraft

An aircraft mod joins the radio menu with its own files. Nothing in Core changes.

1. Make a mission prefab that inherits `R3D_AirMission_CAS.et`. Set the aircraft, its speeds, heights and
   route points, and the settings of its Attack action (a weapon group that holds only a gun, its muzzle speed and drag, missile
   group; leave the group empty for a gun-only aircraft). Keep the four waypoints and the single Attack action at
   the second. The Attack action must use the gun (`m_eWeapon` TRIGGER_HELD) with its muzzle speed in `m_fGunSpeed`: the
   server needs both to keep the rounds away from friendly smoke. Missiles are offered only when `m_sMissileGroup` is set
   and `m_iMissiles` is above 0.
2. Make a `.conf` of type `R3D_AirSupportAircraft`: aircraft prefab, display name, faction keys (empty = every
   faction), priority, crew prefab and the mission prefab. All of these except factions and priority are required.
   An incomplete entry is skipped with a warning in the log.
3. Add the config to the catalog in script:

```cs
modded class R3D_AirSupportCatalog
{
	override void CollectConfigs(notnull array<ResourceName> configs)
	{
		super.CollectConfigs(configs);
		configs.Insert("{GUID}Configs/MyMod/MyAircraft_AirSupport.conf");
	}
}
```

If several aircraft serve one faction, the highest priority is used. On a tie, the first one loaded is used.
The menu is hidden for a faction that has no aircraft. The crew takes the side of the player who asked.

### Placed radios and scripted player requests

For a placed radio or interaction point, add `R3D_RequestAirMissionAction` to its user actions and
set the action's mission name to the name of a placed `MANUAL` mission. The server checks the
requesting character's player ID and faction. Scripts with the caller's character can use
`mission.RequestMission(user)`. A server request handler that already validated the player
can pass its own server-resolved ID to `mission.StartMission(playerId)`.

Limits for player requests are set on the mission: `m_fRequestWait` (seconds between two), `m_iRequestLimit` (how often in all,
0: no limit) and `m_iRequestMinRank`. `RequestMission` checks them; `StartMission(playerId)` does not.

The flight credits its gun and store damage to that player by ID, including after a respawn.
A plain `StartMission()` or automatic flight has no requesting player. For a Scenario Framework
action, enable **Player request** only when the activating object is the requesting character.
An event that passes a radio or trigger as its object should use the user action above instead.

## Templates

- `R3D_AirMission_DropRun.et`: entity on the drop zone, heading = run direction. Entry 9 km out, run-in with
  flaps, ramp and red light, drop cargo and paradrop at the zone, close up, leave, despawn. Loads an airdrop pallet.
- `R3D_AirMission_CAS.et`: entity on the target, heading = attack direction. Entry, orbit at the IP, pass over
  the target with the Attack action, egress, despawn.

These are general starting points without an aircraft. Set the aircraft, and speeds and heights that suit
it, or use the aircraft mod's own template if it has one (in its `Prefabs/AirOps/Missions`). Missions placed
from an earlier version of these two templates, which carried speeds and attack settings, need those set again,
or the aircraft's own template instead.

Both start MANUAL. Network: everything runs on the server; the aircraft replicates as usual, the mission
entity itself sends nothing.

Scenario Framework: action **R3D_ScenarioFrameworkActionStartAirMission** starts a mission by entity name
(or a getter), so a trigger or task can call in a flight.

Test: `R3D_AirDrop_Test`, `run_airdrop_test.ps1 -Mode r3dAirMissionTest` (Conflict Arland): the drop run template
(pallet and 8 paratroopers) and a scripted land, taxi to the supply dump and takeoff mission. 19/19 passed 2026-12-16.
