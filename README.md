# AnyCockpit

*[Русский](README.ru.md)*

A virtual cockpit on top of any SteamVR game: joystick, throttle, steering wheel, keyboard, buttons and switches that you take with your hands right in the headset. The game sees an ordinary vJoy joystick, a keyboard or an Xbox gamepad and knows nothing about AnyCockpit.

![Hologram and metal](docs/styles.png)

- **Controls**: desk and floor joysticks, two throttles, helicopter collective, car steering wheel and motorcycle handlebar, gear shifter, keyboard, buttons, toggle and rotary switches, sliders and panels for them. Any number, anywhere.
- **Everything is set up in the headset**: arrange, bind, tune the sensitivity, save a profile for each game.
- **Two styles**: a hologram in any colour, or solid controls of steel, aluminium, carbon, wood and brass and other materials. Any transparency, up to invisible.
- **A watch** on the wrist, if you like: the time and how long you have been flying.
- **Vibration and clicks**: your hand feels the stops, the detents and every press.
- **Leaves the game alone**: nothing is injected into it.
- **English and Russian** interface; another language takes one file.

Tested on a Quest 3 through Virtual Desktop and SteamVR. There are bindings for Valve Index and Steam Frame, but they have not been tried on those controllers.

> **Made with AI.** The code, models, profiles and documentation of AnyCockpit were written by the AI Claude (Anthropic) in Claude Code, on tasks from and under the direction of the author, who tested the program in the headset and in games.

## Installation

