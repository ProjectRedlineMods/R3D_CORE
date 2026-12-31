# Supply drop and paradrop requests (R3D_CORE, Arma Reforger)

Covers the supply air drop and the paratroop drop, with the user's rules of
2026-12-15. Generic Core code: no aircraft is named here; aircraft mods offer drop aircraft through their
`R3D_AirResupplyAircraft` catalog entries.

## Rules (user, 2026-12-15)
- Lieutenant and above lay out a temporary VF-17 marker panel on the ground.
- Standing at the panel with a long-range radio (a backpack radio, `EGadgetType.RADIO_BACKPACK`; the handheld squad
  radio does not count) they call in a **supply drop** or a **paradrop**.
- Each faction gets one supply drop and one paradrop every 30 minutes (separate cooldowns, server setting).

## Pieces
| Piece | What it does |
|---|---|
| `Prefabs/Items/R3D/AirDrop/R3D_VF17Panel_Item.et` | The folded panel, an inventory item (any slot, 1.5 kg). Dropped on the ground it has **Lay out VF-17 panel** (`R3D_LayOutVF17PanelAction`), Lieutenant and above only. |
| `Prefabs/Props/R3D/AirDrop/R3D_VF17Panel.et` | The laid-out panel (1.8 x 0.6 m, orange top, cerise underside) that replaces the item, owned by the layer's faction. `R3D_VF17PanelComponent`: replicated state for the actions (cooldown left, flight under way, why not), removes itself after its lifetime (default 20 min) or 2 min after its drop is down. |
| `R3D_RequestAirDropAction` (SUPPLY / ARMS / PARA) | On the laid-out panel, for its faction only: **Request supply drop**, **Request weapons drop**, **Request paradrop**. Needs Lieutenant or above, a backpack radio (`EGadgetType.RADIO_BACKPACK`; the handheld `RADIO` does not count) and standing within 10 m. Runs on the server, which checks everything again. |
| `R3D_AirDropSystem` (GameSystem, server) | Per-faction, per-kind cooldowns (one flight of each kind at a time), picks the drop aircraft (highest priority `R3D_AirResupplyAircraft` with an `R3D_ParatroopDropComponent`), notifies the faction. Settings in `$profile:R3D/AirDrop.json`. |
| `R3D_AirDropFlight` | Hot start 12 km out on the run line (into the wind, else from the south-west), route: run-in point 6 km out at drop height, over the panel, 1.5 km past. Ramp down and jump light red 1 min out, green and release just before the panel, ramp up, climb out, removed 12 km past. |
| Supply drop | `R3D_SupplyPallet_Airdrop` is loaded in the cargo slot and released with `DropCargo()`. On the ground its own crates hold the supplies. Another mod's pallet without a supply store is replaced by `Prefabs/Props/R3D/AirDrop/R3D_AirDropSupplyContainer.et`. |
| Weapons drop | The same flight and the same waiting time as the supply drop, with the faction's weapons and ammunition pallet (`R3D_ArmsPallet_Airdrop_*`): an arsenal with resupply actions and 600 supplies to spend. A faction without such a pallet in `R3D_AirDropCatalog` is not offered it. |
| Paradrop | The faction's rifle squad group (`R3D_AirDropCatalog`; a mod adds its own faction there) is seated in the cargo seats (up to 8), jumps with `JumpAll()`, and once all are down gets a vanilla defend waypoint on the panel. |
| Art | `Assets/R3D_AirDrop/VF17Panel` (two models, one 64x64 texture). Sources and tools: `H:\R3D\R3D_CORE_ART\VF17` (build_vf17.py Blender, make_files.py, run_job.py). |

## Settings (defaults)
`cooldownSeconds` 1800 (per faction and per kind), `minRank` 4 (Lieutenant), `supplies` 1000, `dropHeight` 200 m,
`cruiseHeight` 600 m, `dropSpeed` 240 km/h, `startDistance` 12000 m, `runInDistance` 6000 m, `panelLifetimeSeconds`
1200, `requestRange` 10 m, `flightTimeoutSeconds` 1200, `paratroopers` 8.

Ranks exist only in Conflict (`SCR_CharacterRankComponent` needs `SCR_GameModeCampaign`); elsewhere nobody has a rank,
so the panel cannot be laid out.

## Ownership
The drop aircraft and their prefabs belong to the aircraft mods and their threads; Core only uses what
they already expose (`R3D_ParatroopDropComponent`, `R3D_AircraftCargoComponent`, `R3D_AutopilotComponent`, ramp action).
