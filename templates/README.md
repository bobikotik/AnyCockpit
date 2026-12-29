# How to make a profile for a game

Everything needed to make a profile without a headset and without reading the code. The guide is meant for a person as well as for an agent: `/new-profile Name of the game` in Claude Code follows it step by step.

| File | What it is |
|---|---|
| `*.json` | templates: general cockpits, ready to use. `kind` (`aircraft`, `space`, `car`, `gamepad`) and `order` say where one stands in the menu, `about` is the line below its name. A profile is which controls there are, where, and what they are bound to |
| `blank/xbox.json`, `blank/vjoy.json`, `blank/NOTES.md` | what to start from |
| `../profiles/` | the player's own profiles, those for a game in a folder with its name. The templates are not copied there |
| `../examples/GAME/` | ready profiles for games, only in the repository: the profile, `README.md` with controls, setup, sources and what has not been checked, and in `game/` the settings file of the game |
| `REFERENCE.md` | all controls, channels, settings and targets; made from the code, do not edit by hand |

`NAME` is short and in Latin letters: `AC8`, `ES2`. The commands below are run from the root of the repository. If there is no `build\bin\AnyCockpit-cli.exe`, build it: `build.bat`.

## What the result must be

1. `profiles/GAME/NAME.json`: the check finds no errors or warnings, and every note of the check makes sense.
2. A note after the model of `blank/NOTES.md`: `profiles/GAME/NAME.md`, or `examples/GAME/README.md` in the repository.
3. If the game has to be set up, exact instructions; and if its settings are in a file that can be understood, that file with the bindings in it, in `game/` beside the profile, and where to put it. Nothing personal in it: no other joysticks, identifiers or paths of this computer. No scripts.

## What not to do

- Do not change other profiles, `user.json`, `REFERENCE.md` or the code of AnyCockpit. If a feature is missing, say so in the note.
- Do not overwrite an existing `NAME.json`: it has edits that the player made in the headset. Ask first.
- Do not write to files of the game, SteamVR, UEVR or Virtual Desktop without the player's consent. With consent, only while the game is closed, and with a copy next to the file.
- Do not close a running AnyCockpit, SteamVR or game. The commands `--check`, `--picture` and `--describe` of `AnyCockpit-cli.exe` do not disturb them.
- Do not invent controls. What was not found in the sources is marked in the note as not checked.

## Steps

### 1. Learn about the game

- **The program name** for `games`: the process of the game itself, not of a launcher, with the exact case. Unreal games usually have `…-Win64-Shipping.exe` in `Binaries\Win64`. The folder of the game is named in `steamapps\appmanifest_*.acf`, the Steam libraries are listed in `steamapps\libraryfolders.vdf`. The surest source is the line `Game:` in `logs\anycockpit.log`, if the game has already run together with AnyCockpit.
- **How the game gets into VR**: by itself or through UEVR; OpenVR or OpenXR. AnyCockpit is visible only through SteamVR. An OpenXR game needs the OpenXR runtime of SteamVR (Virtual Desktop Streamer → Options → OpenXR Runtime → SteamVR). If the game is in `%APPDATA%\UnrealVRMod`, the requirements of its profile are in the files there.
- **What the game understands**: a joystick (DirectInput, HOTAS) or only a gamepad.
- **The default layout**: all actions, which are on axes, which on buttons, which combinations. Best is the official manual or the menu of the game, then wikis and discussions.
- **The dead zone of the game**, if anyone writes about it.

### 2. Choose the output and the template

| Game | Template | Why |
|---|---|---|
| Sees joysticks and lets you bind them | `blank/vjoy.json` | more axes and buttons, the throttle is absolute |
| Only a gamepad | `blank/xbox.json` | nothing to set up in the game |
| The same, on a table with consoles | `table.json` | everything is moved as one |
| Driving simulator | `car.json`, `car-xbox.json`, `race.json` | steering wheel, gear shifter, handbrake; `race` has a racing wheel and switches for the setup |
| Motorcycles | `moto.json` | handlebar: gas on the grip, brake, clutch |
| Space fighters | `sw-xw.json`, `sw-tf.json`, `hosas.json` | shields, power, targets on an MFD; a floor joystick, a yoke, or two joysticks |
| Light aircraft, airliners | `yoke.json` | yoke with the rudder on its triggers, throttle, flaps, trim |
| Helicopters | `helicopter.json` | collective and a cyclic that stays where it is let go |

Actions that a gamepad does not have are bound to keys. Do not mix `vjoy` and `xbox` without need: the game will see two devices.

