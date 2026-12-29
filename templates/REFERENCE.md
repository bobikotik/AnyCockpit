# Reference: controls, channels, targets

Made by `AnyCockpit-cli.exe --describe templates\REFERENCE.md`, do not edit by hand.

The name of a channel is the `id` of the control, a dot and the name from the table: for a joystick with `"id": "stick"` roll is `stick.x`.
An axis runs from -1 to 1 and rests at 0, a slider from 0 to 1, a button is 0 or 1.
Every control has `size` in `params`: 0.6 to 2, normally 1; what has a handle for the hand is best at 1.3 at most. A joystick, throttle or collective keeps its handle, only the base and the way of a throttle change. Its base has `base_height` too, 0.1 (flat) to 1.5, and that of a throttle or a mode lever `base_length`, 0.5 to 1.5, which is also the length of the travel; normally 1. What stands on a panel has the size of the panel.

## `button_round` — Button

Pressed with a finger or the ray. Fits a cell of a panel. Lies within a sphere with a radius of 0.04 m.

| Channel | Kind | What it is |
|---|---|---|
| `press` | button | Press |

Settings in `params`:

- `latching` — Stays down: `false` (no), `true` (yes); normally `false`
- `color` — Colour: `[0.6,0.04,0.02]` (red), `[0.75,0.35,0.02]` (yellow), `[0.03,0.55,0.1]` (green), `[0.03,0.2,0.7]` (blue)
- `label` — short and in capitals: `"GEAR"`

## `christmas_tree` — Christmas tree

Pressed with a finger or the ray. Takes 2 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.13 m.

Settings in `params`:

- `swing_deg` — Swing, °: 0..45; normally `20`
- `lights` — Lights: `"twinkle"` (twinkling), `"on"` (on), `"off"` (off); normally `"twinkle"`; only with `"garland": true`

It has no channels: it sways when a joystick, a yoke, a wheel or a handlebar is moved, and when a finger flicks it.

## `coffee_mug` — Mug of coffee

Held by the hand. Takes 2 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.095 m.

Settings in `params`:

- `color` — Colour: `[0.6,0.04,0.02]` (red), `[0.75,0.35,0.02]` (yellow), `[0.03,0.55,0.1]` (green), `[0.03,0.2,0.7]` (blue)
- `label` — what is written on it: `"BEST PILOT"`. In the menu up to 24 letters; it is broken into lines and sized by itself

It has no channels: take it with the grip, let go and it returns to its holder.

## `collective_basic` — Collective

Held by the hand. Takes 3 × 8 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.39 m.

| Channel | Kind | What it is |
|---|---|---|
| `value` | slider | Lever |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `trigger` | button | Trigger |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `swing_deg` — Travel, °: 15..45; normally `28`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `initial` — where the lever stands at first: 0..1, 1 is up; normally `0`
- `rest_mm` — as for a throttle: 0..30; normally `0`
- `follows` — repeats a real joystick, see below; what can follow: `value`, `mini_x`, `mini_y`, `trigger`, `lower`, `upper`, `click`
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `mini` (0.12, 1.3, 1, 0)

## `drink_can` — Can of drink

Held by the hand. Takes 2 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.085 m.

Settings in `params`:

- `color` — Colour: `[0.6,0.04,0.02]` (red), `[0.75,0.35,0.02]` (yellow), `[0.03,0.55,0.1]` (green), `[0.03,0.2,0.7]` (blue)

It has no channels: take it with the grip, let go and it returns to its holder.

## `gear_lever` — Landing gear lever

Held by the hand. Pressed with the trigger of that hand, a finger or the ray. Its lever can be taken with the trigger and moved. Takes 1 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.085 m.

| Channel | Kind | What it is |
|---|---|---|
| `up` | button | Up / on |
| `middle` | button | Middle (with another setting) |
| `down` | button | Down / off |
| `flip` | button | Every flip |

Settings in `params`:

- `positions` — Positions: `2` (2), `3` (3); normally `2`
- `pulse` — Signal of a position: `false` (hold), `true` (pulse); normally `false`
- `label` — short and in capitals: `"GEAR"`

## `grid_panel` — Panel

Carries other controls, in cells or anywhere on it, and other panels are joined to its edges. Lies within a sphere with a radius of 0.157 m.

Settings in `params`:

- `layout` — Layout: `"cells"` (cells), `"free"` (anywhere); normally `"cells"`
- `columns` — Columns: 1..30; normally `4`; only with `"layout": "cells"`
- `rows` — Rows: 1..16; normally `2`; only with `"layout": "cells"`
- `width_cm` — Width, cm: 10..150; normally `60`; only with `"layout": "free"`
- `depth_cm` — Depth, cm: 10..100; normally `30`; only with `"layout": "free"`
- `label` — short and in capitals: `"GEAR"`

## `handbrake_basic` — Handbrake

Held by the hand. Takes 2 × 5 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.28 m.

| Channel | Kind | What it is |
|---|---|---|
| `value` | slider | Lever |
| `on` | button | Pulled |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `lower` | button | Button A/X (with another setting) |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `lock` — Lock: `true` (yes), `false` (no)
- `swing_deg` — Travel, °: 20..50; normally `35`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `lock` — `true`: it stays where it is let go, and goes down only while A/X is pressed; `false`: it falls when let go, and A/X is a button like the others
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `mini` (0.12, 1.3, 1, 0)

