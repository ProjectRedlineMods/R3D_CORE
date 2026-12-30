# Controls popup (Arma Reforger)

The first time a player takes the controls of an aircraft, a small panel at the right edge of the screen lists the basic controls with the keys the player has set. It fades out after 20 seconds. It takes no keys and no mouse, so the player can fly meanwhile. The takeoff weight display uses the same place and waits until the popup is gone.

- **Once per aircraft and server start.** The server remembers in memory who has seen which aircraft. A player who reconnects doesn't get it again; after a server restart or a new scenario everybody does once.
- **Only at the controls.** Passengers don't get it. A co-pilot gets it on taking the controls. It fades out early when the player gives them up.
- **The player's own bindings.** Keyboard and mouse, gamepad or joystick, whichever is in use, and it changes with the device. A control that isn't set on the joystick shows its keyboard key. One without any binding shows **Not set**.

## Adding it to an aircraft

The aircraft needs the Core airplane controls (`ADM_AirplaneInput`, already in the base prefabs). Add an `R3D_ControlsHintComponent` to its prefab:

| Setting | Meaning |
|---|---|
| `m_sTitle` | Name of the aircraft, the heading of the popup. Without it there is no popup. Aircraft with the same name count as one |
| `m_bTrim`, `m_bFlaps`, `m_bGear`, `m_bWheelBrakes` | List these controls (on) |
| `m_bAirBrake`, `m_bWeapons`, `m_bEject` | List these controls (off) |
| `m_aExtraRows` | Rows of your own, below the others |

Throttle, nose, roll and rudder are always listed, and the flare key in every aircraft with decoy flare launchers. The nose trim row shows left Alt and the mouse wheel, the roll trim row the trim modifier with the stick keys. Either shows the trim keys themselves once the player has set both directions.

| `R3D_ControlsHintRow` | Meaning |
|---|---|
| `m_sLabel` | Name on the left |
| `m_aKeys` | One `R3D_ControlsHintKey` per binding: `m_sAction` is the input action, `m_sPreset` its `m_sPreset` in `Configs/System/keyBindingMenu.conf`, without `gamepad:` or `joystick:` |
| `m_sMouseAxis` | A mouse movement that does the same, such as `mouse:x_rel` |

## For mods that seat players themselves

A player who arrives in an aircraft they were already flying, for example from another server, doesn't need the popup. Call this on the server before the player is in the seat, or in the same second:

```c
R3D_ControlsHintMemory.MarkSeen(playerId, aircraft);
```