Copy the template from `templates/blank` to `profiles/GAME/NAME.json` (`GAME` is the folder of the game, `NAME` also for a second profile of it) and fill in `name` (like the file name) and `games`.

### 3. Lay out the actions

The main rule: **in combat the hands do not leave the joystick and the throttle**. While the grip is squeezed, all buttons of the hand are buttons of the control.

| What is needed | Where to |
|---|---|
| Firing, targets, changing weapons | joystick: `trigger`, `lower` (A), `upper` (B), `click`, `rest_tap` |
| Boost, countermeasures, orders | throttle: `trigger`, `lower` (X), `upper` (Y), `click`, `rest_tap`, thumbstick |
| Camera, strafing | thumbstick as an axis: `mini_x`, `mini_y` |
| One of four | thumbstick as a hat: `"ministick": "hat"` |
| Landing gear, map, pause, lights | buttons and switches on a panel |
| Chat, rare keys | `keyboard_basic`, bound to its own keys by itself |

- Firing goes on `trigger`. Nothing important in combat goes on `rest_tap`: it is easily tapped by accident.
- A rotary switch (`selector_dial`) is for a group of one-shot actions, such as kinds of targets or orders: name the marks and bind `press_1`, `press_2`… A `knob_round` is for next and previous. Both need a free hand, so nothing for the middle of a fight.
- If a game has next and previous for many kinds of things, make a pair: a rotary switch chooses the kind, one spring switch steps through it, with `"when": "kind.pos_1"` in the bindings.
- A `mode_lever` (or `mode_lever_flat`) takes the place of the throttle in games whose ship has modes: 2–7 named positions held by `pos_1`…, or toggled by `enter_1`… and `leave_1`…, and the trigger as `thrust`. Make dangerous or far modes `"stiff"`.
- A `slider_panel` is for anything with a level: trim (`"middle": true`), flaps (`"steps": 3`), volume, zoom. It takes 1 × 2 cells and an axis of the joystick.
- `media_basic` has keys for music: play, stop, next, volume. For menus answered with digits there is `numpad_basic`, a small number pad; `rows` in `params` changes its keys.
- If the game only has "more" and "less" but also a reset, let a rotary switch set the state itself: `pos_2` on `key:Home, PageUp, PageUp`. Begin with the reset, so that the result is always the same.
- `"rest_mm": 10` on a throttle if the game drops something, such as matching speed, as soon as the thrust changes: the lever then ignores a trembling hand.
- A toggle switch is for actions that have a state. If one key toggles it in the game, use the channel `flip`; if "on" and "off" are separate, `up` and `down`.
- Two channels on one target work together: the one pressed harder wins. One channel on two targets presses both: this is how combinations are made (`LT` + `RT`).

### 4. Bind

```jsonc
{"channel": "stick.y", "target": "xbox:1:axis:LY", "invert": true}
{"channel": "throttle.value", "target": "xbox:1:axis:RT", "part": "+"}
```

A channel is the `id` of the control, a dot, and a name from `REFERENCE.md`.

**Signs**: `x`, `twist`, `steer`, `mini_x`: plus is right; `y`: plus is **towards you**; `mini_y`: plus is up; `throttle.value`: 0 towards you, 1 forward.

- On a gamepad plus on `LY` is up, so `stick.y` goes with `invert`: stick towards you = thumbstick down = nose up, unless inversion is on in the game. `mini_y` needs no inversion.
- `part` takes half of the travel: of an axis from its centre, of a throttle from its middle. This is the only way to bind an axis to a trigger or a button.
- An axis without `part` on a gamepad trigger keeps it half pressed at rest.
- Half an axis presses a button from 30 % of its travel.

### 5. Place

Coordinates are metres from the head of a seated player: `[right, up, back]`, so forward is a **negative** third number. `rotation` is in degrees, `[turn, tilt, roll]`; a positive tilt raises the far edge, that is, it turns the top of a button towards the eyes.

Places tried in the headset are in the templates:

| Control | Place | Rotation |
|---|---|---|
| Joystick | `[0.32, -0.53, -0.37]` | `[-5, 0, 0]` |
| Throttle (`throttle_basic`, or `throttle_flat` with the hand on top) | `[-0.38, -0.505, -0.375]` | `[0, 0, 0]` |
| Twin throttle (`throttle_twin`), for games with an axis for each engine: `left`, `right` | as the throttle | `[0, 0, 0]` |
| Mode lever (`mode_lever`, or `mode_lever_flat` with the hand on top) | as the throttle | `[0, 0, 0]` |
| Joystick from the floor, `stick_center` (not tried in the headset) | `[0, -0.88, -0.43]` | `[0, 0, 0]` |
| Collective (not tried in the headset) | `[-0.3, -0.74, -0.1]` | `[0, 0, 0]` |
| Handlebar, `handlebar_sport` (not tried in the headset) | `[0, -0.47, -0.52]` | `[0, 0, 0]` |
| Yoke (not tried in the headset) | `[0, -0.36, -0.42]` | `[0, 0, 0]` |
| Panel in the centre | `[0.03, -0.43, -0.415]` | `[-5, 55, 0]` |

