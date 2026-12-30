# Control panel close-ups

One prompt per cockpit panel in Arma Reforger instead of one per switch. Using it opens a straight-on picture of the panel. Point at a working switch or dial and it lights up, with its name and position in white below it. The line at the bottom says what a click does, or why it can't be used now. A part that can't be used now lights up weaker. The panel stands alone over the cockpit view, without a window around it. Escape or **Close** leaves the panel. It also closes when the player leaves the seat or the aircraft is destroyed.

The close-up uses the actions the aircraft already has. Who may use a switch and what the server checks stay in those actions.

## Setting one up

Everything goes in the aircraft prefab's `ActionsManagerComponent`.

1. **Give each switch a context of its own, out of reach**: `Offset 0 -50 0`. It still holds the action, and no longer shows as a prompt. One action per context: the game does not keep the order of the prefab.
2. **Add one context per panel**, a few centimetres in front of the middle of it.
3. **Add an `R3D_OpenPanelAction`** to that context:

| Setting | Meaning |
|---|---|
| `m_sTitle` | Name in the prompt |
| `m_sPicture` | Picture (`.edds`), twice as wide as high; 2048 x 1024 works well |
| `m_sLitPicture` | The same picture with only the working parts, brightened, and everything else transparent |
| `m_vTrimSides`, `m_vTrimEnds` | Parts of the width (left, right) and height (top, bottom) to cut off, so that only the panel shows. The fields of the controls do not move |
| `m_aControls` | One `R3D_PanelControl` per switch or dial |
| `m_bCamera` and the other Camera settings | Show the real panel live instead of the pictures, see below |

| `R3D_PanelControl` | Meaning |
|---|---|
| `m_sCaption` | Short name shown under the part while it is pointed at |
| `m_fX`, `m_fY` | Middle of the control in the picture, 0 to 1 from the top left |
| `m_fWidth`, `m_fHeight` | Size of the field; the picture is 1536 x 768 on the screen |
| `m_fLitMargin` | How far around the field the lit picture shows (10). Larger when one dial has two fields, so that the whole dial lights up |
| `m_sContext` | The switch's own context |
| `m_eState` | What the ON or OFF (gear: UP or DOWN) after the name follows: power, APU, engine, gear, a signal or a light |
| `m_iEngine`, `m_sSignal`, `m_eLight` | Engine number, signal name or light type for `m_eState` |
| `m_bInvert` | On while the signal is off, such as a display that a signal stows |

A dial that goes both ways gets two fields next to each other, one for each action.

If the context is missing or holds more than one action, the field is left out and the log says which one. The R3D_C130 mod is the example: overhead panel, front panel and display lighting.

## Live camera

With `m_bCamera` on, the close-up shows the real panel through a second camera, so switches that move are seen moving. Nothing lights up on pointing; the name in white still appears. The pictures are then not used.

| Setting | Meaning |
|---|---|
| `m_vCameraOffset` | Camera place from the panel's context, in the aircraft's axes (right, up, forward), m |
| `m_vCameraDirection`, `m_vCameraUp` | Square to the panel, and what is up in the close-up |
| `m_fCameraFOV` | Vertical field of view, degrees; the window is 2:1 |
| `m_fCameraExposure` | Brightness of the close-up against the player's view (1). Below 1 for a panel in the sun, such as a side console |
| `m_fCameraNear` | Nothing closer to the camera than this is drawn, m (0.03). Set it past parts that can move in front of the panel, such as throttle levers and the hand on them, and short of the panel's own switches. Check the close-up over the full lever travel |

Each switch needs a bone of its own to move. Add `R3D_SwitchMotionComponent` to the aircraft: per switch the state it follows (as in `R3D_PanelControl`) and a signal that becomes 1 while it is on. In `AnimVariables` pass that signal to the anim graph, which turns the bone. The R3D_C130 mod's `C130_surfaces.agf` (nodes `Switch...`) is an example.

An anim graph takes at most 128 variables: the game crashed on spawn with 153. A smoothed switch costs two, so let on/off switches share one: give them the same motion signal and a bit each (`m_iBit`, 0 to 15), pass it as an Int variable and read it with `isbitset(SwitchBits, 3)`.

A dial that follows a level, such as a dimmer, uses `m_sLevelSignal` instead of a state: its signal then runs from 0 to 1 with the level, and `m_fLevelDefault` counts until someone turns it (0.5).

The bone must be in both the aircraft model and the panel model, and in the bone list of the anim graph (`.agr`). A bone missing from that list stays still without an error.

A gauge needle works the same way: `R3D_InstrumentSignalsComponent` turns flight values into signals, and `AnimVariables` hands them to the graph.

The close-up has no light of its own. By day the exposure follows the daylight. At night only what glows can be seen, so give the panel a lighting level.

## Trim

`R3D_TrimStepAction` moves the trim of one axis by a step, so that players without a joystick can trim from the panel. Add one action per direction, each in its own context:

| Setting | Meaning |
|---|---|
| `m_eAxis` | Elevator, Aileron or Rudder |
| `m_fStep` | Step per use as a share of the full trim (0.05). Negative goes the other way: nose down, left wing down or nose left |

Only a pilot can use it. The prompt shows the trim in percent. The trim keys and joystick switches go on working and move the same trim, and every player sees it.

## Readouts

A display on a panel is an `R3D_MFDComponent` with its own small screen model. Besides the flight fields its text can show fuel and trim: `{FUEL}` (total, lb), `{FUEL1}` and up (one tank), `{FUELKG}` and `{FUELKG1}` (kg), and `{TRIMPITCH}`, `{TRIMROLL}`, `{TRIMYAW}` (percent). The tanks count in the order of the fuel manager. The R3D_C130 overhead fuel panel is the example.

## Pages on a screen

A screen with more than one page can be switched by the crew: add an `R3D_MFDPageAction` with the slot of the screen in `m_sSlot`. `m_iPage` -1 goes to the next page, -2 to the one before, another number to that page. Every player sees the page that was chosen. The systems behind the panels are in [COCKPIT_SYSTEMS.md](COCKPIT_SYSTEMS.md).

## Panel lighting

The glowing lettering of a panel can be dimmed by the crew:

1. Put the panel model in a `RegisteringComponentSlotInfo` of the `SlotManagerComponent`. Do not also list it as an emissive surface of the light manager, or that light type switches the lettering.
2. Add a group to `R3D_PanelLampsComponent` with the slot, the colour, a rule for when it has power, and `m_sLevelSignal`, for example `PanelLighting`. `m_fRange` counts from the aircraft's origin, so it must reach the cockpit.
3. Add two `R3D_MFDBrightnessAction`, up and down, with the same name in `m_sSignal`. The server keeps the level and every player sees the same one.

The emissive map must be an RGB texture. A single-channel map stays dark.

The second camera costs frame rate, but only while a close-up is open. It draws at most 15 pictures a second. Measured in the C-130 at 3840 x 2160 on an RTX 4080, that adds about 0.6 ms to a frame of 12.9 ms (30 pictures: 1.7 ms, no limit: 3.9 ms). A lower resolution or a shorter view range did not help.

## Pictures

Take them in the game: camera square to the panel, night, aircraft power off (so no display shows old values), and two point lights beside the camera. Crop to 2:1.

The lit picture has the same size as the panel picture. Cut out the working parts in their own shape, brighten them and leave the rest transparent; a soft light edge helps with dark switches. Keep two working parts at least two margins apart, or a neighbour shows a lit edge.
