# Parachute descent (Arma Reforger)

Each canopy prefab sets its own values in `ZEL_ParachuteComponent` (and its own weight in `RigidBody`, for jumpers).

| Canopy | Area | Drag coefficient | Own weight | Rated load | Descent at that load |
|---|---|---|---|---|---|
| T-10 | 89.4 m2 (35 ft) | 0.6 | 14 kg | 163 kg in all | 7 m/s |
| D-1 | 82.5 m2 | 0.9 | 17.5 kg | 120 kg in all | 5.1 m/s |
| G-12 | 299 m2 (64 ft) | 0.69 | not added | 998 kg | 8.8 m/s |
| PGS-500 | 44.5 m2 (chosen to fit) | 0.8 | not added | 500 kg | 15 m/s |

The drag coefficients are worked out from each canopy's descent speed at its rated load: `2 m g / (rho v^2 area)`.

- A jumper weighs `m_fJumperMass` (85 kg) plus everything they carry, read again every second on the way down.
- Cargo over `m_fMaxLoad` gets a cluster: the area grows with the weight, so the descent speed stays at the rated one. A
  canopy without `m_fMaxLoad` uses the aircraft's `m_fMassPerCanopy`.
- A jumper's canopy needs `LinearDamping 0` in its `RigidBody`, or the engine's own damping slows it as well.
