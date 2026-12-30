# Radar and radar warning (Arma Reforger, Enfusion)

A radar searches for aircraft, can track one and lock on to it. An aircraft with a warning receiver tells its pilot that this
is happening. The server decides everything. Contacts and locks stay on the server: a player's game only gets what the receiver
of the aircraft that player flies would know, and nobody else aboard gets it. Whether a radar station is on is known to every machine. Code: `scripts/Game/Vehicles/Sensors/`, display: `scripts/Game/Cockpit/R3D_RadarWarningDisplayComponent.c`.

## For other mod authors: warn R3D aircraft of your system

On the server, once a second or so for as long as it lasts:

```
R3D_RadarWarning.Report(aircraft, launcher, R3D_ERadarWarning.LOCK);
```

| Level | Number | Meaning |
|---|---|---|
| `SEARCH` | 1 | your radar sweeps over the aircraft |
| `TRACK` | 2 | it follows the aircraft |
| `LOCK` | 3 | it has locked on |
| `INCOMING` | 4 | a guided projectile is on its way |

- `aircraft`: the entity or any part of it. `launcher`: your radar, launcher or projectile. Its place gives the direction.
- Optional: `strength` 0 to 1 (1: close; below 0: worked out from the distance), and `seconds` a call holds (3; from 0.5 to 30).
- The warning ends by itself when the calls stop, or at once when the launcher entity is deleted. Any aircraft without a
  receiver, destroyed, or with its power off, ignores it
  and the call returns false, so you need no check of your own.

Without making your mod depend on R3D_CORE, by name:

```
typename warning = "R3D_RadarWarning".ToType();	// null when R3D_CORE is not loaded
if (warning)
{
	Managed api = Managed.Cast(warning.Spawn());
	bool taken;
	GetGame().GetScriptModule().Call(api, "Report", false, taken, aircraft, launcher, 3, -1.0, 3.0);
}
```

Mods built on Radar Development Framework should need no change: while a player flies the aircraft, their
warnings are read through its own published call. This was checked against a stand-in with the same call, not with the mod itself.

## Systems that report nothing

The receiver also looks for guided projectiles in flight: one that steers and closes in on the aircraft gives
`INCOMING`. This runs while a player flies the aircraft, and only sees projectiles that fly on the game's `MissileMoveComponent`.
It goes by how the projectile moves, over a few looks, so it can miss one or be late. The server cannot see what guides it, so heat
seekers count too. It cannot see a lock before the launch, because the game does not tell other mods about one.

Server settings, all optional, in `$profile:R3D/Radar.json`:

```
{ "incomingWarning": true, "incomingRange": 3000 }
```

`incomingWarning` false switches this warning off for the whole server; flares go on working. `incomingRange` is in metres, at most 6000.

## Ground radar

`Prefabs/Structures/R3D/Radar/R3D_GroundRadar_US.et` and `_USSR.et`. Off when placed. Switch it on at the radar (held action),
in Game Master with the check box **Radar on** in its properties, by script with `SetOn(true)`, or set **Starts On**.

Any entity can carry `R3D_RadarComponent`. Main settings: range for a target of size 1, search area, seconds between scans,
lowest height above the ground it can find, and seconds of tracking until it locks (0: it only searches). It needs a faction to tell
friend from enemy: a radar of no faction tracks aircraft of any faction, and an aircraft of no faction (nobody aboard) is never tracked.

For your own launcher, on the server: `GetContacts()`, `GetTracked()`, `GetLocked()`, `GetOnScan()`.

What it can find: entities with `R3D_RadarTargetComponent` (size seen from the side, above and front), and every helicopter of the base game.

## Aircraft

Add to the aircraft prefab:

1. `R3D_RadarTargetComponent`, so that radars find it.
2. `R3D_RadarWarningReceiverComponent`: sounds. The tones in `Sounds/Vehicles/_SharedData/Warnings/R3D_RadarWarning.acp` can be used;
   add the file to the vehicle's sound component. It works with the aircraft's electrical power (`ADM_AirplaneControllerComponent`);
   for an aircraft without that component clear **Needs Power**.
