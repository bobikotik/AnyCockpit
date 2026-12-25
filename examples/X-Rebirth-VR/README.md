# X Rebirth VR Edition

Profile `XRebirth.json`, program `XRebirthVR.exe` (the build for SteamVR). The game sees two vJoy joysticks. With `XRebirthVR_Oculus.exe` the profile does not load by itself: that build bypasses SteamVR, and AnyCockpit cannot be seen in it.

## Set up once

1. Copy `XRebirth.json` into the folder `profiles` of AnyCockpit.
2. With the game closed, copy `game/inputmap_2.xml` into `Documents\Egosoft\X Rebirth VR\<number>`. This is the control profile Custom 2; if you have one of your own there, keep a copy.
3. Start SteamVR, AnyCockpit and the game. Controls → Manage Controllers/Joysticks: vJoy 1 must be first and vJoy 2 second. Both have the same name; if joystick and throttle do not do what they should, swap them.
4. Controls → Load Profile → Custom 2.

To undo it, load another profile in the same place.

If you have a real HOTAS in the slots 1 and 2, put vJoy into 3 and 4, and in the file replace `JOYAXES_2"` by `JOYAXES_4"` and `JOYBUTTONS_2"` by `JOYBUTTONS_4"` first, then `JOYAXES"` by `JOYAXES_3"` and `JOYBUTTONS"` by `JOYBUTTONS_3"`. The bindings of the HOTAS are not in the file.

The file has no bindings of the Vive controllers, which is what the game takes the Quest controllers for. Otherwise they steer together with the joystick, and an accidental stick click turns on gesture control. Menus are then navigated with the hat and the A button of the joystick; there is no pointing with the hand. Without AnyCockpit the controllers do not work in the game until you load another profile.

**Better not to rebind axes in the menu of the game.** It takes the first axis that is off its centre, and the throttle nearly always is: yaw ends up on the thrust lever, and thrust is left without an axis. If this has happened, load Custom 2 again.

## Starting

SteamVR, AnyCockpit, the game.

## Controls

| Hand | Action |
|---|---|
| Joystick: lean, twist of the wrist | pitch and roll, yaw |
| Joystick: trigger, B | fire, missile |
| Joystick: hat | up locks the target, down is the nearest enemy, right and left the next and previous target |
| Joystick: A | target in the sight |
| Joystick: stick click | interaction menu, and selects in it |
| In menus | the hat moves, A selects, B goes back; in the quick menus over the flight the stick click selects and a tap on the thumb rest closes |
| Throttle: travel, thumbstick | thrust (the middle is zero, back is reverse), strafe |
| Throttle: trigger, X, Y | boost, stop, full reverse (hold) |
| On foot | the thumbstick of the throttle walks, the hat of the joystick left and right or the twist of the wrist turns; A acts, B jumps, the trigger of the throttle runs, X crouches |
| WEAPONS panel | the switches GUN, MSL and PART go through weapons, missiles and parts of the target, up and down, and return to the middle by themselves; LOCK and CLEAR lock and drop the target, DRONE is drones |
| RADIO panel, right | COMM (contact the target), INFO |
| SHIP panel, overhead | docking, autopilot, SETA, flight assist, magnet for loot, radar, stop, HUD |
| SCREENS panel, overhead | SCREEN: turn it to MAP, SECTOR, PROP (property), INV, TRADE, MENU, OPTS or CENTRE (centres the view) and press; QUICK (quick menu), BACK, SAVE, PAUSE |

The position of the switches ASSIST and HUD may disagree with the game: they send a press at every flip.

Not in the profile: quick load (F9, on purpose), screenshot, outside views, choosing a weapon by number (the settings of the game have no such command).

## Why so

- The game understands up to 8 joysticks with 32 buttons each, so the controls are spread over two vJoy devices.
- The buttons are the same in flight, in menus and on foot, as on a gamepad: the game itself knows where the player is. Selecting in quick menus with the click and the hat comes from the Warthog layout of the game.
- Thrust forward and thumbstick up go with `invert`: this is how a real HOTAS behaves, and the inversions of the game are set for that.
- The dead zone of the game is 0 for the player, `out_min` is not needed.

## Sources

- Files of the game (`09.cat`): `inputmap.xml`, `inputmap_defaults_warthog.xml`, `inputmap_defaults_joystick.xml`, texts of the actions, the settings menu. The Warthog layout shows that buttons 1–11 are called A, B, X, Y, LEFT_SHOULDER, RIGHT_SHOULDER, BACK, START, LEFT_THUMB, RIGHT_THUMB, BIGBUTTON, and after that go by number up to 32.
- A player's `config.xml` and `inputmap.xml`: joystick slots, inversions, bidirectional throttle.

## Checked

- [x] `--check` without errors or warnings, pictures looked at
- [ ] vJoy in the slots 1 and 2 with the file from `game`: tried so far only in 3 and 4
- [x] the game sees vJoy in slots 3 and 4 if the real HOTAS is disconnected
- [ ] in the headset: roll, pitch, yaw, thrust and strafe up in the right direction
- [ ] in the headset: every button, selecting in quick menus, walking and turning on a station
