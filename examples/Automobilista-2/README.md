# Automobilista 2

Profile `AMS2.json`, loaded by itself with the game and with its demo. The game sees one vJoy joystick as a wheel with pedals, and a few keys. The controls are assigned once by hand: the game keeps them in a file that cannot be edited, so there is none here.

The controls are nearly transparent, the handbrake is invisible: they stand where the car shows its own. To see them, lower "Transparency" in the menu.

## Set up once

1. vJoy needs device 1 with 8 axes and at least 32 buttons.
2. Copy `AMS2.json` into the folder `profiles` of AnyCockpit, or into a folder in it with the name of the game.
3. Start SteamVR, AnyCockpit and the game in its SteamVR mode.
4. In the control settings of the game choose the type **Custom** and assign the three axes, moving only one at a time: the wheel, gas (right trigger), brake (left trigger). Calibrate the wheel first, then the pedals.
5. Set **Controller Damping to 0**. Otherwise the wheel can work in the menu and do nothing on the track.
6. Assign the rest after the table. The names in the menu may differ a little.

**If the car still does not steer**, set the dead zone of the steering to 0 and turn off Steam Input for the game.

## Controls

| Hand | Action in the game |
|---|---|
| Wheel; right trigger, left trigger | Steering; throttle, brake |
| Wheel: B, Y, or the shifter back and forth | Shift Up, Shift Down |
| Wheel: A, X | Boost, DRS |
| Wheel, right thumbstick: click, tilt | ICM; ICM Up, Right, Down, Left |
| Wheel, left thumbstick: up, down, sideways | Cycle HUD, Look Back, Look Left and Right |
| Handbrake | Handbrake |

| Panel | Action in the game |
|---|---|
| SETUP, left: BIAS, TC, ABS | Brake Bias, Onboard Traction Control, ABS Strength: up is Increase, down is Decrease |
| SETUP: ERS, FUEL, DIFF | ERS Mode, Fuel Mapping, Onboard Diff Power, in the same way |
| SETUP: PIT, STOP | Pit Speed Limiter, Request Pit Stop |
| CAR, right: IGN, START | Toggle Ignition, Start Your Engine |
| CAR: LIGHT, WIPER, CENTRE | Headlights, Wipers, Reset VR |
| CAR: ESC, ENTER, CAM | keys Esc, Enter and F, nothing to assign |

## Checked

- [x] `--check` without errors or warnings
- [x] in the headset, with the demo, December 2026: steering, pedals and the assigned controls work in the race, places of the controls
- [ ] the full game