| You need | What for | Without it |
|---|---|---|
| Windows 10 or 11, SteamVR, a headset with controllers | everything | does not work |
| [vJoy 2.2.2](https://github.com/BrunnerInnovation/vJoy/releases), a driver | the virtual joystick: most profiles | the controls are there and keys work, but the game gets no joystick axes or buttons |
| [ViGEmBus](https://github.com/nefarius/ViGEmBus/releases), a driver | the virtual Xbox gamepad: only games that know nothing else, such as Ace Combat 8 | the same for gamepad profiles; the others do not need it |

The drivers are programs by others, they are not in the archive. ViGEmBus works, but its author has [ended its development](https://docs.nefarius.at/projects/ViGEm/End-of-Life/): there will be no updates. The window of AnyCockpit shows whether the drivers are ready.

1. Download `AnyCockpit-….zip` from Releases and unpack it into a folder that can be written to: not `Program Files`.
2. Install vJoy.
3. Start `AnyCockpit.exe`. If it says next to "vJoy joystick" that it needs devices 1 and 2, press "Set up". This replaces the present settings of these two devices.
4. Install ViGEmBus if AnyCockpit says that your profile needs it.
5. In the Developer section of the SteamVR settings turn on the experimental input capture by overlays. Everything works without it, but the game then also sees the buttons of the controllers.

The program is not signed, so Windows may warn you at the first start.

Unpack a new version over the old one: your profiles and settings stay. New ready profiles are added to yours at the next start; one that you have deleted does not come back.

## First flight

1. Start SteamVR, `AnyCockpit.exe` and the game, in any order. The game must run through SteamVR: AnyCockpit cannot be seen in games started through VDXR.
2. Choose a profile in the window. Some games have a ready one that loads by itself, see "Profiles and games".
3. Bring a hand to the joystick and squeeze the grip. While it is squeezed you hold the joystick, and the trigger and buttons of that hand are its buttons.
4. In the control settings of the game bind the axes and buttons of the vJoy joystick. If the game catches the wrong axis, the menu of AnyCockpit has "Send a signal in 3 s".
5. Is the cockpit in the wrong place? Press both thumbsticks for a second and it will stand in front of you.

### The window

<img src="docs/window.png" alt="The AnyCockpit window" width="700">

The window shows what works and what is missing, and changes the general settings: profile, style and material, gloves, watch, colour, transparency, vibration, sound. You see changes in the headset at once; "Save" writes them to the profile. Everything else is in the menu inside VR. The language is at the top right, normally that of Windows; in the headset it is changed on the tab "Profile". Closing the window closes AnyCockpit.

If something is wrong, turn on "Detailed log" or start `AnyCockpit.exe --log`: `logs\anycockpit.log` will also have the frame rate, lost controllers and grabs. Normally only starts, games, profiles and errors are written there. The logs of the last three runs stay beside it as `anycockpit.1.log` and so on. After a crash there is also a file `crash-….dmp`: send it together with the log. It holds the state of the program and the paths of its files, so the name of your Windows user may be in it.

## Controls

The grip decides whose buttons they are. Squeeze it near a control and the control is active: all buttons of that hand belong to it. The trigger of a free hand works AnyCockpit itself.

| Action | What it does |
|---|---|
| Squeeze the grip near a control (it lights up) | take it |
| Lean and twist the wrist on the joystick | roll, pitch, yaw; zero is the pose of the hand when it took hold |
| Move the hand on the throttle | thrust; stays where you let go |
| Trigger, A/X, B/Y and stick click, **while the grip is squeezed on a control** | buttons of that control |
| Thumbstick while the grip is squeezed | a small analogue stick on the handle (`mini_x`, `mini_y`); with `"params": {"ministick": "hat"}` a four-way hat |
| Short tap on the thumb rest while the grip is squeezed | one more button (`rest_tap`); resting the thumb is a separate signal `rest`, not bound by default |
| Trigger of a **free** hand pointed at a key, button or switch | press it |
| Touch from above with a finger | press it |
| Trigger of a free hand **with the finger at the lever of a toggle switch** (it lights up) | take the lever: move the hand away from you, towards you or to the middle, then let go. A middle that is only passed does not count |
| Shift, Ctrl, Alt | stay down until the next key; pressing them again cancels |
| Both stick clicks for 1 s with free hands | put the cockpit in front of you |

While you hold any control, AnyCockpit hides **both** controllers from the game: otherwise UEVR turns them into a gamepad and the game gets a second set of commands. When you hold nothing (in menus, for example), the game has the controllers again. `"hide_both_controllers": false` in the profile hides only the holding hand.

This is what the input capture from "Installation" is for.

### Floor joystick

"Add a control" → "Joystick", then "Properties" → "Model" → "from the floor": a long stick between the knees, as in an F/A-18. It leans with the movement of the whole hand, not the wrist: the grip stays under your palm, the stop is about 11 cm to the side. Yaw is the twist of the wrist, with a wide dead zone, because a hand turns a little by itself when it moves sideways. If you do not want it, leave `twist` unbound.

"Properties" → "Lean with" changes this for both joysticks: wrist or whole hand (`"lean": "wrist"` or `"hand"`). Set the height for your chair with "Height from the eyes" on the page of the control.

### Helicopter

Profile `helicopter`: the collective at the left hip and a floor joystick as the cyclic. Each can also be added on its own.

- **Collective**: take it with the left hand and pull it up. It turns about an axis behind the hand and stays where you let go. "Properties" → "Travel" is 28° normally, about 19 cm of the hand.
- **Cyclic**: in this profile it does not return to the centre ("Properties" → "Returns to centre" → "no", `"returns": false`). You can let go to press a button, and the next grab goes on from the same lean. A click marks the centre. If the game has a force trim that expects you to centre the stick, set it to "yes".
- **Pedals**: twist the cyclic, or move the thumbstick of the collective sideways. Both are on one axis, the stronger wins.
- In the game bind roll and pitch to X and Y, the collective to Z, the pedals to RZ. If the collective works the wrong way round, invert that axis in the game.

### Steering wheel

Profile `car`, or "Add a control" → "Steering wheel". Take the rim anywhere with the grip, with one hand or two, and shift your hands as you like. Two hands turn it together. Let go with both and it returns smoothly to the centre.

- **Pedals**: right trigger is gas, left trigger is brake, both smooth. They work while at least one hand is on the wheel or the gear shifter, also with the trigger of the free hand. So the ray does not press buttons then, only a finger does. If the other hand holds a joystick, for example, its trigger is a button of the joystick.
- **Buttons** of the two hands are separate: `wheel.left.lower`, `wheel.right.lower` and so on.
- **Properties**: travel from lock to lock (180–1080°, normally 540°; set the same in the game), return to centre, thumbsticks.

### Handlebar

"Add a control" → "Handlebar". Each hand takes its own grip. Steer with both hands or one; let go with both and it straightens.

- **Gas**: turn the right wrist towards you, as on a motorcycle. Zero is the pose of the hand when it took hold; letting go closes the throttle. The travel (normally 50°) is in "Properties".
- **Levers**: right trigger is the brake, left trigger the clutch. In the game you can also bind the rear brake to the left lever.
- **Properties** → "Gas" → "trigger": right trigger is gas, left trigger brake, as on the steering wheel.
- Channels: `steer`, `gas`, `brake`, `clutch`; the buttons of the hands are separate: `handlebar.right.lower` and so on.

### Gear shifter

Take the knob with the grip. The pattern is chosen in "Properties": 5, 6 or 7 gears and reverse, or sequential. The engaged gear is lit on the gate.

- **H pattern**: the gear stays engaged after you let go, and its button stays down all that time, as with a real shifter. A lever that was not pushed all the way returns to neutral, between 3rd and 4th.
- **Reverse** after another gear engages only if you pause in neutral for a moment: so 5-4 does not turn into 5-R. A dull thud means that the lever is blocked.
- **Sequential**: towards you is up, away from you is down.
- There is no clutch pedal: turn on the automatic clutch in the game. If you bind gears in the menu of a game, "Send a signal in 3 s" is easier: on its way the lever may touch the gear next to it.

## The menu in VR

<img src="docs/menu.png" alt="The AnyCockpit menu" width="400">

Turn the palm of your left hand to your face: a MENU button appears on the wrist. Press it with a finger of the right hand (the ray does not work on it), and the menu opens above the wrist. It stays in place, by the bar under it either hand carries it elsewhere with the grip, and either hand can press it: with a finger, or with the ray and the trigger. Close it with the cross, or just take hold of a control; next time it opens on the same page.

Four tabs are always at the top: **Cockpit** (arranging, new controls, the list of all of them), **Control** (everything about the selected one), **Look** (style, material, gloves, watch, colour, transparency, vibration, sound) and **Profile** (choosing, copies, the game, language). "Back", "Undo" and "Save" are always at the bottom.

"All controls" lists every panel with what stands on it. Long lists are scrolled with the thumbstick of a free hand, or by dragging the bar at the right with a finger or with the ray and the trigger.

- **Arrange controls**: the grip moves controls, the trigger selects them. They do not control the game meanwhile; the whole hand is busy with arranging.
- **Size** on the page of a control: 60 to 130 %. Buttons, switches, keyboards, wheels and shifters change as a whole, a panel together with everything on it. A joystick, throttle or collective keeps its handle, because it is as large as your controller: its base changes, and the travel of a throttle. Below about 75 % small buttons are hard to hit with a finger. In the profile: `"params": {"size": 0.8}`.
- **Add a control**: a new one gets free vJoy axes and buttons at once.
- **Rename** a control: letters appear in the menu, and the name changes on the control at once. On a rotary switch the arrows go on to the names of its marks. Up to 5–6 letters are read best, longer names get smaller. A stick or a throttle has no name plate, its name is seen only in the menu.
- **Bindings** of a control: an axis, a button, a key with Ctrl/Shift/Alt or a gamepad button. "Send a signal in 3 s" presses only this channel: in the meantime click the binding field in the menu of the game.
- **When** on the page of a binding: the action can depend on how another control stands. "Always" → a mark of a rotary switch, a position of a toggle switch or a button that stays down; then bind it as usual. So the hat picks enemies or cargo, whichever the switch shows. The page lists all the marks with what is bound to each. Deleting a control that others depend on asks first.
- **Rename** and **Delete** on the tab "Profile" are for the profile that is loaded. A deleted one moves to the folder `profiles\deleted` and can be put back from there.
- **Undo** takes changes back, **Save** writes the profile. Comments in the file are lost then; the former file stays next to it as `.json.bak`.

### Sensitivity and dead zones

The page of a control → "Sensitivity". Every axis of a joystick, wheel or thumbstick has its own values, with a graph beside them. You can take the control without closing the page: a dot on the graph shows what the game gets.

- **Dead zone**: how much movement around the centre is ignored.
- **Softness**: above 1, finer near the centre and steeper towards the edge.
- **Gain**: above 100 %, full travel comes before the stop; below, it is never reached.
- **Game threshold**: the value at which the signal starts beyond the dead zone. Needed if the game itself has a large dead zone: raise it until the aircraft answers the slightest movement but does not drift in the centre.

In the profile: `"params": {"response": {"x": {"deadzone": 0.06, "curve": 1.5, "gain": 1, "out_min": 0}}}`, axes `x`, `y`, `twist`, `steer`, `mini`.

### Detents

The **throttle** comes in two models, "Properties" → "Model": with an upright grip, or with the hand on top, palm down. They work alike; its place, settings and bindings stay.

A **throttle** has two modes, "Properties" → "Mode":

- **Two-sided**: the middle is zero, forward is thrust, back is braking or reverse. It holds in the middle, and the game gets exactly 50 % of the axis.
- **One-sided**: thrust from 0 at the back to 100 % at the front. It holds at 0, 80 and 100 %. Where the game begins the afterburner somewhere else, change "Detent at, %" (50–95).

In a detent the lever stands still, with a strong kick and a click on the way in and a light one on the way out. "Detent width" is normally 0.15 (about 1.2 cm to each side), 0 turns detents off. The marks beside the lever show the mode.

The mode changes the detents and where the lever rests at first; the axis always runs from end to end. If the throttle is split over two gamepad triggers, one-sided needs a new binding: bind its lever to one trigger as a whole.

The **joystick** can do the same, but this is off by default: "Properties" → "Centre lock", 3° for example. Roll, pitch and yaw lock separately. It does not add to the dead zone; the larger of the two applies.

In the profile: `"params": {"mode": "one-sided", "detent_percent": 80, "middle_zone": 0.15}` for the throttle, `"params": {"centre_lock_deg": 3}` for a joystick.

### Rotary switches

Take the knob with the grip and twist the wrist: every step is a click that is felt and heard. If the wrist has no more room, let go and take it again. **Press** it with the trigger while you hold it, with a tap of the finger, or by pointing at it and pulling the trigger. The trigger does not turn it.

- **Rotary switch**: 2 to 10 marks with names. Turn it to a mark, then press: each mark can have an action of its own (`press_1`, `press_2`…), so one switch replaces a row of buttons. `pos_1`, `pos_2`… are on for as long as it stands there, for games that know such switches.
- **Knob**: turns without end and takes one cell of a panel. Clockwise is `next`, back is `previous`: targets, menus, more and less.

"Properties" sets the number of marks, the turn per click, and which of the two it is. "Rename" gives the marks their names; in the profile: `"params": {"positions": 2, "marks": ["BOMB", "CARGO"]}`.

### Slider

"Add a control" → "Slider": a small axis for a panel, for trim, flaps, volume or zoom. Far from you is more, and it stays where you leave it. Touch it with a finger or the ray and it goes there; or bring a finger to the cap and pull the trigger, then it follows the hand from where it stands. The light beside the slot shows how far it is.

"Properties": "Holds in the middle" for trim, "Returns to middle" for something that is only pushed for a while, "Steps" for flaps: 3 stops at 0, 1/3, 2/3 and 1. In a profile the channel is `level`.

### Button panels

"Add a control" → "Button panel": a field that carries any other control, 4×2 cells for example. The number of columns (up to 12) and rows (up to 8) is in its "Properties".

- **Fill it**: "Add to the panel" puts new controls into free cells. A button, a switch or a knob takes one cell, larger ones take several: a slider 1×2, a rotary switch and a number pad 2×2, a joystick 3×3, a throttle 3×5, a keyboard 8×3. The menu shows the size; what has no room is greyed out, then add columns or rows. Bring an existing control to the panel with the grip and it settles in the nearest free place.
- **Move everything together**: take the bar at the near edge, or an empty cell. The bar can carry the name of the group: "Rename", or `"params": {"label": "RADIO"}` in the profile.
- **Take a control off**: carry it away with the grip, or "Take off the panel".
- "Copy with its buttons" repeats the whole group with bindings of its own. When a panel is deleted, its controls stay where they are.

In the profile these are the fields `"panel": "grid", "slot": [column, row]` of a control; the slot is its far left cell, and its position comes from there. For a model of your own, `"cells": [columns, rows]` in its `control.json` says how much it takes, and `"mount": [x, y, z]` which point of it stands in the middle of them; without them the size is estimated from `bounds`.

### Look

There are two styles, switched on the fly on the tab "Look" → "Controls": **hologram**, a dark base with glowing edges, and **solid**, whose edges light up near a hand. A solid cockpit has a material, chosen in the same place: steel, aluminium, carbon, olive, desert, wood and brass, white, racing.

![Materials](docs/materials.png)

"Main colour" and "Colour of the handles" on the same page paint the material in twelve ready colours or any other, by hue and brightness; the finish stays. "Original colour" takes the paint off. In the profile: `"material_colors": {"main": [0.6, 0.6, 0.6], "second": [0.45, 0.02, 0.015]}`. Another material comes in its own colours. A hologram has only the colour of the light.

"Backlight" on the same page is for the night: the higher it is, the darker the controls and the gloves, while letters, marks and edges shine in the colour of the light and warning buttons in their own (`backlight` in the profile, 0 to 1). A hologram shines by itself and has no such setting.

**Vibration of the game**, on the first page of Look when the profile has an Xbox gamepad: what the game sends to the gamepad is felt by the hand that holds a control. Clicks and stops of the cockpit break through it, so they stay clear. 0 turns it off. Games send nothing to a vJoy joystick this way.

A material of your own is one file, without building anything: copy `assets\materials\steel.json` and change it. The name of the file is the value of `material` in the profile. It gives a `color` and a `finish` (`metal`, `brushed`, `paint`, `rubber`, `carbon`, `wood`, `leather`) to the `body`, the `grip`, the mechanical `parts`, the `trim` and the dark `inset`.

"Colour of the light" has eight ready colours of the light and a smooth hue. Coloured buttons keep their own colour. Style, material and colour are kept in the profile (`style`, `material`, `color`), so every game can have its own.

![Gloves](docs/gloves.png)

"Gloves" on the tab "Look" dresses the hands, whatever the style: neutral ones for any cockpit, a pilot's, tactical ones with hard knuckles, a spacesuit whose lines shine in the colour of the profile, or bare hands that look like the controls. They are kept in the profile too (`gloves`).

They have a main and a second colour as well (`glove_colors`): the fabric, and what stands out on it.

A glove of your own is one file, without building anything: copy `assets\gloves\neutral.json` and change it. The name of the file is the value of `gloves`. Every zone of the hand has a `color`, a `finish` (`fabric`, `leather`, `hard`, `light`) and may stand out as a plate (`raise_mm`); `dye` says which of the two colours it takes (`main`, `second`, `none`); the zones are listed in the file, and those you leave out are not there. The shape of the hand comes from SteamVR.

On the tab "Look" you can put a watch on the left or the right wrist (`watch` in the profile: `off`, `left`, `right`). It shows the time and, below, how long the cockpit has been running. Turn the back of the hand to you to read it.

Transparency goes up to 100 % (`opacity` in the profile, 0 is invisible). Up to 50 % only the dark base of the hologram fades, beyond that the glowing lines do too; metal fades as a whole. Invisible controls still work and do not cover the cockpit of the game: you can put them right on the levers drawn in it. When a free hand reaches for them they show up (`reveal`, turned off on the same page). With the menu open and while arranging, everything is visible.

### Profiles and games

Your profiles are in the folder `profiles`. At the first start it is filled with the ready ones from `templates`; later only new ones are added. To get an original profile back, copy its `.json` from `templates` to `profiles`.

Ready sets: `hotas` (joystick and throttle), `hosas` (two joysticks: the right one is the first vJoy device, the left one the second), `xbox` (gamepad: the middle of the throttle is neutral, forward is the right trigger, back the left one), `helicopter` (collective and cyclic), `car` and `car-xbox` (steering wheel and gear shifter, for driving simulators and for games with a gamepad). On the tab "Profile" you can also start with an empty one.

While a game is running, "Copy for …" saves the current set under its name, and "Keep for …" ties the open profile to it. From then on it loads by itself as soon as AnyCockpit sees that game, unless there are unsaved changes. AnyCockpit itself is only started by hand.

Ready profiles for games are not in the archive but in the repository, in the folder [`examples`](examples): Ace Combat 8, EVERSPACE 2, Project Wingman, Fate of the Galaxy 2 and X Rebirth VR. For each there is a profile, a description of the controls and, if the game needs it, its settings file with the bindings already made. Put the `.json` that lies beside the description into `profiles`, and do with the settings file as the description says.

A profile can also name its games itself: `"games": ["AceCombat8.exe"]`. Your choice on the tab "Profile" comes first.

Which profile belongs to which game, and the last profile, are kept in `user.json`. With `--profile name` this does not apply.

## Profile files

- `profiles\hotas.json`: which controls there are, where (metres from the head: right, up, back) and what they are bound to. Another profile: `AnyCockpit.exe --profile name`. `"haptics"` is the strength of the vibration, from 0 (off) to 2, `"game_vibration"` that of the game (see Look), from 0 to 1, `"sound"` the volume of the clicks, from 0 to 1.
- Look: `"style": "hologram"` or `"metal"`, with it `"material": "steel"` or another file of `assets\materials`. Controls light up as a hand comes near and are brightest while in use. `"gloves": "neutral"`, `"flight"`, `"tactical"`, `"suit"` or `"plain"` (like the controls). `"watch": "left"`, `"right"` or `"off"`.
- Targets: `vjoy:1:axis:X` (X Y Z RX RY RZ SL0 SL1), `vjoy:1:button:5`, `key:LCtrl+G`, `key:Home, PageUp, PageUp` (one after the other), `xbox:1:axis:LX` (LX LY RX RY LT RT), `xbox:1:button:A`. `"invert": true` turns an axis round, `"part": "+"` or `"-"` takes only one half of it. `"when": "kind.pos_2"` lets it work only while that channel is on, so one switch can choose what another one does.

## How it is built

Hand → control (`IControl`) → named channels → bindings of the profile → output (`IOutput`).

- **A new model**: a folder in `assets\controls` with `control.json` and `model.glb`, no code. The moving part is the glTF node named in `moving_node`. No textures are needed: sharp edges glow by themselves, a saturated material keeps its colour, a grey one takes the colour of the hologram, and the lighter it is, the brighter the part. Materials go by four greys: 0.02 inset, 0.06 body and grip, 0.35 parts, 0.8 trim.
- **A new behaviour**: a class `IControl` and beside it its `Behavior`: settings, group in the menu, lines for the reference; then a line in `src\controls\factory.cpp`.
- **A new output**: a class `IOutput` and a line in `make_outputs()`.

Every control is drawn on its own stereo panel (`src\core\panel.h`), which SteamVR holds in its place in the world. The picture is drawn again only when the control has changed or when it would be off by more than a pixel because the head has moved (`src\vr\picture.h`); what is out of view is not drawn. Common projection overlays did not work out: SteamVR compensates them for the turning of the head but not for its shifting. The model of the hands is taken from the installed SteamVR.

### A profile for a new game

Everything needed is in [templates/README.md](templates/README.md): a guide, templates, a reference of controls and channels. In Claude Code opened in this folder it is one command: `/new-profile Name of the game`.

### Adding a language

Copy `assets\lang\ru.json` under the code of the language, `de.json` for example, fill in `name` and translate the right side of every line; `{}` is the place of a value, and their number must stay the same. `letters`, optional, are the keys for typing names: up to three rows of up to 12. After a restart the language is in the list. The headset draws the letters of the Windows fonts, up to about 800 different ones at a time; languages written from right to left or in joined letters, such as Arabic or Hindi, do not come out right. The texts in the code are English and go through `tr("…")` from `src\core\language.h`; a test finds the ones without a translation.

### Adding your own joystick

1. Copy the folder `assets\controls\stick_basic` under a new name, `stick_f16` for example. For a throttle, `throttle_basic` or `throttle_flat`.
2. Replace `model.glb` with a model from Blender: metres, +Y up, -Z away from the pilot, origin at the centre of the base. Name the moving part `handle`; the rest as you like.
3. In `control.json` adjust:
   - `name`: the name in the menu, in English; translations are in `assets\lang`;
   - `variant`: with `"variant_of": "stick_basic"` it is offered as one more model in the "Properties" of the joystick, under this short name; delete both lines for an entry of its own in "Add a control";
   - `bounds`: a sphere that the model fits into in any position, otherwise it is cut off;
   - `pivot`: the point around which the handle swings; for a throttle `travel` is the vector of its travel;
   - `grip`: where a hand takes hold and from how far;
   - `place`, optional: where to put a new one, metres from the head.
4. The buttons of the controller on the handle are optional. The block `head` says where in the model the controller itself is, and the nodes `trigger`, `lower`, `upper`, `ministick` and `rest` move and light up together with the real ones. The hand then sits exactly on the handle. Nodes ending in `_left` and `_right` are visible only for that hand. If you do not need the buttons, delete the block `head`.
5. Restart AnyCockpit: the model appears in "Add a control". Nothing has to be built again.

## Development

You need Visual Studio 2022 or its Build Tools with "Desktop development with C++". All libraries are in `third_party`.

- `build.bat` builds into `build\bin` and runs the tests. AnyCockpit must be closed.
- `tools\package.ps1` makes the archive for Releases. The folder `profiles` with your own profiles is not in it.
- `AnyCockpit-cli.exe --check NAME` tells what is wrong with a profile; `--profile NAME --picture FOLDER` shows it as the pilot sees it, without a headset.
- `AnyCockpit-cli.exe --desktop` is a window without a headset, the mouse moves the hand. `--script FOLDER` runs a scripted sequence with pictures, `--language CODE` in another language.
- `AnyCockpit-cli.exe --describe templates\REFERENCE.md` updates the reference after changes to controls; the tests will remind you.
- `AnyCockpit-cli.exe --mirror FILE` saves what SteamVR shows to each eye.
- `tools\assets` has the Python scripts that make the models and the controller bindings. They are needed only to change those: the results are already in `assets`.
- `tools\headless_vr.ps1` takes a picture through a separate SteamVR without a headset.

## Licence

[MIT](LICENSE): use, change and share it, keeping the text of the licence.

### Parts by others

In `third_party`, each under its own licence: [OpenVR](https://github.com/ValveSoftware/openvr), [ViGEmClient](https://github.com/nefarius/ViGEmClient), [cgltf](https://github.com/jkuhlmann/cgltf), [nlohmann/json](https://github.com/nlohmann/json), [doctest](https://github.com/doctest/doctest). The model of the hands is taken from the installed SteamVR and is not distributed with AnyCockpit. The drivers vJoy and ViGEmBus are installed separately.

AnyCockpit is not affiliated with Valve, Meta or the publishers of the games; the names belong to their owners.
