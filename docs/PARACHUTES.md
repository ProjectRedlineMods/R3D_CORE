# Parachute descent (Arma Reforger)

Each canopy prefab sets its own values in `ZEL_ParachuteComponent` (and its own weight in `RigidBody`, for jumpers).

| Canopy | Area | Drag coefficient | Own weight | Rated load | Descent at that load |
|---|---|---|---|---|---|
| T-10 | 89.4 m2 (35 ft) | 0.6 | 14 kg | 163 kg in all | 7 m/s |
| D-1 | 82.5 m2 | 0.9 | 17.5 kg | 120 kg in all | 5.1 m/s |
| G-12 | 299 m2 (64 ft) | 0.69 | not added | 998 kg | 8.8 m/s |
| PGS-500 (three domes) | 89 m2 (chosen to fit) | 0.8 | not added | 1000 kg | 15 m/s |

The drag coefficients are worked out from each canopy's descent speed at its rated load: `2 m g / (rho v^2 area)`.

- A jumper weighs `m_fJumperMass` (85 kg) plus everything they carry, read again every second on the way down.
- Cargo over `m_fMaxLoad` gets a cluster: the area grows with the weight, so the descent speed stays at the rated one. With
  `m_sClusterCanopy` set, that many canopies are drawn (at most `m_iClusterMost`, leaning out by `m_fClusterSpread` degrees). A
  canopy without `m_fMaxLoad` uses the aircraft's `m_fMassPerCanopy`.
- A jumper's canopy needs `LinearDamping 0` in its `RigidBody`, or the engine's own damping slows it as well.

## Parachute packs

Jumpers wear a pack (`R3D_ParachutePackComponent`, in its own clothing slot `R3D_LoadoutParachuteArea`), so nothing they carry is in the way.

- **By itself:** whoever jumps without one gets their faction's pack on the way out, so nobody is kept from jumping.
- **By hand:** "Put on parachute" and "Hand back parachute" at an aircraft with paratroop exits, outside and in its seats, or the pack
  from an arsenal, put on like any other clothing. The canopy that opens is the one of the pack that is worn.
- The pack opens with the canopy (`m_sPack` on the canopy names its pack, `m_sHarness` the opened harness), and is gone after the landing.
- **Backpacks** stay in their slot with everything in them and can be opened all the time. Only the picture moves
  (`R3D_FrontRucksack`): in front below the reserve, on straps (`m_sStraps`, `m_sRucksackStraps`), and on the knees in a seat. A backpack
  radio is drawn in a carrying case (`m_sRadioCase`), so its aerial does not stick out. Every machine does this for itself; nothing is sent.

## Loads

| Prefab (`Prefabs/R3D_Parachutes`) | What it is |
|---|---|
| `R3D_SupplyPallet_Airdrop`, `_USSR` | Crates under a net, holding 1000 supplies |
| `R3D_ArmsPallet_Airdrop_US`, `_USSR`, `_FIA` | Weapon and ammunition crates: the faction's arsenal, resupply actions and 600 supplies to spend |
| `R3D_AirdropPlatform_20`, `_28` | Platform for one vehicle, up to 4.95 m and 7.6 m long |

- `R3D_CargoRiggingComponent` draws the four slings from the load's rings to the point where the canopy's lines meet, the packed
  parachute until it opens and the slack slings after the landing.
- **Vehicles:** at a platform on the ground, "Lash nearest vehicle on" takes the nearest vehicle that fits, and "Release vehicle" frees it to
  drive off. A bare vehicle that is dropped from an aircraft gets a platform under it. `R3D_PlatformCargoComponent` fits the
  lashings to the vehicle's own wheels, so other mods' vehicles work without any setting up.
- Your own load: `R3D_LoadableCargoComponent` and `R3D_CargoRiggingComponent` on a prefab with a rigid body. A load that holds supplies needs
  `m_eResourceRights ALL` on its `SCR_ResourceContainer`: without it neither its own arsenal nor a truck finds them.

## Your own canopy

1. Derive a prefab from Core's personnel canopy `ZEL_Parachute_Personnel.et` and change the model, `Mass` and the
   `ZEL_ParachuteComponent` values. Keep the rest: the movement component with `m_bNoEngine 1` and `m_fMaxSettledSpeed` (the server
   checks the jumper's machine with them), the one cargo seat and the "Cut away" action.
2. A model that folds up on landing names its bone in `m_sCollapseBone`. The other fold and cloth settings are explained in the
   component's own fields.
3. Name the canopy for a faction in a `.conf` of type `R3D_ParachuteSet`: faction key (empty: every faction without an entry),
   `m_sPersonnelCanopy`, `m_sCargoCanopy`. Leave one empty to keep the canopy an earlier set gave that faction.
4. Add the config in script. Later sets win over earlier ones:

```cs
modded class R3D_ParachuteCatalog
{
	override void CollectConfigs(notnull array<ResourceName> configs)
	{
		super.CollectConfigs(configs);
		configs.Insert("{GUID}Configs/MyMod/MyParachutes.conf");
	}
}
```

## Cutting away

A player under an open canopy can cut away from it: hold Backspace or Y on a gamepad for 1 s (`R3D_ParachuteCutAway`; let
go of it first after ejecting, it is the same key), or use the "Cut away" action in front of them (first person only: the
game shows no actions to a seated player in third person). They fall from where they hang, with the game's own fall damage.

- A player who comes down into a tree (more than 2 m above the ground) hangs there until they cut away. The canopy slips
  clear of the branches first, at most 7 m to the side, so they do not come to rest on top of them.
- Jumpers no player controls are not caught by trees: they come down past the branches and land.
- The empty canopy is removed when it has landed, or after 20 s.
- Script: `ZEL_ParachuteComponent.CutAway()` on the jumper's machine; `CanCutAway()` and `IsCaught()` tell the state.
- The game's get-out puts a character up to 3 m lower at once; `KeepHeight()` puts them back, so the whole fall counts.
