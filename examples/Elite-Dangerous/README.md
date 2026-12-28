# Elite Dangerous

Profile `ELITE.json`, program `EliteDangerous64.exe`, bindings of the game `game/AnyCockpit.4.2.binds`. The game sees two vJoy joysticks and a keyboard. For flying the ship; the SRV works with the same handles, walking on foot is not covered.

![The layout, seen from behind and above the pilot](layout.png)

The picture shows also what is hidden in the game. The joystick and the throttle are invisible: they stand where the cockpit of the game shows its own. To see them, or if your ship has them elsewhere, move them in the menu and lower their "Transparency".

## Set up once

1. vJoy needs devices 1 and 2, each with 8 axes and at least 32 buttons.
2. Copy `ELITE.json` into the folder `profiles` of AnyCockpit.
3. With the game closed, copy `AnyCockpit.4.2.binds` into `%LOCALAPPDATA%\Frontier Developments\Elite Dangerous\Options\Bindings`. It is a new file beside yours, nothing is overwritten.
4. In the game: Options, Controls, choose the preset `AnyCockpit`.

To undo it, choose your former preset there.

**If the game does not react**, or the handles work and the panels do not: the game tells the two joysticks apart by `DeviceIndex`, and the file is made for `0` = vJoy 1 and `1` = vJoy 2. Bind any action to a button of a panel in the menu of the game and look in the file which number it has written.

The keyboard is that of the game's own preset, with two differences: the menus are on the number pad (8 2 4 6, 5 select, 0 back, 7 and 9 tabs) instead of W A S D, Space and Backspace, and the keys of CREW are new.

## Controls

| Hand | Action |
|---|---|
| Joystick: lean, twist of the wrist | roll and pitch, yaw |
| Joystick: trigger, B, A | primary fire, secondary fire, next fire group |
| Joystick: stick click, tap | target ahead, highest threat |
| Joystick: hat | power: up engines, left systems, right weapons, down even |
| Joystick in menus | trigger select, B back, hat moves |
| Throttle: travel | the middle is zero, forward and back, as the lever in the game |
| Throttle: trigger | free |
| Throttle: X, Y | boost, next subsystem; in menus the tab before and after |
| Throttle: thumbstick, tap | thrusters sideways and up, next target |
| Throttle: stick click | the defence that DEF stands at |

The panels lie round the displays of the game.

| Panel | What is there |
|---|---|
| NAVIGATION, left above, by the messages, hidden | galaxy map, system map, FSS, COMMS and ROLE screens, CENTRE of the headset |
| TARGET, left | KIND and NEXT: turn to all, enemies or parts, then flip up for the next or down for the one before; AHEAD, highest THREAT, ASSIST: the target of your wingman |
| DRIVE, ahead of the throttle | JUMP: pull it for the hyperdrive; SUPER: supercruise; ROUTE: next system of the route |
| SENSORS, right of the joystick | RADAR range, COOL: heat sink, SILENT under a cover, MODE combat or analysis, ORBITS |
| SHIP, right | power: SYS, ENG, WEP up gives one more, down gives all it can take, RST evens out; LIGHT, NIGHT, FA OFF, SCOOP, GEAR |
| WEAPONS, ahead of the joystick | GROUP: turn it through the fire groups; GUNS; CHAFF, CELL; DEF: heat sink, chaff, shield cell or ECM, for the click of the throttle and for its own press |
| NAV SCREEN, SHIP SCREEN, at the sides | for the left and the right screen of the game: OPEN, TAB, LIST (turn, press selects), `<` `>`, SELECT, BACK. Left also DOCK: asks for landing. Right also DUMP under a cover: throws out **all** cargo |
| CREW, right | wingmen, orders to the fighter, orbit lines, Galnet, codex, friends, camera |
| Keyboard, in the middle; a second one left above, hidden | search in the galaxy map, messages and the rest |
| Media keys, near the joystick | music |

What is hidden lies over the screens of the game and appears when a free hand comes near ("Show near a hand: yes" in the menu).

AnyCockpit does not know the state of the game. FA OFF, SCOOP and SILENT are held while the switch is up, so they agree with the game. GEAR, GUNS, LIGHT, NIGHT and MODE send one press at each flip: if they no longer agree, only the position of the lever shows that.

DOCK presses a row of keys that opens the left screen and goes to the contacts. It takes the station at the top of the list and depends on the tab the screen was left at.

Not in the profile: multicrew roles, colonisation, on foot.

## Checked

- [x] `--check` without errors or warnings, pictures looked at
- [x] every vJoy button and axis of the profile is bound in the file of the game
- [x] in the game: the preset is accepted, both vJoy devices are told apart (December 2026)
- [ ] in the game: the throttle with its zero in the middle
- [ ] in the headset: direction of roll, pitch, yaw, thrusters, throttle, radar
- [x] in the headset: places of the panels
- [ ] in the headset: every button; DOCK; the rows of keys of SYS, ENG, WEP
