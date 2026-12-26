# EVERSPACE 2

Profiles `ES2.json` (mode lever) and `ES2-throttle.json` (throttle), settings of the game `game/Input.ini`. The game sees a vJoy joystick; MSL (next secondary weapon) presses the key R. `ES2-xbox.json` is for a gamepad instead, nothing has to be set up in the game for it.

## Set up once

1. Copy `ES2.json`, or both, into the folder `profiles` of AnyCockpit.
2. Start the game once and quit it: it writes its settings when it quits.
3. Open `%LOCALAPPDATA%\ES2\Saved\Config\Windows`, keep a copy of your `Input.ini` and put the one from `game` in its place. It holds all bindings: those of keyboard and gamepad are as we had them, your own changes to them are lost.
4. In `GameUserSettings.ini` beside it, set `InputPreset=Custom` and `InputMethod=AutoDetect`.

To undo it, put your copy back. Do not choose a built-in preset in the game, it erases the layout.

**If the game does not react to the joystick**: it tells joysticks apart by number, and the file is made for `JS1_vJoyDevice`. On your computer it may be another number. Bind any action to the joystick in the menu of the game, quit, look in `Input.ini` which number it has written, and replace `JS1_` by it in the whole file. The number can change when you connect another joystick.

## Controls

In combat the hands stay on the handles; everything for calm flight is on the panels.

| Hand | Action |
|---|---|
| Joystick: lean, twist of the wrist | pitch and roll, yaw |
| Joystick: trigger, B, A | primary weapon, secondary weapon, interact |
| Joystick: stick click, tap | lock target, nearest target |
| Joystick: hat | devices 1–4 |
| Left hand: thumbstick | strafe |
| Left hand: X, Y | boost, ULT |
| Left hand: stick click, tap | the consumable that ITEM stands at, next target |

The left hand has one of two levers, that is the only difference between the profiles:

| Profile | Lever | Thrust | Cruise and supralight |
|---|---|---|---|
| `ES2.json`, the usual one | mode lever: REV, NORM, CRUISE, SUPRA | the trigger: forward in NORM, back in REV | the lever itself: push it hard on to CRUISE and SUPRA |
| `ES2-throttle.json` | throttle, the middle is zero | the lever; the trigger is one more boost | buttons CRUISE (hold) and SUPRA on the panel FLIGHT |

`ES2.json` loads by itself with the game. To have the other one do so, open it and press "Keep for …" on the tab "Profile".

| Where | What is there |
|---|---|
| FLIGHT, before the lever | switches HUD, LIGHT, DAMP (inertia dampeners); CAM; SCREEN: turn it to MAP, INV, QUEST, SHIP or PERKS and press |
| ITEM, in the middle | turn it to the consumable C1–C4, then the click of the left thumbstick uses it (so does pressing ITEM) |
| GUN, left; MSL, right | next primary weapon, next secondary weapon |
| Keyboard | everything else: pause, quick save, marker |

Y and the click of the left thumbstick press two vJoy buttons each: their own (the menu of the game needs it) and the button of ULT or of the consumable.

MSL presses the key R, which the game has for the next secondary weapon: the window of the game must be active. If you have changed that key in the game, change it in the profile too.

AnyCockpit does not know what is on in the game. If DAMP, LIGHT or HUD no longer agrees with it, only the position of the lever shows that, it works as before.

Quick load (F9) is on purpose only on the keyboard.

## Checked

- [x] in the headset: flight, firing, panels, the mode lever (December 2026)
- [ ] in the headset: `ES2-throttle.json` in this layout; every place of ITEM and SCREEN