## `handlebar_basic` — Handlebar, wide

Held by the hand. Takes 4 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.37 m.

| Channel | Kind | What it is |
|---|---|---|
| `steer` | axis | Steering |
| `gas` | slider | Gas |
| `brake` | slider | Brake |
| `clutch` | slider | Clutch |
| `lean` | axis | Lean (with another setting) |
| `right.mini_x` | axis | R: Thumbstick: sideways (with another setting) |
| `right.mini_y` | axis | R: Thumbstick: up (with another setting) |
| `right.lower` | button | R: Button A/X |
| `right.upper` | button | R: Button B/Y |
| `right.click` | button | R: Stick click |
| `right.hat_up` | button | R: Hat up |
| `right.hat_right` | button | R: Hat right |
| `right.hat_down` | button | R: Hat down |
| `right.hat_left` | button | R: Hat left |
| `right.rest_tap` | button | R: Tap on the rest |
| `right.rest` | button | R: Thumb on the rest |
| `left.mini_x` | axis | L: Thumbstick: sideways (with another setting) |
| `left.mini_y` | axis | L: Thumbstick: up (with another setting) |
| `left.lower` | button | L: Button A/X |
| `left.upper` | button | L: Button B/Y |
| `left.click` | button | L: Stick click |
| `left.hat_up` | button | L: Hat up |
| `left.hat_right` | button | L: Hat right |
| `left.hat_down` | button | L: Hat down |
| `left.hat_left` | button | L: Hat left |
| `left.rest_tap` | button | L: Tap on the rest |
| `left.rest` | button | L: Thumb on the rest |

Settings in `params`:

- `range_deg` — Lock to lock, °: 30..110; normally `70`
- `throttle` — Gas: `"twist"` (twist grip), `"trigger"` (trigger); normally `"twist"`
- `throttle_deg` — Grip travel, °: 30..90; normally `50`
- `lean` — Lean in turns: `"off"` (off), `"steer"` (steers), `"both"` (steers with the bar), `"axis"` (own axis)
- `lean_deg` — Lean to a side, °: 10..45
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat); normally `"hat"`
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `steer` (0.04, 1.2, 1, 0), `gas` (0.05, 1, 1, 0)

## `handlebar_sport` — Handlebar

Held by the hand. Takes 4 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.35 m.

| Channel | Kind | What it is |
|---|---|---|
| `steer` | axis | Steering |
| `gas` | slider | Gas |
| `brake` | slider | Brake |
| `clutch` | slider | Clutch |
| `lean` | axis | Lean (with another setting) |
| `right.mini_x` | axis | R: Thumbstick: sideways (with another setting) |
| `right.mini_y` | axis | R: Thumbstick: up (with another setting) |
| `right.lower` | button | R: Button A/X |
| `right.upper` | button | R: Button B/Y |
| `right.click` | button | R: Stick click |
| `right.hat_up` | button | R: Hat up |
| `right.hat_right` | button | R: Hat right |
| `right.hat_down` | button | R: Hat down |
| `right.hat_left` | button | R: Hat left |
| `right.rest_tap` | button | R: Tap on the rest |
| `right.rest` | button | R: Thumb on the rest |
| `left.mini_x` | axis | L: Thumbstick: sideways (with another setting) |
| `left.mini_y` | axis | L: Thumbstick: up (with another setting) |
| `left.lower` | button | L: Button A/X |
| `left.upper` | button | L: Button B/Y |
| `left.click` | button | L: Stick click |
| `left.hat_up` | button | L: Hat up |
| `left.hat_right` | button | L: Hat right |
| `left.hat_down` | button | L: Hat down |
| `left.hat_left` | button | L: Hat left |
| `left.rest_tap` | button | L: Tap on the rest |
| `left.rest` | button | L: Thumb on the rest |

Settings in `params`:

- `range_deg` — Lock to lock, °: 30..110; normally `50`
- `throttle` — Gas: `"twist"` (twist grip), `"trigger"` (trigger); normally `"twist"`
- `throttle_deg` — Grip travel, °: 30..90; normally `40`
- `lean` — Lean in turns: `"off"` (off), `"steer"` (steers), `"both"` (steers with the bar), `"axis"` (own axis)
- `lean_deg` — Lean to a side, °: 10..45
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat); normally `"hat"`
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `steer` (0.03, 1.2, 1, 0), `gas` (0.05, 1, 1, 0)

## `keyboard_basic` — Keyboard

Pressed with a finger or the ray. Takes 8 × 3 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.21 m.

Every key is already bound to the same key, no `bindings` are needed.

## `knob_round` — Knob

Held by the hand. Pressed with the trigger of that hand, a finger or the ray. Fits a cell of a panel. Lies within a sphere with a radius of 0.045 m.

