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

`m_sLaunchSound` and `m_sLaunchSoundEvent` are empty by default: the launch is silent until an aircraft sets them.

## From script

On the server: `R3D_EjectionSeatComponent.Find(aircraft).EjectAll()`, or `EjectSeat(index)`. AI crews do not eject by
themselves (docs/AI_FLYING_PLAN.md: no bail-out for AI crews).
