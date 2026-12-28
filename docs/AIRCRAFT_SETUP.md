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

## 3. Join the shared systems

Each is a modded class in your mod that calls `super`, so the lists of several mods add up.

| To | Mod | Add |
|---|---|---|
| fly supplies and drops | `R3D_AirResupplyCatalog.CollectConfigs` | a config of class `R3D_AirResupplyAircraft` |
| take air support requests | `R3D_AirSupportCatalog.CollectConfigs` | a config of class `R3D_AirSupportAircraft` |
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
- `R3D_InstrumentSignalsComponent` moves the needles. Simple dials are entries in `m_aNeedles`: a value of the flight data
  (`IAS`, `ALT`, `VS`, `HDG`, `RPM1` ...) or `signal:<name>`, and the signal it sets, with scale and limits. For readings
  of your own, derive from it, override `UpdateNeedles` and call `super`.
- `R3D_CabinLightsComponent` gives the cockpit or cabin real lights on a brightness knob. Each group has a colour, a list of
- Gauges that glow as part of the aircraft's own model: `R3D_MaterialDimmerComponent`. One group per knob with a level signal and, per material, darker copies from dark to bright (the A-10A has five steps for `FlightInstruments`). Dark without power. Paint variants set in the prefab's `Materials` are kept. A separate glowing model in a slot is better served by `R3D_PanelLampsComponent`, which has no steps.
  lights and a signal such as `FloodLighting`, which two `R3D_MFDBrightnessAction` (up and down) step. Give the actions the
  group's `m_fDefault`, for example 0 for lights that start off. Use a few small lights with shadows and a reach that ends
  inside the cabin: one strong light without shadows washes the cockpit out and shines through the hull.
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
