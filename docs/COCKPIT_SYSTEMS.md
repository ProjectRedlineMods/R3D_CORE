# Cockpit systems (Arma Reforger, Enfusion)

Components for the systems behind cockpit panels. Each goes on the aircraft next to `R3D_MFDComponent`, needs only the parts named here, and does nothing on an aircraft that does not list it. The server decides; displays and effects run on each player's machine. The R3D_C130 has all of them.

Two general actions serve most switches: `R3D_SignalToggleAction` (on or off) and `R3D_SignalStepAction` (a knob with named positions). Both set a vehicle signal that every player sees. How to put them on a panel close-up is in [CONTROL_PANELS.md](CONTROL_PANELS.md).

## Radio display: `R3D_RadioDisplayComponent`

Shows the radios of the crew as they are set in the game's own radio menu. `m_sSeats` lists the seats (compartment names). Text fields, s = seat and n = channel from 1:

| Field | Shows |
|---|---|
| `{COM_s_n}` | Frequency, as the radio menu writes it |
| `{COM_s_n_N}` | Name of the channel, INTERCOM, or OFF |
| `{COM_s_n_A}` | `>` on the channel the viewer talks on |

It only shows. Channels are set in the radio menu as always.

## Autopilot panel: `R3D_AutopilotPanelComponent`

Lets the crew use the aircraft's `R3D_AutopilotComponent`: it holds a heading, an altitude and the speed at which it was switched on. A heading or altitude set before it is switched on is flown to; what was not set is taken from the aircraft at that moment. `R3D_AutopilotPanelAction` has the commands ENGAGE, HEADING and ALTITUDE (with `m_fStep`), HOLD_HEADING and HOLD_ALTITUDE. Both pilot seats can use the panel. The pilot who is flying takes the aircraft back with 50% or more of stick, rudder or thrust input on one axis for 0.4 s, or by moving a throttle lever by 15% or more from where it rested; the lever counts from 0.5 s after the start. Fields: `{AP}` ON or OFF, `{APHDG}`, `{APALT}` (ft), `{APSPD}` (kt). Local signals for knobs: `APHeading`, `APAltitude`, `AutopilotOn`.

## Engine fire: `R3D_EngineFireComponent`

An engine that is hit can catch fire once its damage passes `m_fFireDamage`. The fire goes on damaging the engine and after `m_fSpreadTime` spreads to the aircraft (a `SCR_FlammableHitZone`). Per engine: its number, hit zone, the signal of its fire handle, and where the fire shows.

- Handle pulled (`R3D_SignalToggleAction`): the engine stops and cannot be started, and the fire goes out after `m_fStarveTime`.
- `R3D_ExtinguisherAction`: discharges a bottle, handle pulled only. It puts the fire out at once most times.
- An aircraft on autopilot without a player in a pilot seat does both by itself after `m_fAITime`.
- New bottles come after 30 s parked with engines and power off.

Fields: `{FIRE}`, `{FIRE_n}`, `{BOTTLES}`. Local signal for the handles: `FireTurns`, two bits per entry (bit 0 the first bottle, bit 1 the second). For scripts: `Ignite(engine)`.

## Decoy flares: `R3D_DecoyFlareComponent`

Needs `R3D_RadarWarningReceiverComponent`, which finds guided projectiles from any mod by how they fly. The mode knob is the signal `DecoyMode`: 0 standby, 1 manual, 2 semi (the display of the pilot flying asks for a release), 3 auto, 4 one pair at a time. `DecoyMaster` is the master switch; leave `m_sMasterSignal` empty for none. `R3D_DecoyAction` releases a program, or everything with `m_bJettison`.

With the knob on manual the pilot flying also releases a program with a key, left Ctrl + left mouse button by default (**Release Flares (manual mode)** in the Airplane key bindings, action `R3D_ReleaseDecoys`). Every aircraft with launchers has it, there is nothing to set up. Left Ctrl is also throttle down and the button is the trigger, so in manual mode a Ctrl + click never fires the weapon, a trigger already held stays the trigger when Ctrl comes later, and the throttle goes back to where it was if Ctrl was held for less than half a second before the click (an engaged autopilot stays on). In the other modes Ctrl and the button do what they always do. See `R3D_DecoyTrigger`.

Each release gives every guided projectile that sees the flares one chance (`m_fChance`) to follow a flare. The server then pushes it that way. Rounds with a `R3D_GuidedMissileComponent` ignore flares. Another mod can react in its own way:

    R3D_DecoyFlareComponent.GetOnDecoyed().Insert(OnDecoyed);	// (IEntity projectile, IEntity aircraft, vector flare), on the server

Each `R3D_DecoyLauncher` has a place and a speed in model space, and every release lets one flare go from each launcher, so set `m_iLoad` to the number of releases times the number of launchers. The look is `Particles/Vehicle/R3D_Decoy_Flare.ptc` with `R3D_Decoy_Smoke.emat`, the same for every aircraft; an aircraft can name its own in `m_sEffect`. About 75 flares burning at once took the frame rate from 230 to 117 in the test.

Aircraft on autopilot without a player in a pilot seat use AUTO, whatever the knob says. Flares only leave the aircraft in flight with power on. Flares are loaded again after 30 s parked with engines and power off. Fields: `{DECOYS}`, `{DECOYMODE}`, `{DECOY}`.

## Fuel dump: `R3D_FuelDumpComponent`

One entry per outlet: its switch signal, the tanks it empties (numbers in the order of the fuel manager) and its place. It works in flight (10 m above the ground, at `m_fMinSpeed`, 40 m/s, or faster) with power on and leaves `m_fReserve` in each tank. Then, and on the ground, its switch goes back off. `m_sSpray` is the effect at the outlets, empty (nothing seen) until you set it: `R3D_Fuel_Dump.ptc` is a white trail made for this speed. Field: `{DUMP}`.

## Formation lights and covert switch

Formation lights are a second `R3D_CabinLightsComponent` with a longer `m_fRange` and its own level signal. `R3D_LightInterlockComponent.m_sOffSignal` names a crew switch that holds a light type off; the lights come back when it is switched back. Using the light's own switch meanwhile changes whether it comes back. Until then every switch, panel and prompt of that light shows what the crew chose, not the dark light. The gear holds the landing and taxi lights off in the same way (`m_aSignals`).