3. `R3D_RadarWarningDisplayComponent`: the cockpit display. It needs a thin face just over the instrument (material
   `Assets/Cockpit/R3D_RadarWarningFace.emat`, UV 0 to 1 over the face, vertices in the aircraft's model space) and how to draw it:
   `R3D_RadarScopeFace` for a round scope, `R3D_RadarLampFace` for a panel of lamps.
   Instead of a face it can draw on a page of an `R3D_MFDComponent` screen: leave the mesh empty, list the screen slots in `m_sScreens`, and put a
   512 x 512 `CanvasWidget` named `WarningScope` in the screen's layout, listed in `m_sShow` of one page. The R3D_C130 does this.

On the scope, S is a search radar, T one that tracks, T in a flashing box a lock, and M in a flashing circle a guided projectile. The stronger the source,
the nearer the middle.

For anything else, the signals `RadarWarning` (level), `RadarWarningSide` (degrees from the nose, right positive) and
`RadarWarningStrength` follow the most urgent source on the pilot's machine, and `GetSigns()` lists the eight most urgent.

## Radar carried by an aircraft

`R3D_AirRadarComponent` is the same radar for an aircraft: it finds other aircraft ahead, and their warning receivers hear it. The
server decides what it finds. Core has no aircraft with one; each aircraft's own mod adds it with its own values.

1. `R3D_AirRadarComponent`: range for a target of size 1, search area to each side and up and down, seconds between scans. It works
   with electrical power only. **Level** keeps the search area on the horizon in a bank. **Look Down** is the part of its range left
   for a target with ground behind it. Lock Time 0 makes it search only; above 0 the crew can track and lock one contact.
2. `R3D_AirRadarAction`, one in each action context: on and off, next target, drop target.
   With `m_sSlot` set, the switch works only while that screen shows one of the pages in `m_sPage`.
3. `R3D_AirRadarScreenComponent`: draws on a page of `R3D_MFDComponent` screens. Put a square `CanvasWidget` named `RadarScope`,
   not visible, in the screen's layout and list it in `m_sShow` of the radar page. Text fields for the page: `{RADARMODE}`,
   `{RADARCOUNT}`, `{RADARRAIN}` mm an hour, and for the tracked contact `{RADARTGTBRG}`, `{RADARTGTRNG}` nautical miles, `{RADARTGTALT}` ft, `{RADARTGTSPD}` kt.

4. Ranges: list them in nautical miles in `m_sRanges` of the page (`"5 10 20"`) and add `R3D_MFDRangeAction` for longer (`m_iStep` 1) and
   shorter (-1), with the slot of the screen. Every screen keeps its own range for each page, the same for every player who looks at it.
   Pages with the same `m_sRangeKey` share theirs.

The page named in `m_sWeatherPage` (`WEATHER`) shows rain instead of aircraft: black, green, yellow, red, magenta by its strength, and blue
where heavy rain hides what is behind it. The game has one amount of rain for the whole map: it sets how strong the returns are and how much
they cover, and nothing shows in dry weather. Where they lie comes from a pattern over the world that drifts with the wind
(`R3D_RainPicture`), the same on every machine, so it does not match what falls on the aircraft at that place.

## Moving map

`R3D_MapScreenComponent` shows the game's own map on a page, north up, with the aircraft in the middle. In the screen's layout it needs a
`FrameWidget` named `MapHolder` and over it a square `CanvasWidget` (`m_sCanvas`) with the same middle, both not visible and listed in `m_sShow`
of the page. The game has one map with one part of it in view: give the map pages of all screens the same `m_sRangeKey`. While
the player has the normal map open, the page shows NO MAP. Only players inside the aircraft see the map. A plain
`ImageWidget` named `MapWash` over the map, listed in `m_sShow` too, takes strength out of its colours by `m_fWash`. For another picture on the same kind of screen, extend `R3D_ScopeScreenComponent`.

On the radar page: a square is a contact, a ring one that answered as a friend (**Asks Friends**), the line shows where it flies, a diamond
is the tracked one, filled when locked.

Only the machines of the players in its pilot seats get the contacts, so both pilots see the same picture: at most 16, 8 bytes each, after
a scan that changed something, and the tracked one twice a second. Everything goes again every 12 s, for a machine that missed it. The places are rounded to 32 m, heights to 25 m.

By script on the server: `SetOn()`, `ChooseNext()`, `DropChosen()`, `GetContacts()`, `GetTracked()`, `GetLocked()`.
