# Project Wingman

Profiles `PW.json` (joystick from the floor) and `PW-desk.json` (joystick on the desk, by the right hand); nothing else differs. Program `ProjectWingman-Win64-Shipping.exe`. The game sees: a vJoy joystick. Its bindings are in `game/Input.ini`.

## Set up once

1. Copy `PW.json`, or both, into the folder `profiles` of AnyCockpit. `PW.json` loads by itself with the game; to have the other one do so, open it and press "Keep for …" on the tab "Profile".
2. In the game change any button in the controls and quit, so that it writes its `Input.ini`.
3. Open `%LOCALAPPDATA%\ProjectWingman\Saved\Config\WindowsNoEditor\Input.ini` and keep a copy of it.
4. Paste all lines of `game/Input.ini` into the section `[/Script/Engine.InputSettings]`, after the last line that begins with `AxisMappings=` or `ActionMappings=`. Do not replace the whole file: these are only the lines for vJoy, keyboard and gamepad would be lost.

The number of the joystick depends on what is connected, so every binding is there for the numbers 0 to 5. To undo it, remove the lines with `vJoyDevice`.

Make `Input.ini` read-only afterwards if you also have a real joystick: at any change of the controls the game writes the file anew without the quotes around joystick names, and names with brackets or commas (`Sol-R[R]`) stop working.

## Starting

SteamVR, AnyCockpit, the game in VR mode. The game supports SteamVR itself, UEVR is not needed. If it has chosen Oculus instead of SteamVR and the controls cannot be seen, add `-hmd=SteamVR` to the launch options in Steam.

## Controls

| Hand | Action |
|---|---|
| Joystick: lean, twist of the wrist | pitch and roll, yaw |
| Joystick: trigger, A, B | gun, missile, change target (hold to follow the target) |
| Joystick: stick click, thumbstick | view, look around |
| Throttle: forward, middle, back | accelerate, cruising speed, brake. It clicks at 0, 80 and 100 %, not in the middle, and stands at the back at first: push it forward |
| Throttle: trigger | SP Module (special module, countermeasures) |
| Throttle: X, Y | map, next weapon |
| Throttle: thumbstick | weapons 1–4: left, up, right, down |
| In menus | thumbstick of the throttle moves, A selects, B goes back, Y and the trigger of the throttle change tabs, X is the additional action |
| Panel | PAUSE (key Esc, also "back"), OK, CAM, HUD, ARCADE for simple or full controls |

Not in the profile: scrolling menus (PageUp and PageDown), mouse control.

## Why so

- Thrust in the game is an axis from braking to accelerating, on a gamepad LB and RB, so the middle of the throttle is zero. If you want the lever to hold there, set "Properties" → "Mode" to two-sided.
- In its settings the game has a dead zone only for the axes of a gamepad (0.2 on the left stick) and none for a joystick, so `out_min` is 0.
- PAUSE is a key, not the action "Menu Back": on a gamepad that shares a button with the missile, so in flight it does not pause.
- The rest of the panel is on vJoy 2 on purpose: this makes AnyCockpit open both devices and hold their axes in the centre. The game gives both vJoy devices the same name, and an unattended second one could give full thrust or roll. For the same reason the button numbers of the two devices do not overlap.

## Sources

- `DefaultInput.ini` inside the pak of the game: all actions, default keys and gamepad buttons, signs of the axes.
- `DefaultEngine`: the order of the VR modules is Oculus, SteamVR, OpenXR.
- A player's `Input.ini`: the form of names `Joystick_Name_Number_AxisN`, signs of pitch, roll and yaw with a real joystick.
- [UploadVR](https://uploadvr.com/project-wingman-vr-review-hotas-game/), 2020: the game does not support VR controllers, has no ready HOTAS layout, and its menus cannot be navigated with a HOTAS. We bind the menu actions in the file; whether that helps has not been checked.
- [Beko Pharm](https://beko.famkos.net/2025/09/02/15629936/), 2025: quotes in names and making the file read-only.

## Checked

- [x] `--check` without errors or warnings, pictures looked at
- [x] in the headset: flown with `PW.json` (December 2026)
- [ ] in the headset: the place of the joystick in `PW-desk.json`
- [ ] in the headset: every button; menus and PAUSE; what SP Module does without countermeasures
- [ ] in the headset: no drift, response near the centre