- Put buttons, and any other control that belongs with them, on a `grid_panel`, `"panel": "id of the panel", "slot": [column, row]`: `[0, 0]` is the far left cell, and the `position` of the control does not matter then. A cell is 5 × 6.2 cm. Larger controls take several cells, the slot is their far left one; `REFERENCE.md` gives the sizes.
- To keep things together, use a `grid_panel` as a table: `"params": {"layout": "free", "width_cm": 95, "depth_cm": 40}`. A control on it has `"panel": "table", "place": [right, back, turn]`, in metres from the middle of the surface and degrees, instead of a slot; `position` does not matter then. Another `grid_panel`, with cells or free, with `"panel": "table", "edge": "far"` (or `left`, `right`, `near`) and `"angle": 45` is joined to the edge and makes a console that looks at the pilot (it stands on its own near edge; `"own_edge"` names another one); a `window_panel` is joined in the same way. `table.json` is an example.
- Do not go further than 60 cm from the shoulders. Between handles held by hand leave at least 16 cm. Do not cover the sight and the instruments: looking straight ahead is height 0.
- Make a panel for every group: weapons, targets, systems, radio, ship. `"params": {"label": "RADIO"}` writes its name on the bar of the panel. What is used in a fight goes near the throttle and in front, the rest to the side.
- `mfd_panel` has 20 keys `btn_1`… with names on its screen (`"marks"`): for pages of rare commands, in every game; `"middle": "open"` leaves only the frame, to go round a display in the cockpit of the game. `"cover": true` on a `toggle` and a `pull_handle` are for what must not happen by accident, `gear_lever` is for the landing gear.
- Colours: red for danger, yellow for menus, green for systems, blue for the ship. Labels of up to 5–6 capitals.
- `coffee_mug`, `drink_can`, `christmas_tree` and `mistletoe` are for the mood and have no channels. Only if the player asks for them.
- `"mode": "two-sided"` for a throttle whose middle is neutral: the lever holds there and rests there at first. If thrust runs from 0 to 100 %, `"mode": "one-sided"`: it holds at 0, 80 and 100 %; set `"detent_percent"` to where the afterburner of the game begins, and bind `throttle.value` without `part`.

### 6. Response

`"params": {"response": {"x": {"deadzone": 0.12, "curve": 2.0, "gain": 1.0, "out_min": 0.18}}}`

- `deadzone`: ignore movement around the centre; a hand trembles, 0.06–0.12. A joystick also has a centre lock, `centre_lock_deg` (normally off; 3° = 0.12 of the travel); the larger of the two applies.
- `curve`: above 1 it is finer near the centre: 1.5–2.
- `out_min`: jump over the dead zone of the game itself: a little less than that zone. For vJoy normally 0; it is better to remove the dead zone in the game. If nothing is known about the zone of the game, leave 0 and say so.

### 7. Check

```
build\bin\AnyCockpit-cli.exe --check "GAME/NAME"
build\bin\AnyCockpit-cli.exe --profile "GAME/NAME" --picture build\pictures\NAME
```

`--check` finds wrong channels and targets, misspelled fields, places out of reach, forgotten bindings. Exit code 1 means there is an error. Fix errors and warnings and read every note: "from several channels" and "free" may be intended, but may also be a mistake.

`--picture` draws the cockpit without a headset and without SteamVR: `pilot.png` looks down and forward, `up.png` up, `above.png` is a plan from above with forward at the top. Look at them: can the labels be read, does any control cover another, are the hands in the right place. Transparency is not shown in the pictures.

What cannot be checked this way: the directions of the axes in the game, comfort, the dead zone of the game. The player does that.

### 8. Write the note and report

The note is made after `blank/NOTES.md`. In the repository, the profile, the note as `README.md` and the settings file of the game go to `examples/GAME/`: only this goes to git. The program does not load profiles from there, only from `profiles/`. In the report to the player: what was done, what to turn on in the game, the order of starting, and a list of what to check in the headset, beginning with the directions of roll, pitch and yaw.

The profile loads by itself when AnyCockpit sees a program from `games`. The player's choice on the tab "Profile" comes first. From then on the player edits everything in the headset; saving loses the comments in the `.json`, so keep explanations in the `.md`.
