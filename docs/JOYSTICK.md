# Joystick, throttle and pedals (Arma Reforger)

Since 1.9 the game binds joysticks itself. R3D_CORE's airplane controls use that system, so all of its settings apply.

## For players

**Settings > Controllers** lists the connected devices (up to four) and gives each a number, 0 to 3. Keep the stick on 0 and
the throttle on 1 if you use a preset.

Two of the game's own presets also fly R3D airplanes, with the axes they use for helicopters:

| Preset | Pitch and roll | Rudder and nose wheel | Throttle | Fire | Wheel brake (double click: parking brake) |
|---|---|---|---|---|---|
| Logitech Extreme 3D Pro | stick | twist | slider | button 0 | button 3 |
| Saitek X56 stick and throttle | stick | twist | device 1, axis 0 | button 0 | button 5 |

With any other device, bind the controls in **Settings > Joysticks**, category **Airplane**. *Advanced keybinding* sets the
device, axis, inversion, multiplier, offset, dead zones and curve. For a control that comes from a preset it shows the
standard values (100 %, 0 %, not inverted) instead of the preset's own.

- **Throttle Lever** is for an axis that keeps its position. Bind the whole axis in the advanced window: multiplier 50 % and
  offset 100 % turn -1..1 into 0..1; switch *Invert input* on if it runs the wrong way. *Thrust Increase / Decrease* are for buttons.
- The lever takes the throttle when you move it by 2 % (15 % while the autopilot flies, which ends the autopilot). The
  buttons, the autopilot and the other pilot seat can still set the throttle; the lever takes it back when it moves again.
- Reverse thrust: lever to idle, then hold *Thrust Decrease* on the ground.
- **Rudder** and **Steer** (nose wheel) are separate rows. Bind both to the same pedals or twist.
- Capturing an axis binds only the half you moved (`axis0+` or `axis0-`), so bind both directions of pitch, roll and rudder.
  Picking it from the list in the advanced window can set the inversion the wrong way for roll, rudder and steering: if the
  aircraft turns the wrong way, switch *Invert input* on both rows. For the throttle lever pick the axis without + or -.
- **Trim** has its own rows (nose up and down, roll, yaw) for a hat or switch. Stick movements count from the trimmed
  position. On the mouse, hold left Alt and turn the wheel: forward trims the nose down, back trims it up; pressing the wheel with Alt held resets the trim. Its rows
  (*step*) move the trim by a small step per press on other devices.

## For aircraft mods

Nothing to do: the controls work in every aircraft with `ADM_AirplaneInput`. An aircraft with extra controls of its own adds
its actions and menu rows in its own `chimeraInputCommon.conf` and `keyBindingMenu.conf` overrides. Give each action a
source with `Input "joystick:placeholder"` and the filter preset `"joystick:<preset of the menu row>"`, or its row in the
joystick tab has nothing to bind.

To support another device out of the box, extend or add a preset in `Configs/System/ControlSchemes/Joystick`.
