# AnyCockpit

*[Русский](README.ru.md)*

A virtual cockpit on top of any SteamVR game: joystick, throttle, steering wheel, keyboard, buttons and switches that you take with your hands right in the headset. The game sees an ordinary vJoy joystick, a keyboard or an Xbox gamepad and knows nothing about AnyCockpit.

![Hologram and metal](docs/styles.png)

- **Controls**: desk and floor joysticks, two throttles, a twin throttle for two engines, a mode lever with the thrust on its trigger, helicopter collective, aircraft yoke, car and racing wheels, motorcycle handlebars, gear shifter, handbrake, keyboard, buttons, toggle switches with safety covers, rotary switches, sliders, landing gear lever, pull handle, MFD displays with keys, panels of any size that join at an angle and carry everything, a window of the desktop. Any number, anywhere. And a mug of coffee.
- **Everything is set up in the headset**: arrange, bind, tune the sensitivity, save a profile for each game. Names, bindings and curves also with the mouse and the keyboard, in [the window](docs/MANUAL.md#the-editor-in-the-window).
- **Two styles**: a hologram in any colour, or solid controls of steel, aluminium, carbon, wood and brass and other materials. Any transparency, up to invisible.
- **A watch** on the wrist, if you like: the time and how long you have been flying.
- **Beside a real HOTAS**: the virtual handles [follow the real ones](docs/MANUAL.md#with-a-real-joystick-or-throttle), your hands work the switches. New, not tried in a headset yet.
- **Vibration and clicks**: your hand feels the stops, the detents and every press.
- **Leaves the game alone**: nothing is injected into it.
- **English and Russian** interface; another language takes one file.

![All controls](docs/controls.png)

Each of them close up is in the [manual](docs/MANUAL.md#all-controls).

Tested on a Quest 3 through Virtual Desktop and SteamVR. There are bindings for Valve Index and Steam Frame, and SteamVR translates those of the Quest for Pico, PS VR2 Sense, HP Reverb G2 and Vive Focus 3, but none of these controllers has been tried. On a Steam Frame the lower button of the D-pad is X, the other three are Y. Handles and wheels show the buttons of the controller that SteamVR reports: Quest, Pico 4, Index, Steam Frame or PS VR2 Sense; any other looks like the Quest one. Virtual Desktop reports Pico controllers as Quest ones. [Hands without controllers](docs/MANUAL.md#hands-without-controllers) are an experiment.

> **Made with AI.** The code, models, profiles and documentation of AnyCockpit were written by the AI Claude (Anthropic) in Claude Code, on tasks from and under the direction of the author, who tested the program in the headset and in games.

## Happy New Year!

A fresh AnyCockpit now opens with the template `festive`: a joystick and a throttle in red, green and gold, Santa's gloves, Christmas trees that sway as you steer, and a mug of coffee. For an ordinary day choose `hotas` in the window.

![The festive profile](docs/festive.png)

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

Unpack a new version over the old one: your profiles and settings stay.

## First flight

1. Start SteamVR, `AnyCockpit.exe` and the game, in any order. The game must run through SteamVR: AnyCockpit cannot be seen in games started through VDXR.
2. Choose a profile in the window; at the first start it is the template `festive`. Some games have a ready one that loads by itself, see [Profiles and games](docs/MANUAL.md#profiles-and-games).
3. Bring a hand to the joystick and squeeze the grip. While it is squeezed you hold the joystick, and the trigger and buttons of that hand are its buttons.
4. In the control settings of the game bind the axes and buttons of the vJoy joystick. If the game catches the wrong axis, the menu of AnyCockpit has "Send a signal in 3 s".
5. Is the cockpit in the wrong place? Press both thumbsticks for a second and it will stand in front of you.

## Profiles for games

Templates come with the program; change one and save it as your own profile, as many for a game as you like: joystick and throttle, also on a table, two joysticks, gamepad, helicopter, aircraft with a yoke, car, racing car, motorcycle, two starfighters, and a festive one. Ready ones for Ace Combat 8, Automobilista 2, Elite Dangerous, EVERSPACE 2, Project Wingman, Fate of the Galaxy 2 and X Rebirth VR are in the folder [`examples`](https://github.com/bobikotik/AnyCockpit/tree/main/examples), each with a description and, if the game needs it, its settings file.

For another game arrange and bind everything in the headset, or let an AI agent make the profile: in Claude Code opened in this folder it is `/new-profile Name of the game`. The [guide](templates/README.md) for it can be read by a person too.

## More

- [Manual](docs/MANUAL.md): the window, every control, the menu in VR, look, profile files.
- [Development](docs/DEVELOPMENT.md): building, how it works inside, adding models, controls and languages.
- Something is wrong? [Open an issue](https://github.com/bobikotik/AnyCockpit/issues) and attach the log, see [The window](docs/MANUAL.md#the-window).

## Licence

[MIT](LICENSE): use, change and share it, keeping the text of the licence.

### Parts by others

In `third_party`, each under its own licence: [OpenVR](https://github.com/ValveSoftware/openvr), [ViGEmClient](https://github.com/nefarius/ViGEmClient), [cgltf](https://github.com/jkuhlmann/cgltf), [nlohmann/json](https://github.com/nlohmann/json), [doctest](https://github.com/doctest/doctest). The model of the hands is taken from the installed SteamVR and is not distributed with AnyCockpit. The drivers vJoy and ViGEmBus are installed separately.

AnyCockpit is not affiliated with Valve, Meta or the publishers of the games; the names belong to their owners.
