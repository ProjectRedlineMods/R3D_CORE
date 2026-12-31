# Building an airplane on R3D_CORE (Arma Reforger)

Core holds the systems every airplane shares: flight model, engines, autopilot, air operations, sound and instrument
code, parachutes, base prefabs. Everything that belongs to one aircraft (wings, weights, speeds, curves, seats, sounds,
texts, art) stays in that aircraft's own mod. An aircraft mod adds to Core and does not replace its files. Where the game
shares one file between mods (entity catalogs, the editor's lists, the input config), add entries of your own with new ids and leave
the rest alone: the game merges them, so several aircraft mods load side by side.

Model, colliders and tuning are described in the [wiki](https://github.com/ProjectRedlineMods/R3D_CORE/wiki). This page
covers what to derive from, what to set, and how to join in with the shared systems.

## 1. Start from a base prefab

| Base (`Prefabs/Vehicles/Core/`) | For | Adds |
|---|---|---|
| `R3D_Airplane_Base.et` | any airplane | flight model, inputs, controller, movement sync, autopilot, weight, overstress, exhaust heat |
| `R3D_Airplane_Combat_Base.et` | airplanes with weapons | weapon manager, rack sync, ejection seats, gun recoil, jet engine sound |
| `R3D_Airplane_Transport_Base.et` | cargo airplanes | cargo hold, unloading, drops, terrain warning, touchdown effects, ditching, propeller blur and sound |

Lists in the bases (wings, needles, propellers, exits) are empty on purpose: a child prefab's list is added to its
base's, so an entry in the base could not be taken out again.

To change a component of the base, repeat it with **the same id**. This is the smallest airplane that loads (two wing
halves and an engine; it has no model yet, so it cannot fly):

```
Vehicle : "{87ED4395C8467417}Prefabs/Vehicles/Core/R3D_Airplane_Base.et" {
 components {
  ADM_FixedWingSimulation "{5E0229CE461A580D}" {
   m_Wings {
    ADM_Wing "{6A10C0DE00000001}" {
     m_vRootPosition 0.6 0 0
     m_Sections {
      ADM_WingSection "{6A10C0DE00000002}" {
       m_Span 5
       m_Chord 1.6
      }
     }
    }
    ADM_Wing "{6A10C0DE00000003}" {
     m_vRootPosition -0.6 0 0
     m_Sections {
      ADM_WingSection "{6A10C0DE00000004}" {
       m_Span -5
       m_Chord 1.6
      }
     }
    }
   }
  }
  ADM_EngineComponent "{6A10C0DE00000010}" {
   m_EngIndex 1
   m_vThrustInfo PointInfo "{6A10C0DE00000011}" {
    Offset 0 0 2
    Angles 0 180 0
   }
   m_fMaxThrust 3000
   m_fMinRPM 700
   m_fMaxRPM 2700
  }
  RigidBody "{51DAA09FECF52BBF}" {
   Mass 1100
  }
 }
}
```

Use ids of your own for everything you add.

## 2. What every airplane must set itself

| Component | Set |
|---|---|
| `RigidBody` | empty mass and centre of mass; `InertiaOverride` in `VehicleWheeledSimulation` for a large aircraft |
| `ADM_FixedWingSimulation` | wings, control surfaces, landing gear, drag areas |
| `ADM_EngineComponent`, one per engine | `m_EngIndex` 1, 2, 3 ..., thrust, `m_fMinRPM` and `m_fMaxRPM` (both above 0: propeller sound needs them), spool times, fuel burn, hit zone. `m_vThrustInfo` points where the exhaust goes: `Angles 0 180 0` pushes forward |
| `R3D_AutopilotComponent` | its speeds, bank and descent limits, landing profile. The defaults are only a starting point |
| `R3D_AircraftMassComponent` | `m_fMaxPayload` |
| `R3D_NwkPlaneMovementComponent` | `m_fMaxOwnerSpeed`: the fastest it can really go plus a margin, m/s (default 500). The server refuses faster movement from a player's machine |

### From loading to flying

The example above only loads. Before somebody can fly it, it also needs these. Most of them fail without a message.

1. **A body.** A model with colliders, `VehicleWheeledSimulation` with its wheels, and the landing gear in `m_Gear` of the flight model.
2. **Lift and drag curves** on every wing section (`m_vLiftCurve`, `m_vDragCurve`). Each point is two numbers from 0 to 1: across, 0 is an
   angle of attack of -90 degrees and 1 is +90. Up, the lift curve goes from -5 to 5 (0.5 is no lift) and the drag curve from
   -2 to 2 (0.502 is a drag coefficient of 0.008). Enter the values of the airfoil: the loss at the wing tips is worked out from the span.
   Copy the curves of an existing aircraft first and change them later. A section without curves does not carry the aircraft.
3. **Control surfaces** in the sections: `m_Type` (Elevator, Aileron, Rudder, Flap), `m_fChordPercent` (its share of the chord, 0 has no effect), limits, rate, and `m_sSignal` for the animation. The
   stick pushed forward is positive, so nose up is the elevator's negative side. `m_bInvertInput` turns one of the two ailerons round.
4. **Engine power.** Thrust alone is enough for a jet; `m_fThrustMachLapse` and `m_fThrustDensityExp` take some away with speed and height. A propeller aircraft
   sets `m_fShaftPower`, `m_fPropEfficiency` and `m_fPropDiameter`, and on the wing sections behind the propeller `m_iSlipstreamEngine` and `m_fSlipstreamShare`.
   Propellers can also turn the aircraft, off by default. On each `ADM_EngineComponent` set `m_ePropRotation` (seen from
   behind), `m_fPropTorqueShare` (torque left after the wing has straightened the slipstream, about 0.7) and
   `m_fPropSolidity` (blade area / disc area; the nose-up pull to one side). It needs `m_fShaftPower`, `m_fPropDiameter` and
   the propeller's own speed in `m_fMaxRPM`. On the fin's wing section set `m_fSwirlShare` (0.07 to 0.1; needs `m_bSectionAoA`).
   All clockwise propellers swing the nose left at high power, low speed and nose up; counter-clockwise ones right.
   Set `m_fRudderTrimRate` (0.06) on `R3D_AutopilotComponent` so the autopilot and AI pilots learn the rudder that holds it.
   One place on the server scales all of it for every aircraft, or switches it off: `ADM_FixedWingSimulation.SetPropTurnScale` (0 off, 1 as set).
   Turn the propeller bones the same way in the animation graph (a negative Amount reverses them).
5. **A pilot seat on the aircraft entity itself.** The stick works only for a player whose seat is a piloting one in the compartment manager of the aircraft,
   not of a part in a slot.
6. **Switches.** `R3D_ToggleAircraftPower`, `R3D_ToggleAircraftAPU` and `R3D_ToggleAircraftEngineAction` (`idx` is one engine, -1 all of
   them). An engine start waits for the APU by default. An aircraft without one sets `m_eStartNeeds` to `BATTERY` or `NOTHING`.
7. **Fuel tanks** with fuel, if the engines burn any, and a hit zone for each engine that can be damaged.
8. **Who is crew.** `m_aCrewSeats` in the controller names the seats besides the pilots'. While it is empty, everyone in a seat may use the crew's
   controls, so an aircraft with passengers must fill it in.
   `m_vCabinMin` and `m_vCabinMax` are the space people can stand in: they count as crew there, and as inside when the aircraft sinks.

### Keys, mouse and the stall warning

Keys push the stick over gradually and it eases back when they are let go (`R3D_VirtualStick`). A gamepad or a joystick is followed as it is. The mouse moves the stick only with the game's own setting for mouse control in aircraft; it then stays where it was put, a small mark shows where, and a key on that axis takes over.

Add `R3D_StallWarningComponent` to the aircraft. Its values belong to the aircraft:

| Value | Meaning |
|---|---|
| `m_fShakeMargin`, `m_fShake` | The cockpit shakes with this many degrees left before the stall, and how strongly |
| `m_fToneMargin`, `m_sToneSound`, `m_fToneRepeat` | The beep. `Sounds/Vehicles/_SharedData/Warnings/R3D_RadarWarning.acp` must be in the aircraft's sound component |
| `m_fGuardMargin` | With keys or the mouse the stick stops this many degrees before the stall. It also stops at 95 % of `m_fGLimit` of `R3D_AircraftOverstressComponent` |
| `m_fGuardReach` | About how far back the stick gets there in cruise (0.6 A-10, 0.8 Su-25, 0.3 transports). The guard learns the rest in flight |

Players switch the guard off on the Gameplay page of the game's settings. Without the component there is no warning and no guard. Keep `m_fToneMargin` below `m_fGuardMargin`, or it beeps through every hard turn.

### Spoken warnings

`R3D_VoiceWarningComponent` says "Pull up", "Stall" and "Fire" to the player aboard, one at a time and only with electrical power. It takes them from `R3D_TerrainAwarenessComponent`, `R3D_StallWarningComponent` and `R3D_EngineFireComponent`. "Altitude", for the terrain caution before "Pull up", is said when the aircraft sets `m_sAltitude`. Without an engine fire component, "Fire" is said when a hit zone of the airframe burns. `Sounds/Vehicles/_SharedData/Warnings/R3D_VoiceWarning.acp` must be in the aircraft's sound component. An aircraft that flies low on purpose sets `m_bAutoFlyUp 0` in its terrain component and gets the warning without the automatic fly-up.

The three voice clips are generated with [Piper](https://github.com/OHF-Voice/piper1-gpl) and its `en_US-ljspeech-high` voice, whose training recordings (LJ Speech) are in the public domain.

### Vapour in hard turns

`R3D_CondensationComponent` shows vapour over the wings and trails off the wingtips when the main wing lifts hard, more of it in rain, fog and cloud. Each player's machine works it out from its own copy of the flight, so nothing is sent. List the places in `m_aSources`: usually `R3D_Vapour_Wing.ptc` over each wing and `R3D_Vapour_Tip.ptc` at each tip (both in `Particles/Vehicle/`), each with its position in model space, the wing's tilt (`m_fRoll`) and the lift pressure in kPa where the vapour starts (`m_fStart`) and is strongest (`m_fFull`). `-r3dDamp 1` on the command line makes the air fully damp for a test.

### Blackout in hard turns

`R3D_PilotGComponent` dims the sight of the player aboard from the edges inwards as the load factor rises. When all sight is gone the pilot passes out: the screen is dark and stick and pedals go back to the trimmed position, until the pilot comes round after a time drawn anew each time. The numbers behind it are in `R3D_PilotGModel`. It runs on that player's own machine, nothing is sent, and AI pilots are not affected. Its values belong to the aircraft:

| Value | What it does |
|---|---|
| `m_fProtection` | g added to every limit: 0 for a relaxed person sitting upright, up to 1 for an anti-G suit, 3 to 4 for a trained pilot |
| `m_fEarlier` | Sight starts to fade this many g sooner; the g that takes all of it stays the same |
| `m_fSlower` | Times as long until sight is gone |
| `m_fOutShortest`, `m_fOutLongest` | Seconds passed out, 8 and 12 by default |

## 3. Join the shared systems

Each is a modded class in your mod that calls `super`, so the lists of several mods add up.

| To | Mod | Add |
|---|---|---|
| fly supplies and drops | `R3D_AirResupplyCatalog.CollectConfigs` | a config of class `R3D_AirResupplyAircraft` |
| take air support requests | `R3D_AirSupportCatalog.CollectConfigs` | a config of class `R3D_AirSupportAircraft` |
| add airfields for your map | `R3D_Airfields.CollectConfigs` | a config of class `R3D_AirfieldData`, see [AIRFIELDS.md](AIRFIELDS.md) |
| let players build a resupply radio for your faction | `R3D_AirResupplyBuildables.CollectPrefabs` | the station's composition, made from one of Core's |
| choose your faction's parachutes | `R3D_ParachuteCatalog.CollectConfigs` | a config of class `R3D_ParachuteSet`, see [PARACHUTES.md](PARACHUTES.md) |
| give a faction of your own air drops | `R3D_AirDropCatalog.Collect` | `new R3D_AirDropFaction("KEY", squad prefab, pallet prefab)` |
| avoid the hitch when it first appears | `R3D_Preload.CollectPrefabs` | the aircraft's prefab, not each paint |

In the `R3D_AirResupplyAircraft` config, switch off what the aircraft does not do: `m_bLandsSupplies`,
`m_bDropsSupplies`, `m_bDropsTroops` (all on by default). An aircraft is only picked for a drop when it can do it. Troops need
an exit for personnel in `R3D_ParatroopDropComponent` that is not behind a door (the AI crew only works the ramp). Supplies need
`R3D_AircraftCargoComponent`, an `R3D_LoadableCargoSlot`, and an exit for cargo with `m_vCargoOffset` set. A pallet needs an
`RplComponent` and a physics body that can fall, and must fit the payload left: derive yours from Core's
`R3D_SupplyPallet_Airdrop.et`.

## 4. Sound and instruments

- `R3D_JetEngineAudioComponent` and `R3D_PropellerAudioComponent` set the signals your sound project (`.acp`) reads. They
  hold no sounds. Give the jet one its `m_sPrefix`, and the propeller one an entry in `m_aProps` for each propeller.
  - Jet, signals on the aircraft. With your prefix in front: `ExtOn`, `IntOn` and `AirOn` (1 while the outside, cockpit and
    airflow sounds play), `StartTrigger` and `StopTrigger`. Without it: `StartupGain` and `ShutdownGain`, each also with
    `Front`, `Back` or `Cockpit` before `Gain`, `WindCockpitGain`, `TurbulenceCockpitGain`, `AvionicsCockpitGain`, and
    the gains and pitches of the loops named in the component's comments.
  - Propeller: the entity in each `m_aProps` slot needs a `SignalsManagerComponent` and a `SoundComponent` with the sound project.
    It gets `PropRPM` (about 1 at idle speed, then a little less with load), `AircraftIsEngineOn`, `PropLoad`, `climbRate` (the load times `m_fLoadToGraph`, 15 at full load, for sound graphs built for helicopters),
    `UnderPlayerControl` and `Speed`.
- `R3D_InstrumentSignalsComponent` moves the needles. Simple dials are entries in `m_aNeedles`: a value of the flight data
  (`IAS`, `ALT`, `VS`, `HDG`, `RPM1` ...) or `signal:<name>`, and the signal it sets, with scale and limits. For readings
  of your own, derive from it, override `UpdateNeedles` and call `super`.
- `R3D_CabinLightsComponent` gives the cockpit or cabin real lights on a brightness knob. Each group has a colour, a list of
  lights and a signal such as `FloodLighting`, which two `R3D_MFDBrightnessAction` (up and down) step. Give the actions the
  group's `m_fDefault`, for example 0 for lights that start off. Use a few small lights with shadows and a reach that ends
  inside the cabin: one strong light without shadows washes the cockpit out and shines through the hull.
- Gauges that glow as part of the aircraft's own model: `R3D_MaterialDimmerComponent`. One group per knob with a level signal and, per material, darker copies from dark to bright (the A-10A has five steps for `FlightInstruments`). Dark without power. Paint variants set in the prefab's `Materials` are kept. A separate glowing model in a slot is better served by `R3D_PanelLampsComponent`, which has no steps.
- A component of your own that must run on every player's machine (what players see and hear needs no network messages) derives from `R3D_AircraftFrameComponent`. A plain
  `ScriptComponent` gets no frames where the aircraft belongs to someone else.

## 5. Player actions and the server

Check who may do something with `R3D_CrewAccess.WhyNot(aircraft, user, role)`, both where the action is shown and again
on the server before it happens. Never trust a value sent by a player's machine. Send a reliable call when something
changes, not every tick; the server passes the state on in replicated properties.

### Getting in and out by a ladder

For an aircraft whose pilot climbs a ladder of its own, use these on the seat in place of the game's actions:
`R3D_LadderGetInAction` (CompartmentAction), `R3D_LadderGetOutAction` (GetOutAction) and `R3D_LadderJumpOutAction` (JumpOutAction).

- Give the seat's door `GetInTeleport 0` and `GetOutTeleport 0`, the climb as its get-in and get-out animation, and put its entry point on the ground
  at the spot where the climb starts and ends.
- Set `AlwaysActive 1` on the aircraft's VehicleAnimationComponent. Without it the canopy and the ladder stop half way once the last person has left.
- The climb needs an aircraft that stands still, upright, not on fire and at its normal height. Otherwise the pilot takes the quick way without a climb.
- Something solid at the foot of the ladder keeps the pilot from getting in. On the way out it sets them down beside it.
- A canopy left open stays open after the next climb in (the game puts the door back as it was). Give the door `R3D_OpenCanopyAction` (OpenDoorAction) and `R3D_CloseCanopyAction` (CloseDoorAction), so the pilot can move it from the seat and others from outside. The ladder moves with it, so opening needs a standing aircraft.
- Jumping out always takes the quick way. Nobody can eject while still on the ladder, or climb out of a seat that is ejecting.

## 6. Texts

Action texts are keys (`#R3D-UI_...`) in `Language/R3DCORE_localization.st`, with the English in
`R3DCORE_localization.en_us.conf`. The other languages hold the same English until someone translates them:
after changing the English file, bring the others up to date (Workbench, String Editor, or copy it). Your mod has a table of its own for its own texts. A ramp state's `Name` is what scripts and
missions call it and must stay as it is; `DisplayName` is what players read. Messages the server writes for air operations are
English only for now.

## 7. The large classes

A few classes are a chain of files, one layer each. The last has the name prefabs and mods use; mod that one.

| Class | Layers, lowest first |
|---|---|
| `R3D_AutopilotComponent` | `R3D_AutopilotState`, `Aim`, `Route`, `Takeoff`, `Taxi`, `Landing` |
| `ZEL_ParachuteComponent` | `R3D_ParachuteState`, `Cloth`, `Boarding`, `Landing` |
| `R3D_AirAction_Attack` | `R3D_AirAttackState`, `Targets`, `Release` |

An empty method in a `State` file is filled in by a layer above it.
`ADM_FixedWingSimulation.Simulate` calls one method for each part of a step (slipstream, wing sections, fuselage, gear); what
they hand on to each other is in `R3D_FlightStep`.

## 8. Check it

1. The scripts compile and the prefab loads with no errors in the log.
2. On the ground: power, engines, taxi, steering, brakes.
3. Take off, fly level hands off, turn, land.
4. A dedicated server with two players: one flies, one rides, then they swap. Look at gear, flaps, sounds and needles from
   both seats.
5. Let the autopilot fly a mission with it (see [AIR_MISSIONS.md](AIR_MISSIONS.md)).

Related: [AIR_MISSIONS.md](AIR_MISSIONS.md), [AIR_DROP_REQUESTS.md](AIR_DROP_REQUESTS.md),
[EJECTION_SEATS.md](EJECTION_SEATS.md), [PARACHUTES.md](PARACHUTES.md), [JOYSTICK.md](JOYSTICK.md).