| Channel | Kind | What it is |
|---|---|---|
| `pos_1` | button | Mark 1 (with another setting) |
| `pos_2` | button | Mark 2 (with another setting) |
| `pos_3` | button | Mark 3 (with another setting) |
| `pos_4` | button | Mark 4 (with another setting) |
| `pos_5` | button | Mark 5 (with another setting) |
| `pos_6` | button | Mark 6 (with another setting) |
| `pos_7` | button | Mark 7 (with another setting) |
| `pos_8` | button | Mark 8 (with another setting) |
| `pos_9` | button | Mark 9 (with another setting) |
| `pos_10` | button | Mark 10 (with another setting) |
| `press` | button | Press |
| `next` | button | Click clockwise |
| `previous` | button | Click back |
| `press_1` | button | Press at mark 1 (with another setting) |
| `press_2` | button | Press at mark 2 (with another setting) |
| `press_3` | button | Press at mark 3 (with another setting) |
| `press_4` | button | Press at mark 4 (with another setting) |
| `press_5` | button | Press at mark 5 (with another setting) |
| `press_6` | button | Press at mark 6 (with another setting) |
| `press_7` | button | Press at mark 7 (with another setting) |
| `press_8` | button | Press at mark 8 (with another setting) |
| `press_9` | button | Press at mark 9 (with another setting) |
| `press_10` | button | Press at mark 10 (with another setting) |

Settings in `params`:

- `turn` — Turns: `"endless"` (without end), `"marks"` (between marks); normally `"endless"`
- `positions` — Marks: 2..10; normally `4`; only with `"turn": "marks"`
- `step_deg` — Turn per click, °: 15..45; normally `25`
- `label` — short and in capitals: `"GEAR"`
- `marks` — names of the marks, only for `selector_dial`: `["BOMB", "CARGO"]`; up to 6 capitals (4 with 9 or 10 marks, longer names get small), set `positions` to their number
- `initial` — the mark it stands at first: 1..10; normally `1`

## `media_basic` — Media keys

Pressed with a finger or the ray. Takes 2 × 1 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.06 m.

Every key is already bound to the same key, no `bindings` are needed.

## `mfd_panel` — MFD display

Shows a window of the desktop; its keys are pressed with a finger or the ray. Takes 4 × 3 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.14 m.

| Channel | Kind | What it is |
|---|---|---|
| `btn_1` | button | Key 1 |
| `btn_2` | button | Key 2 |
| `btn_3` | button | Key 3 |
| `btn_4` | button | Key 4 |
| `btn_5` | button | Key 5 |
| `btn_6` | button | Key 6 |
| `btn_7` | button | Key 7 |
| `btn_8` | button | Key 8 |
| `btn_9` | button | Key 9 |
| `btn_10` | button | Key 10 |
| `btn_11` | button | Key 11 |
| `btn_12` | button | Key 12 |
| `btn_13` | button | Key 13 |
| `btn_14` | button | Key 14 |
| `btn_15` | button | Key 15 |
| `btn_16` | button | Key 16 |
| `btn_17` | button | Key 17 |
| `btn_18` | button | Key 18 |
| `btn_19` | button | Key 19 |
| `btn_20` | button | Key 20 |

Settings in `params`:

- `middle` — Without a window: `"dark"` (dark), `"open"` (see-through); normally `"dark"`
- `part` — Part of the window: `"all"` (all), `"left"` (left half), `"right"` (right half); normally `"all"`
- `picture` — The window fills: `"fill"` (the display, edges cut off), `"whole"` (in full, with bars); normally `"fill"`
- `fps` — Pictures a second: `5` (5), `15` (15), `30` (30); normally `15`
- `label` — short and in capitals: `"GEAR"`
- `marks` — names of the keys, clockwise from the far left corner, five to a side; `""` for none: `["NAV", "MAP", "", "TGT"]`
- `window` — what is shown in the middle, as for `window_panel`; `""`: only `label` and the names

## `mistletoe` — Mistletoe

Pressed with a finger or the ray. Fits a cell of a panel. Lies within a sphere with a radius of 0.11 m.

Settings in `params`:

- `swing_deg` — Swing, °: 0..45; normally `25`

It has no channels: it sways when a joystick, a yoke, a wheel or a handlebar is moved, and when a finger flicks it.

## `mode_lever` — Mode lever

Held by the hand. Takes 3 × 5 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.22 m.

| Channel | Kind | What it is |
|---|---|---|
| `thrust` | axis | Thrust |
| `pos_1` | button | Mark 1 |
| `pos_2` | button | Mark 2 |
| `pos_3` | button | Mark 3 |
| `pos_4` | button | Mark 4 |
| `pos_5` | button | Mark 5 |
| `pos_6` | button | Mark 6 (with another setting) |
| `pos_7` | button | Mark 7 (with another setting) |
| `enter_1` | button | Arrival at mark 1 |
| `enter_2` | button | Arrival at mark 2 |
| `enter_3` | button | Arrival at mark 3 |
| `enter_4` | button | Arrival at mark 4 |
| `enter_5` | button | Arrival at mark 5 |
| `enter_6` | button | Arrival at mark 6 (with another setting) |
| `enter_7` | button | Arrival at mark 7 (with another setting) |
| `leave_1` | button | Leaving mark 1 |
| `leave_2` | button | Leaving mark 2 |
| `leave_3` | button | Leaving mark 3 |
| `leave_4` | button | Leaving mark 4 |
| `leave_5` | button | Leaving mark 5 |
| `leave_6` | button | Leaving mark 6 (with another setting) |
| `leave_7` | button | Leaving mark 7 (with another setting) |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `trigger` | button | Trigger (with another setting) |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `positions` — Positions: 2..7; normally `5`
- `thrust` — Thrust: `"held"` (while pulled), `"kept"` (stays); normally `"held"`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `places` — Place, %, a list with an entry for each position: 0..100
- `trigger` — Trigger, a list with an entry for each position: `"forward"` (normally), `"back"`, `"button"`
- `lever` — Holding, a list with an entry for each position: `"stays"` (normally), `"stiff"`, `"springs"`
- `marks` — names of the positions, the first is nearest to the player: `["REV", "NORM", "TURBO"]`; up to 6 capitals
- `initial` — the position it stands at first: 1..7; normally `1`
- `places` — the lever changes over a little past half of the way between two places, for a `stiff` one 2.5 cm later. At least 10 between two; normally evenly spread

