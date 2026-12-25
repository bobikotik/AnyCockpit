# EVERSPACE 2

Profile `ES2.json`, settings of the game `game/Input.ini`. The game sees a vJoy joystick; MSL (next secondary weapon) presses the key R. `ES2-xbox.json` is for a gamepad instead, nothing has to be set up in the game for it.

## Set up once

1. Copy `ES2.json` into the folder `profiles` of AnyCockpit.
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
| Throttle: travel, thumbstick | thrust (the middle is zero), strafe |
| Throttle: trigger, X, Y | boost, ULT, next primary weapon |
| Throttle: stick click, tap | the consumable that ITEM stands at, next target |

| Panel | What is on it |
|---|---|
| WEAPONS, in front between the handles | ITEM: turn it to the consumable C1–C4, then the click of the throttle uses it (so does pressing ITEM); GUN: next primary weapon (as Y); MSL: next secondary weapon; ULT |
| FLIGHT, right, by the joystick | SUPRA, CRUISE (hold), MARK (marker); switches DAMP (inertia dampeners), LIGHT, HUD |
| SCREENS, left of the throttle | SCREEN: turn it to MAP, INV, QUEST, SHIP or PERKS and press; PAUSE, SAVE (quick save), CAM |

X and the click of the throttle press two vJoy buttons each: their own (the menu of the game needs it) and the button of ULT or of the consumable.

MSL presses the key R, which the game has for the next secondary weapon: the window of the game must be active. If you have changed that key in the game, change it in the profile too.

AnyCockpit does not know what is on in the game. If DAMP, LIGHT or HUD no longer agrees with it, only the position of the lever shows that, it works as before.

Quick load (F9) is on purpose only on the keyboard.

## Checked

- [x] in the headset: flight, firing, panels
- [ ] in the headset: ULT on X, the rotary switches ITEM and SCREEN, the consumable on the click, CRUISE, GUN, MSL, SAVE (December 2026)
