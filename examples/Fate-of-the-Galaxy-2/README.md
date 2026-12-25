# Fate of the Galaxy 2

A game on the FreeSpace Open engine (26.0.1), in VR through OpenXR. Profile `FotG.json`, settings of the game `game/AnyCockpit.json`. The game sees an Xbox gamepad, the rest are keys.

Needed: [ViGEmBus](https://github.com/nefarius/ViGEmBus/releases). Not vJoy: the engine ignores joysticks with the same identifier, and the two vJoy devices have the same.

## Set up once

1. Copy `FotG.json` into the folder `profiles` of AnyCockpit.
2. Copy `game/AnyCockpit.json` into `kn_portable\HardLightProductions\FreeSpaceOpen\data\players\presets` in the folder of `Knossos.NET.exe`. This is a preset of controls, yours stay.
3. The game must use the OpenXR runtime of SteamVR, or AnyCockpit cannot be seen in it: Virtual Desktop Streamer → Options → OpenXR Runtime → SteamVR. For this game only: with Knossos closed, set `"env_vars": "XR_RUNTIME_JSON=<folder of SteamVR>\\steamxr_win64.json"` in `kn_portable\KnossosNET\settings.json`, with every `\` doubled.
4. With AnyCockpit running, start the game and choose in Options: Joystick 0 is `Xbox 360 Controller`; Control Configuration → the preset `AnyCockpit`.

To undo it, choose another preset in the game.

## Starting

1. SteamVR, then AnyCockpit, then Knossos → Play in VR. The gamepad must be there before the game.
2. The panels press keys, so the window of the game must be the active one.

**Do not close or restart AnyCockpit while the game runs.** The gamepad then disappears for a moment, and the game does not take it back when it returns: joystick and throttle are dead, keys still work. Start the game again, or choose Joystick 0 anew in Options.

If the joystick does nothing after a fresh start, look at Options: Joystick 0 must be `Xbox 360 Controller`. If there are two of them (Virtual Desktop can also emulate a gamepad), the game takes neither: turn the other one off.

## Controls

The right hand stays on the joystick, everything else is for the left one.

| Hand | Action |
|---|---|
| Joystick: lean, twist of the wrist | pitch and roll, yaw |
| Joystick: trigger, A | lasers, torpedoes |
| Joystick: B, stick click | target ahead, nearest enemy |
| Joystick: hat | up and down: next and previous of the kind chosen on TARGET; right and left: subsystem |
| Throttle: travel | thrust 0–100 %, detents at 0, 65 and 100 % |
| Throttle: trigger, X | who attacks me, match speed |
| Throttle: Y, stick click | link the lasers, even out the shields |
| Throttle: hat | up and down: shields to the front and rear; right and left: next and previous enemy |

The game stops matching speed as soon as the thrust changes by 1.5 %. So the lever stands still until the hand pushes it by 1 cm (`rest_mm`).

**ENERGY** is a rotary switch. Turning it is enough, every mark is a whole distribution:

| Mark | Weapons / shields / engine, % |
|---|---|
| EVEN | 33 / 33 / 33 |
| GUNS, SHIELD, ENGINE | 67 for that one, 17 for the others; every press adds a step, up to 100 |
| GUN+SH, GUN+EN, SH+ENG | 50 for each of the two, nothing for the third |

It types the reset of the game and then "more" as often as needed, in up to 0.6 s.

**FR/REAR** is a switch for the shields: away from you to the front, towards you to the rear, in the middle even (costs 2 % of the shields). It moves them once; after hits, flip it again.

**ORDER** gives orders to wingmen for my target: ATTACK, COVER (me), FORM (on my wing), ENGAGE (any enemy), GUARD (my target), IGNORE, SUBSYS, DISARM. Turn it to a mark and press. Then the game asks who shall do it, answer on the number pad: 1 a ship, 2 a wing, 3 all fighters. Menu opens the full menu, also with 4 reinforcements and 5 rearm.

**TARGET** is a pair: the rotary switch chooses the kind (ENEMY, FRIEND, ALL, TURRET, SUBSYS, BOMB, CARGO, ESCORT), the switch NEXT steps through it, away from you the next one, towards you the previous one. The hat of the joystick does the same without letting go. Turning alone changes nothing; pressing the rotary switch is the next one too. ENEMY, FRIEND and TURRET go from the nearest outwards, ESCORT only forwards.

## Panels

Every group has its panel with the name on the bar; the bar moves the whole group. Only what is needed in flight is here.

| Panel | What is on it |
|---|---|
| SYSTEMS, in front | ENERGY, FR/REAR (shields), MATCH (always match speed) |
| TARGET, right | TARGET with NEXT; SUB AHD (subsystem in the sight), +ESCORT (adds my target to the escort list or removes it), RADAR (range) |
| RADIO, in front | ORDER with the number pad |
| WEAPONS, left of the throttle | LINK (link the lasers, as Y on the throttle), COMP (targeting computer: missile lock instead of aim assist), GUNS, TORP (next weapon), SALVO |
| SHIP, above WEAPONS | TIME, FOILS, PAUSE (active pause), JUMP (hyperspace, ends the mission) |

**TIME** makes the time of the game run 1, 2, 4 or 8 times as fast, for long flights. A mission can forbid it. The game cannot tell AnyCockpit its speed, and a new mission and the end of the active pause bring x1: turn TIME to x1 then, this mark always brings back the normal speed (the game may beep). Slower than normal (1/2, 1/4) needs the cheat mode of the game, which has to be typed in again in every mission.

What is rare is on the keyboard:

| Key | Action |
|---|---|
| X | mode for stationary targets: no aim assist, faster recharge |
| J, Shift+G | the target of my target, who attacks my target |
| K, Shift+F | the ship that arrived last, who spoke last |
| Alt+T, Alt+V | no target, no subsystem |
| Alt+Shift+T | the game chooses the next target by itself |
| Alt+Shift+F | clears the escort list |
| Shift+2, Shift+0 | orders: disable my target, depart |
| O, Shift+O | light, HUD |

AnyCockpit does not know what is on in the game. If a switch no longer agrees with it, only the position of the lever shows that; it works as before.

The game has no afterburner, countermeasures, or shields to the left and right: these actions are turned off in its tables.

## Sources

- [Manual of the game](https://docs.google.com/document/d/1Vv3UMD5U0YP5f5IJTCf32kyc-R383ANFDoM7b_-oGY4)
- `Controlconfigdefaults.tbl` and a preset of the installed game 2.0.2: keys and disabled actions
- [Source code of the engine](https://github.com/scp-fs2open/fs2open.github.com): how it picks joysticks, numbers of buttons and axes, direction of the throttle
- [Source code of Knossos.NET](https://github.com/KnossosNET/Knossos.NET): `env_vars`

## Checked

- [x] the SDL library of the game sees the gamepad, with this identifier
- [ ] in the game: SteamVR as the runtime, that the gamepad is found, the preset
- [ ] in the headset: places of the new panels; ENERGY and FR/REAR; whether matching speed holds with a hand on the throttle
- [ ] whether the numbers answer ORDER