With `"thrust": "kept"` the thrust stays at the deepest pull of the trigger; `lower` (A/X) takes it off and is no button then. It is also taken off when the lever goes to a position with another `trigger`. A `stiff` position needs a much stronger push, one that `springs` sends the lever back when it is let go. A position counts after the lever has stood there for 0.15 s, so those it is pushed through are not seen by the game. `pos_1`… are on all the time, `enter_1`… and `leave_1`… are short presses, for a game that toggles a mode with a key.
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `thrust` (0.05, 1, 1, 0), `mini` (0.12, 1.3, 1, 0)

## `mode_lever_flat` — Mode lever, hand on top

Held by the hand. Takes 3 × 5 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.22 m.

| Channel | Kind | What it is |
|---|---|---|
| `thrust` | axis | Thrust |
| `pos_1` | button | Mark 1 |
| `pos_2` | button | Mark 2 |
| `pos_3` | button | Mark 3 |
| `pos_4` | button | Mark 4 |
| `pos_5` | button | Mark 5 |
| `pos_6` | button | Mark 6 (with another setting) |
| `pos_7` | button | Mark 7 (with another setting) |
| `enter_1` | button | Arrival at mark 1 |
| `enter_2` | button | Arrival at mark 2 |
| `enter_3` | button | Arrival at mark 3 |
| `enter_4` | button | Arrival at mark 4 |
| `enter_5` | button | Arrival at mark 5 |
| `enter_6` | button | Arrival at mark 6 (with another setting) |
| `enter_7` | button | Arrival at mark 7 (with another setting) |
| `leave_1` | button | Leaving mark 1 |
| `leave_2` | button | Leaving mark 2 |
| `leave_3` | button | Leaving mark 3 |
| `leave_4` | button | Leaving mark 4 |
| `leave_5` | button | Leaving mark 5 |
| `leave_6` | button | Leaving mark 6 (with another setting) |
| `leave_7` | button | Leaving mark 7 (with another setting) |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `trigger` | button | Trigger (with another setting) |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `positions` — Positions: 2..7; normally `5`
- `thrust` — Thrust: `"held"` (while pulled), `"kept"` (stays); normally `"held"`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `places` — Place, %, a list with an entry for each position: 0..100
- `trigger` — Trigger, a list with an entry for each position: `"forward"` (normally), `"back"`, `"button"`
- `lever` — Holding, a list with an entry for each position: `"stays"` (normally), `"stiff"`, `"springs"`
- `marks` — names of the positions, the first is nearest to the player: `["REV", "NORM", "TURBO"]`; up to 6 capitals
- `initial` — the position it stands at first: 1..7; normally `1`
- `places` — the lever changes over a little past half of the way between two places, for a `stiff` one 2.5 cm later. At least 10 between two; normally evenly spread

With `"thrust": "kept"` the thrust stays at the deepest pull of the trigger; `lower` (A/X) takes it off and is no button then. It is also taken off when the lever goes to a position with another `trigger`. A `stiff` position needs a much stronger push, one that `springs` sends the lever back when it is let go. A position counts after the lever has stood there for 0.15 s, so those it is pushed through are not seen by the game. `pos_1`… are on all the time, `enter_1`… and `leave_1`… are short presses, for a game that toggles a mode with a key.
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `thrust` (0.05, 1, 1, 0), `mini` (0.12, 1.3, 1, 0)

## `numpad_basic` — Number pad

Pressed with a finger or the ray. Takes 2 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.07 m.

Every key is already bound to the same key, no `bindings` are needed.

## `pull_handle` — Pull handle

Held by the hand. Takes 2 × 1 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.095 m.

| Channel | Kind | What it is |
|---|---|---|
| `on` | button | Pulled |

Settings in `params`:

- `stays` — Let go: `false` (goes back), `true` (stays out); normally `false`
- `signal` — Signal: `"held"` (while out), `"once"` (once), `"three"` (three times); normally `"held"`
- `color` — Colour: `[0.6,0.04,0.02]` (red), `[0.75,0.35,0.02]` (yellow), `[0.03,0.55,0.1]` (green), `[0.03,0.2,0.7]` (blue)
- `label` — short and in capitals: `"GEAR"`

It counts from 85 % of its way of 7 cm. `"signal": "three"` presses three times in a row, for games that eject only then.

## `selector_dial` — Rotary switch

Held by the hand. Pressed with the trigger of that hand, a finger or the ray. Takes 2 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.09 m.

