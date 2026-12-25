# Control panel close-ups

One prompt per cockpit panel in Arma Reforger instead of one per switch. Using it opens a straight-on picture of the panel. Point at a working switch or dial and it lights up, with its name and position in white below it. The line at the bottom says what a click does, or why it can't be used now. A part that can't be used now lights up weaker. Escape or **Close** leaves the panel. It also closes when the player leaves the seat or the aircraft is destroyed.

The close-up uses the actions the aircraft already has. Who may use a switch and what the server checks stay in those actions.

## Setting one up

Everything goes in the aircraft prefab's `ActionsManagerComponent`.

1. **Give each switch a context of its own, out of reach**: `Offset 0 -50 0`. It still holds the action, and no longer shows as a prompt. One action per context: the game does not keep the order of the prefab.
2. **Add one context per panel**, a few centimetres in front of the middle of it.
3. **Add an `R3D_OpenPanelAction`** to that context:

| Setting | Meaning |
|---|---|
| `m_sTitle` | Name in the prompt and at the top of the close-up |
| `m_sPicture` | Picture (`.edds`), twice as wide as high; 2048 x 1024 works well |
| `m_sLitPicture` | The same picture with only the working parts, brightened, and everything else transparent |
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
| `m_fCameraLight` | Strength of two soft lights that only the close-up shows, 0 for none |

Each switch needs a bone of its own to move. Add `R3D_SwitchMotionComponent` to the aircraft: per switch the state it follows (as in `R3D_PanelControl`) and a signal that becomes 1 while it is on. In `AnimVariables` pass that signal to the anim graph, which turns the bone (`C130_surfaces.agf`, nodes `Switch...`).

The second camera costs frame rate, but only while a close-up is open. It draws at most 30 pictures a second, which keeps the cost to about 5%.

## Pictures

Take them in the game: camera square to the panel, night, aircraft power off (so no display shows old values), and two point lights beside the camera. Crop to 2:1.

The lit picture has the same size as the panel picture. Cut out the working parts in their own shape, brighten them and leave the rest transparent; a soft light edge helps with dark switches. Keep two working parts at least two margins apart, or a neighbour shows a lit edge.
