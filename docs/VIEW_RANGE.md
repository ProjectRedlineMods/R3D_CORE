# Vehicle view range (Arma Reforger)

Core shows vehicles from further away than the normal game, which stops sending them to players at about 1.2 km. It is on by default for every vehicle built on the base game's `Vehicle_Base`.

R3D aircraft already had a range of their own: `m_fStreamRange` on `R3D_NwkPlaneMovementComponent`, 3000 m. The settings below do not change it, and aircraft do not count towards `maxPerPlayer`. People in them follow the settings.

## Settings for server owners

`R3D/ViewRange.json` in the server's profile folder. The server writes it at its first start and reads it at each game start:

```json
{
  "vehicles": 3000,
  "maxPerPlayer": 150
}
```

| Setting | Default | Meaning |
| --- | --- | --- |
| `vehicles` | 3000 | metres, 0 to 10000. Vehicles, and the people in them, are sent to a player from this far out. 0: normal game |
| `maxPerPlayer` | 150 | most vehicles and people in vehicles kept for one player |

For better performance lower `vehicles` first (for example 2000), then `maxPerPlayer`. A value left out of the file keeps its default.

How far a player sees is also limited by the player's own view distance and by `serverMaxViewDistance` in the server's config. Host guides give 1600 m as its default, so set it to at least the vehicle range.

## Cost, measured on a local server with one player

About 2 kB/s for each moving vehicle. With 40 moving vehicles in view past 1.4 km the frame rate went from about 235 to between 115 and 150. Not measured: a full server, consoles.

## For mod authors

- `Prefabs/Vehicles/Core/Vehicle_Base.et` sets `PixelSizeScale` to 10, so that small, distant vehicles are drawn. The settings file does not change this. Another mod that changes the same value conflicts with it.
- `R3D_VehicleViewRange.SetRange(metres)` on the server changes the range during a game.
- People on foot are not included: the game does not draw them past about 1 km.