| Channel | Kind | What it is |
|---|---|---|
| `pos_1` | button | Mark 1 |
| `pos_2` | button | Mark 2 |
| `pos_3` | button | Mark 3 |
| `pos_4` | button | Mark 4 |
| `pos_5` | button | Mark 5 (with another setting) |
| `pos_6` | button | Mark 6 (with another setting) |
| `pos_7` | button | Mark 7 (with another setting) |
| `pos_8` | button | Mark 8 (with another setting) |
| `pos_9` | button | Mark 9 (with another setting) |
| `pos_10` | button | Mark 10 (with another setting) |
| `press` | button | Press |
| `next` | button | Click clockwise |
| `previous` | button | Click back |
| `press_1` | button | Press at mark 1 |
| `press_2` | button | Press at mark 2 |
| `press_3` | button | Press at mark 3 |
| `press_4` | button | Press at mark 4 |
| `press_5` | button | Press at mark 5 (with another setting) |
| `press_6` | button | Press at mark 6 (with another setting) |
| `press_7` | button | Press at mark 7 (with another setting) |
| `press_8` | button | Press at mark 8 (with another setting) |
| `press_9` | button | Press at mark 9 (with another setting) |
| `press_10` | button | Press at mark 10 (with another setting) |

Settings in `params`:

- `turn` — Turns: `"endless"` (without end), `"marks"` (between marks); normally `"marks"`
- `positions` — Marks: 2..10; normally `4`; only with `"turn": "marks"`
- `step_deg` — Turn per click, °: 15..45; normally `25`
- `label` — short and in capitals: `"GEAR"`
- `marks` — names of the marks, only for `selector_dial`: `["BOMB", "CARGO"]`; up to 6 capitals (4 with 9 or 10 marks, longer names get small), set `positions` to their number
- `initial` — the mark it stands at first: 1..10; normally `1`

## `shifter_basic` — Gear shifter

Held by the hand. Takes 3 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.2 m.

| Channel | Kind | What it is |
|---|---|---|
| `gear_1` | button | 1st gear |
| `gear_2` | button | 2nd gear |
| `gear_3` | button | 3rd gear |
| `gear_4` | button | 4th gear |
| `gear_5` | button | 5th gear |
| `gear_6` | button | 6th gear |
| `gear_7` | button | 7th gear (with another setting) |
| `gear_r` | button | Reverse |
| `shift_up` | button | Shift up (with another setting) |
| `shift_down` | button | Shift down (with another setting) |
| `mini_x` | axis | Thumbstick: sideways (with another setting) |
| `mini_y` | axis | Thumbstick: up (with another setting) |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up |
| `hat_right` | button | Hat right |
| `hat_down` | button | Hat down |
| `hat_left` | button | Hat left |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `gate` — Pattern: `"5"` (5 + R), `"6"` (6 + R), `"7"` (7 + R), `"sequential"` (sequential); normally `"6"`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat); normally `"hat"`

## `slider_panel` — Slider

Pressed with a finger or the ray. Its lever can be taken with the trigger and moved. Takes 1 × 2 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.068 m.

| Channel | Kind | What it is |
|---|---|---|
| `level` | slider | Level |

Settings in `params`:

- `middle` — Holds in the middle: `false` (no), `true` (yes); normally `false`
- `spring` — Returns to middle: `false` (no), `true` (yes); normally `false`
- `steps` — Steps: 0..10; normally `0`
- `label` — short and in capitals: `"GEAR"`
- `steps` — 0 is smooth; 3 stops at 0, 1/3, 2/3 and 1, for flaps
- `initial` — where it stands at first: 0..1; normally in the middle with `middle` or `spring`, otherwise `0`

## `stick_basic` — Joystick

Held by the hand. Takes 3 × 3 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.22 m.

| Channel | Kind | What it is |
|---|---|---|
| `x` | axis | Roll |
| `y` | axis | Pitch |
| `twist` | axis | Yaw |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `trigger` | button | Trigger |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `lean` — Lean with: `"wrist"` (wrist), `"hand"` (whole hand); normally `"wrist"`
- `range_deg` — Full lean, °: 10..45; normally `25`
- `twist_range_deg` — Full twist, °: 10..60; normally `30`
- `centre_lock_deg` — Centre lock, °: 0..8; normally `0`
- `returns` — Returns to centre: `true` (yes), `false` (no)
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `follows` — repeats a real joystick, see below; what can follow: `x`, `y`, `twist`, `mini_x`, `mini_y`, `trigger`, `lower`, `upper`, `click`
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `x` (0.06, 1.5, 1, 0), `y` (0.06, 1.5, 1, 0), `twist` (0.06, 1.5, 1, 0), `mini` (0.12, 1.3, 1, 0)

## `stick_center` — Floor joystick

Held by the hand. Takes 4 × 3 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.33 m.

