# Flight models: Advanced and Light (Arma Reforger)

A server chooses how demanding all R3D aircraft are to fly. **Advanced** is the default. **Light** leaves out the effects new pilots fight with:

| | Advanced | Light |
| --- | --- | --- |
| Damage and break-up past the g limit | yes | no |
| Greyout and blackout in high g (A-10, Su-25) | yes | no |
| Wind on aircraft, also on takeoff and landing | yes | none at all |
| Gusts | yes | no |
| Propeller torque (C-130J, An-12B) | yes | no |
| An unevenly loaded aircraft leans | yes | no |
| Warm air costs lift and engine power | yes | no |

Stalls, weight, fuel use, damage from hits and engine failures are the same in both. Parachutes and dropped loads still drift with the wind in Light.

Players see a line such as **Flight model: Light** when they take the controls or when the model changes. Plain Advanced is not announced, except after a change back to it.

## Settings for server owners

`R3D/FlightModel.json` in the server's profile folder. The server writes it at its first start and reads it at each game start:

```json
{
  "preset": "Light",
  "gDamage": -1,
  "gBreakup": -1,
  "gLimit": -1,
  "blackout": -1,
  "blackoutTolerance": -1,
  "blackoutTime": -1,
  "passOutShortest": -1,
  "passOutLongest": -1,
  "wind": 0.5,
  "gusts": -1,
  "propTorque": -1,
  "loadBalance": -1,
  "airTemperature": -1
}
```

This example is Light with half the wind. `preset` is `Advanced`, `Light` or empty (as the scenario says). `-1`, or a value left out, means as the preset.

| Setting | Advanced | Light | Range | Meaning |
| --- | --- | --- | --- | --- |
| `gDamage` | 1 | 0 | 0 to 2 | times the damage past the g limit |
| `gBreakup` | 1 | 0 | 0 or 1 | the airframe breaks far past the limit |
| `gLimit` | 1 | 1 | 1 to 1.5 | times the g limit, for the damage and its warning |
| `blackout` | 1 | 0 | 0 or 1 | high g takes the pilot's sight |
| `blackoutTolerance` | 0 | 0 | 0 to 4 | g more before it does |
| `blackoutTime` | 1 | 1 | 0.5 to 3 | times as long until it does |
| `passOutShortest`, `passOutLongest` | as the aircraft | as the aircraft | 0 to 20 | seconds passed out, drawn at random between the two |
| `wind` | 1 | 0 | 0 to 1 | times the steady wind on aircraft |
| `gusts` | 1 | 0 | 0 to 1 | times the gusts |
| `propTorque` | 1 | 0 | 0 to 1 | times the propellers' turning effects |
| `loadBalance` | 1 | 0 | 0 to 1 | times the lean from an uneven load |
| `airTemperature` | 1 | 0 | 0 to 1 | times the difference from standard air |

A setting changes only what an aircraft has. One without a g limit, blackout or propeller torque doesn't get it from here.

The server's log says at each start what it uses: `R3D_FlightModel: Light, adjusted (settings file), wind 0.5`.

## Game Master

**Aircraft flight model** in the game settings: **Server's setting**, **Advanced** or **Light**. It counts for every R3D aircraft, comes before the settings file and lasts until the scenario restarts. In the air, wind, gusts, torque, load balance and air temperature change over 3 seconds.

## For scenario authors

`m_sR3DFlightModel` in the mission header (`Advanced` or `Light`) sets the model of a scenario. The server's settings file and the Game Master come before it.

## For mod authors

- `R3D_FlightModel.Get(R3D_EFlightOption.WIND)` reads a value on any machine. `GetFaded` does the same with the 3 second change.
- `R3D_FlightModel.Choose(R3D_EFlightChoice.LIGHT)` and `SetOption(option, value)` change it on the server.
- The values are kept on the game mode and sent when they change, and to each player who joins.
- `R3D_AircraftOverstressComponent.GetGLimit` stays the aircraft's own limit. The stall guard and AI pilots go by it in both models.
