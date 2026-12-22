# Ejection seats (Arma Reforger)

`R3D_EjectionSeatComponent` gives an aircraft ejection seats. It only starts the ejection; the flight down is the
existing parachute, `ZEL_ParachuteComponent`, with the occupant's faction's canopy (`R3D_ParachuteCatalog`).

## What happens

1. The pilot holds the eject key for 1 s (`R3D_AirplaneEject`, Backspace by default), or anyone in an ejection seat uses
   the "Eject" action. The server decides; every occupied ejection seat leaves.
2. The cockpit canopy goes: the bones in `m_sCanopyBones` shrink away on every machine.
3. After `m_fCanopyDelay` the seats leave in turn, `m_fSeatInterval` apart. The occupant moves straight from the seat into
   a packed parachute, which is launched along the aircraft's up axis. Ejecting inverted launches downwards.
4. The parachute opens after `m_fOpenDelay`, once the airspeed is below `m_fOpenMaxSpeed`. Coming down below
   `m_fOpenAnywayBelow` it opens at any speed.
5. A used seat cannot be boarded again. If the occupant's machine did not answer, the seat becomes usable again after
   4.5 s.

It also works from a parked aircraft (`m_bOnGround`).

## Adding it to an aircraft

On the aircraft prefab:

    R3D_EjectionSeatComponent "{...}" {
     m_sCanopyBones "v_canopy"
    }

`m_sSeats` is only needed when not every pilot seat is an ejection seat, or when others are: list the seats in the order
they leave. For the action (gamepads, crew who do not fly), add a context at the handle and:

    R3D_EjectAction "{...}" {
     ParentContextList { "eject_handle" }
     UIInfo UIInfo "{...}" { }
     Duration 1
    }

## The aircraft's own seat, effects and sound

Everything here is optional. Offsets are right, up, forward in metres.

| Setting | What it does |
|---|---|
| `m_sSeatModel` | The seat (a `.xob`, or a prefab with `Hierarchy` and without `RplComponent` and `RigidBody`). It goes up under the occupant and falls away when the parachute opens |
| `m_vSeatModelOffset`, `m_vSeatModelAngles` | Where it sits against the occupant's feet as they hang under the packed parachute, and how it is turned |
| `m_sSeatBones` | The bones of the seats in the cockpit, in the order the seats leave. Each is gone once its seat has left, so the cockpit seat must be weighted to a bone of its own |
| `m_sCanopyEffect`, `m_vCanopyEffectOffset` | Particles as the cockpit canopy goes (none by default) |
| `m_sBlastEffect`, `m_sLaunchEffect`, `m_vLaunchEffectOffset` | Particles once as the seat leaves, and the trail while it is pushed. The offset puts them at the bottom of the seat |
| `m_sLaunchSound`, `m_sLaunchSoundEvent` | The launch sound: the game's rocket pod shot by default |

The seat is a picture on every machine (`R3D_EjectedSeat`): it has no physics and is removed 20 s after it fell away.

## From script

On the server: `R3D_EjectionSeatComponent.Find(aircraft).EjectAll()`, or `EjectSeat(index)`. AI crews do not eject by
themselves (docs/AI_FLYING_PLAN.md: no bail-out for AI crews).