| Channel | Kind | What it is |
|---|---|---|
| `x` | axis | Roll |
| `y` | axis | Pitch |
| `twist` | axis | Yaw |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `trigger` | button | Trigger |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `lean` — Lean with: `"wrist"` (wrist), `"hand"` (whole hand); normally `"hand"`
- `range_deg` — Full lean, °: 10..45; normally `15`
- `twist_range_deg` — Full twist, °: 10..60; normally `35`
- `centre_lock_deg` — Centre lock, °: 0..8; normally `0`
- `returns` — Returns to centre: `true` (yes), `false` (no)
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `follows` — repeats a real joystick, see below; what can follow: `x`, `y`, `twist`, `mini_x`, `mini_y`, `trigger`, `lower`, `upper`, `click`
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `x` (0.06, 1.5, 1, 0), `y` (0.06, 1.5, 1, 0), `twist` (0.25, 1.5, 1, 0), `mini` (0.12, 1.3, 1, 0)

## `throttle_basic` — Throttle

Held by the hand. Takes 3 × 5 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.22 m.

| Channel | Kind | What it is |
|---|---|---|
| `value` | slider | Lever |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `trigger` | button | Trigger |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `mode` — Mode: `"two-sided"` (two-sided), `"one-sided"` (one-sided)
- `detent_percent` — Detent at, %: 50..95; normally `80`; only with `"mode": "one-sided"`
- `middle_zone` — Detent width: 0..0.4; normally `0.15`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `initial` — where the lever stands at first: 0..1; normally in the middle with `"mode": "two-sided"`, otherwise `0`
- `rest_mm` — a lever that stands still moves only after a push of so many millimetres, so that a trembling hand does not change the thrust: 0..30; normally `0`
- `follows` — repeats a real joystick, see below; what can follow: `value`, `mini_x`, `mini_y`, `trigger`, `lower`, `upper`, `click`
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `mini` (0.12, 1.3, 1, 0)

## `throttle_flat` — Throttle, hand on top

Held by the hand. Takes 3 × 5 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.22 m.

| Channel | Kind | What it is |
|---|---|---|
| `value` | slider | Lever |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `trigger` | button | Trigger |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `mode` — Mode: `"two-sided"` (two-sided), `"one-sided"` (one-sided)
- `detent_percent` — Detent at, %: 50..95; normally `80`; only with `"mode": "one-sided"`
- `middle_zone` — Detent width: 0..0.4; normally `0.15`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `initial` — where the lever stands at first: 0..1; normally in the middle with `"mode": "two-sided"`, otherwise `0`
- `rest_mm` — a lever that stands still moves only after a push of so many millimetres, so that a trembling hand does not change the thrust: 0..30; normally `0`
- `follows` — repeats a real joystick, see below; what can follow: `value`, `mini_x`, `mini_y`, `trigger`, `lower`, `upper`, `click`
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `mini` (0.12, 1.3, 1, 0)

## `throttle_twin` — Twin throttle

Held by the hand. Pressed with the trigger of that hand, a finger or the ray. Its lever can be taken with the trigger and moved. Takes 3 × 6 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.225 m.

| Channel | Kind | What it is |
|---|---|---|
| `left` | slider | Left lever |
| `right` | slider | Right lever |
| `mini_x` | axis | Thumbstick: sideways |
| `mini_y` | axis | Thumbstick: up |
| `trigger` | button | Trigger |
| `lower` | button | Button A/X |
| `upper` | button | Button B/Y |
| `click` | button | Stick click |
| `hat_up` | button | Hat up (with another setting) |
| `hat_right` | button | Hat right (with another setting) |
| `hat_down` | button | Hat down (with another setting) |
| `hat_left` | button | Hat left (with another setting) |
| `rest_tap` | button | Tap on the rest |
| `rest` | button | Thumb on the rest |

Settings in `params`:

- `levers` — Hand takes at first: `"both"` (both), `"left"` (left), `"right"` (right)
- `slide` — Hand chooses sideways: `true` (yes), `false` (no)
- `handle_deg` — Handle turned, °: 0..90; normally `60`
- `mode` — Mode: `"two-sided"` (two-sided), `"one-sided"` (one-sided)
- `detent_percent` — Detent at, %: 50..95; normally `80`; only with `"mode": "one-sided"`
- `middle_zone` — Detent width: 0..0.4; normally `0.15`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat)
- `initial` — where both levers stand at first: 0..1; normally in the middle with `"mode": "two-sided"`, otherwise `0`
- `rest_mm` — as for a throttle: 0..30; normally `0`

The switch at its near end says which lever the hand takes: L, L+R or R. The hand that holds the handle chooses as well: 2.5 cm to the side is the next one. The buttons are the same for all. If the levers are not level, L+R moves the one that was moved last until it meets the other, then both.
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `mini` (0.12, 1.3, 1, 0)

## `toggle` — Toggle switch

Pressed with a finger or the ray. Its lever can be taken with the trigger and moved. Fits a cell of a panel. Lies within a sphere with a radius of 0.045 m.

| Channel | Kind | What it is |
|---|---|---|
| `up` | button | Up / on |
| `middle` | button | Middle (with another setting) |
| `down` | button | Down / off |
| `flip` | button | Every flip |
| `cover` | button | Cover open (with another setting) |

Settings in `params`:

- `positions` — Positions: `2` (2), `3` (3); normally `2`
- `pulse` — Signal of a position: `false` (hold), `true` (pulse); normally `false`
- `spring` — Returns to middle: `false` (no), `true` (yes); normally `false`
- `cover` — Safety cover: `false` (no), `true` (yes); normally `false`
- `cover_closes` — Cover closes: `false` (by hand), `true` (by itself); only with `"cover": true`
- `label` — short and in capitals: `"GEAR"`

## `wheel_basic` — Steering wheel

Held by the hand. Takes 4 × 3 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.27 m.

| Channel | Kind | What it is |
|---|---|---|
| `steer` | axis | Steering |
| `gas` | slider | Gas |
| `brake` | slider | Brake |
| `right.mini_x` | axis | R: Thumbstick: sideways (with another setting) |
| `right.mini_y` | axis | R: Thumbstick: up (with another setting) |
| `right.lower` | button | R: Button A/X |
| `right.upper` | button | R: Button B/Y |
| `right.click` | button | R: Stick click |
| `right.hat_up` | button | R: Hat up |
| `right.hat_right` | button | R: Hat right |
| `right.hat_down` | button | R: Hat down |
| `right.hat_left` | button | R: Hat left |
| `right.rest_tap` | button | R: Tap on the rest |
| `right.rest` | button | R: Thumb on the rest |
| `left.mini_x` | axis | L: Thumbstick: sideways (with another setting) |
| `left.mini_y` | axis | L: Thumbstick: up (with another setting) |
| `left.lower` | button | L: Button A/X |
| `left.upper` | button | L: Button B/Y |
| `left.click` | button | L: Stick click |
| `left.hat_up` | button | L: Hat up |
| `left.hat_right` | button | L: Hat right |
| `left.hat_down` | button | L: Hat down |
| `left.hat_left` | button | L: Hat left |
| `left.rest_tap` | button | L: Tap on the rest |
| `left.rest` | button | L: Thumb on the rest |

Settings in `params`:

- `range_deg` — Lock to lock, °: 180..1080; normally `540`
- `returns` — Returns to centre: `true` (yes), `false` (no); normally `true`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat); normally `"hat"`
- `held`: `"rim"`, the hands may take it anywhere and slide; `"sides"`, each hand has its own grip and stays on it. It belongs to the model.
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `steer` (0, 1, 1, 0)

## `wheel_formula` — Steering wheel, racing

Held by the hand. Takes 4 × 3 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.25 m.

| Channel | Kind | What it is |
|---|---|---|
| `steer` | axis | Steering |
| `gas` | slider | Gas |
| `brake` | slider | Brake |
| `right.mini_x` | axis | R: Thumbstick: sideways (with another setting) |
| `right.mini_y` | axis | R: Thumbstick: up (with another setting) |
| `right.lower` | button | R: Button A/X |
| `right.upper` | button | R: Button B/Y |
| `right.click` | button | R: Stick click |
| `right.hat_up` | button | R: Hat up |
| `right.hat_right` | button | R: Hat right |
| `right.hat_down` | button | R: Hat down |
| `right.hat_left` | button | R: Hat left |
| `right.rest_tap` | button | R: Tap on the rest |
| `right.rest` | button | R: Thumb on the rest |
| `left.mini_x` | axis | L: Thumbstick: sideways (with another setting) |
| `left.mini_y` | axis | L: Thumbstick: up (with another setting) |
| `left.lower` | button | L: Button A/X |
| `left.upper` | button | L: Button B/Y |
| `left.click` | button | L: Stick click |
| `left.hat_up` | button | L: Hat up |
| `left.hat_right` | button | L: Hat right |
| `left.hat_down` | button | L: Hat down |
| `left.hat_left` | button | L: Hat left |
| `left.rest_tap` | button | L: Tap on the rest |
| `left.rest` | button | L: Thumb on the rest |

Settings in `params`:

- `range_deg` — Lock to lock, °: 180..1080; normally `270`
- `returns` — Returns to centre: `true` (yes), `false` (no); normally `true`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat); normally `"hat"`
- `held`: `"rim"`, the hands may take it anywhere and slide; `"sides"`, each hand has its own grip and stays on it. It belongs to the model.
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `steer` (0, 1, 1, 0)

## `window_panel` — Desktop window

Shows a window of the desktop, only to look at. Lies within a sphere with a radius of 0.309 m.

Settings in `params`:

- `width` — Width, m: 0.2..1.6; normally `0.5`
- `shape` — Shape: `"auto"` (Auto), `"16:9"` (16:9), `"21:9"` (21:9), `"4:3"` (4:3), `"1:1"` (1:1), `"9:16"` (9:16); normally `"auto"`
- `fps` — Pictures a second: `5` (5), `15` (15), `30` (30); normally `15`
- `window` — what is shown: the program that the window belongs to, `"Discord.exe"`, or a whole screen, `"screen:1"`. The shape `auto` is that of the window, and `width` its longer side; another one leaves dark bars.

## `yoke_basic` — Yoke

Held by the hand. Takes 4 × 3 cells of a panel; its slot is the far left one. Lies within a sphere with a radius of 0.29 m.

| Channel | Kind | What it is |
|---|---|---|
| `x` | axis | Roll |
| `y` | axis | Pitch |
| `rudder` | axis | Rudder (with another setting) |
| `right.mini_x` | axis | R: Thumbstick: sideways (with another setting) |
| `right.mini_y` | axis | R: Thumbstick: up (with another setting) |
| `right.trigger` | button | R: Trigger |
| `right.lower` | button | R: Button A/X |
| `right.upper` | button | R: Button B/Y |
| `right.click` | button | R: Stick click |
| `right.hat_up` | button | R: Hat up |
| `right.hat_right` | button | R: Hat right |
| `right.hat_down` | button | R: Hat down |
| `right.hat_left` | button | R: Hat left |
| `right.rest_tap` | button | R: Tap on the rest |
| `right.rest` | button | R: Thumb on the rest |
| `left.mini_x` | axis | L: Thumbstick: sideways (with another setting) |
| `left.mini_y` | axis | L: Thumbstick: up (with another setting) |
| `left.trigger` | button | L: Trigger |
| `left.lower` | button | L: Button A/X |
| `left.upper` | button | L: Button B/Y |
| `left.click` | button | L: Stick click |
| `left.hat_up` | button | L: Hat up |
| `left.hat_right` | button | L: Hat right |
| `left.hat_down` | button | L: Hat down |
| `left.hat_left` | button | L: Hat left |
| `left.rest_tap` | button | L: Tap on the rest |
| `left.rest` | button | L: Thumb on the rest |

Settings in `params`:

- `range_deg` — Stop to stop, °: 90..270; normally `180`
- `travel_cm` — Push and pull, cm: 8..16; normally `14`
- `returns` — Returns to centre: `true` (yes), `false` (no); normally `true`
- `triggers` — Triggers: `"buttons"` (buttons), `"rudder"` (rudder); normally `"buttons"`
- `ministick` — Thumbstick: `"axis"` (axis), `"hat"` (hat); normally `"hat"`
- `follows` — repeats a real joystick, see below; what can follow: `x`, `y`
- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values: `x` (0.04, 1.2, 1, 0), `y` (0.04, 1.2, 1, 0)

## A real joystick (`follows`)

A joystick, throttle, collective or yoke of the cockpit can repeat a real one. Then the game gets nothing from it, no hand takes it, and its `bindings` rest. It is easiest set in the menu, by moving the real one. In `params`:

```json
"follows": {"x": {"device": "Name in Windows", "axis": "X"}, "y": {"device": "Name in Windows", "axis": "Y", "invert": true}, "trigger": {"device": "Name in Windows", "button": 1}}
```

Axes: `X` `Y` `Z` `RX` `RY` `RZ` `SL0` `SL1`, buttons from 1. `id` is written by the menu and tells two devices of one name apart. `"travel": 0.6` beside them: the real lever goes 60 % of the way of this one. `seat` is written by "Put it into my hand": the place of the player's head then, so that the control stays with the real one when the cockpit is moved. `AnyCockpit-cli.exe --joysticks` names the connected ones.

## Targets (`target`)

| Kind | Example | Allowed |
|---|---|---|
| Joystick axis | `vjoy:1:axis:X` | devices 1 and 2, eight axes |
| Joystick button | `vjoy:1:button:5` | devices 1 and 2, buttons 1..128 |
| Gamepad axis | `xbox:1:axis:LX` | LX, RX: + right; LY, RY: + up; LT, RT: -1 released, 1 pressed |
| Gamepad button | `xbox:1:button:A` | |
| Keys | `key:LCtrl+G` | a combination is joined with plus signs |
| Keys in a row | `key:Home, PageUp, PageUp` | separated by commas, up to 0.1 s each; sent once when the channel comes on, not when the profile loads |

Two controls can work as a pair: with `"when": "kind.pos_2"` a binding works only while that channel is on. So a rotary switch chooses what the switch beside it does:

```json
{"channel": "step.up", "target": "key:H", "when": "kind.pos_1"},
{"channel": "step.up", "target": "key:Y", "when": "kind.pos_2"}
```

vJoy axes: `X` `Y` `Z` `RX` `RY` `RZ` `SL0` `SL1`

Xbox axes: `LX` `LY` `RX` `RY` `LT` `RT`

Xbox buttons: `A` `B` `X` `Y` `LB` `RB` `LS` `RS` `START` `BACK` `UP` `DOWN` `LEFT` `RIGHT`

Keys: `A` `B` `C` `D` `E` `F` `G` `H` `I` `J` `K` `L` `M` `N` `O` `P` `Q` `R` `S` `T` `U` `V` `W` `X` `Y` `Z` `1` `2` `3` `4` `5` `6` `7` `8` `9` `0` `F1` `F2` `F3` `F4` `F5` `F6` `F7` `F8` `F9` `F10` `F11` `F12` `Space` `Enter` `Esc` `Tab` `Backspace` `Up` `Down` `Left` `Right` `Insert` `Delete` `Home` `End` `PageUp` `PageDown` `LShift` `LCtrl` `LAlt` `RShift` `RCtrl` `RAlt` `CapsLock` `minus` `equals` `lbracket` `rbracket` `backslash` `semicolon` `apostrophe` `comma` `period` `slash` `grave` `Num0` `Num1` `Num2` `Num3` `Num4` `Num5` `Num6` `Num7` `Num8` `Num9` `NumPlus` `NumMinus` `NumMultiply` `NumDivide` `NumPeriod` `NumEnter` `MediaPlay` `MediaStop` `MediaPrevious` `MediaNext` `VolumeMute` `VolumeDown` `VolumeUp`
