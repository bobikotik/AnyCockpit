# AnyCockpit: manual

*[Русский](MANUAL.ru.md)* · [Installation and first flight](../README.md)

## The window

<img src="window.png" alt="The AnyCockpit window" width="700">

The window shows what works and what is missing, and changes the general settings: profile, style and material, gloves, watch, colour, transparency, vibration, sound. You see changes in the headset at once; "Save" writes them to the profile. Everything else is in the menu inside VR. The language is at the top right, normally that of Windows; in the headset it is changed on the tab "Settings". Closing the window closes AnyCockpit.

If something is wrong, turn on "Detailed log" or start `AnyCockpit.exe --log`: `logs\anycockpit.log` will also have the frame rate, lost controllers and grabs. Normally only starts, games, profiles and errors are written there. The logs of the last three runs stay beside it as `anycockpit.1.log` and so on. After a crash there is also a file `crash-….dmp`: send it together with the log. It holds the state of the program and the paths of its files, so the name of your Windows user may be in it.

### The editor in the window

<img src="editor.png" alt="The tab Editor" width="800">

The tab "Editor" shows the open profile laid out flat, with what every control sends: for what is awkward to do in the headset. It works without SteamVR too. Drag the drawing with the mouse, zoom with the wheel; "Show all" brings everything back. From afar only names are shown.

**Adding.** While nothing is chosen (click an empty place or "Add a control"), everything there is stands at the right. Drag it onto the drawing: into a cell of a panel, anywhere on a panel without cells, a panel to the edge of another one, or to an empty place, where it stands on its own. What would happen is shown on the way, red means there is no place. A click puts it where it usually goes. It is bound to free axes and buttons at once.

**Moving.** What is on a panel can be dragged to another cell or panel, or off it; two of the same size change places. What stands on its own can be dragged onto a panel.

**Changing.** Click a control, and at the right you can change its name and the names of its positions, its model, material and properties, its bindings and the curves of its axes. To bind, click what is bound now, then "Press a key" and the key, also with Ctrl, Shift or Alt; or choose an axis or a button from the lists, which say what is taken and by which control. "Copy" and "Delete" (also the key Delete) are at the end. "Undo" (Ctrl+Z) takes back step by step, "Save" writes the profile. "Save as a picture..." makes a PNG of the whole cockpit with all its bindings, a cheat sheet for the desk. If the headset is on, the changes are seen there at once.

Where things stand is not to scale here: a new control comes roughly in that direction, and its exact place is found in the headset. Bindings that depend on another control are shown and can be changed; new ones are made in the [menu](#the-menu-in-vr).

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

This is what the input capture from the [installation](../README.md#installation) is for.

### Hands without controllers

Experimental, not tried in a headset yet. A headset that sees your bare hands, such as a Quest, can pass them to SteamVR: turn hand tracking on in the headset and let Virtual Desktop or Steam Link forward it. Put the controllers down and AnyCockpit takes the hands.

| Hand | Instead of |
|---|---|
| Fist at a control | the grip: take it and move it |
| In the fist stretch the index finger, then bend it | the trigger. A fist closed at once does not pull it |
| Pinch with thumb and index finger, other fingers loose | the trigger of a free hand: press what the ray points at, take the lever of a switch |
| Touch with the index finger | press a button, a key or a line of the menu |

There is no A/B, X/Y, thumbstick, thumb rest or vibration: put those commands on a panel. "Put the cockpit in front of me" is in the menu and in the window. The hands work only while the cameras see them. A hand that is lost holds its control for 0.8 s and then lets go. For a fight take the controllers; hands do for a calm flight, or for panels beside a real joystick.

### With a real joystick or throttle

Not tried in a headset yet. You fly with a real HOTAS and use the cockpit for everything else: a virtual joystick, throttle, collective or yoke can repeat the real one, so that you see your hands on it.

1. In the menu: the control → "Bindings" → "Follow a real joystick or throttle".
2. Choose a line, "Roll" for example, and do what the menu asks: lean the real stick to the right. Its axis and direction are found by themselves. The buttons on the handle light up with the real ones.
3. If a real throttle goes less far, shorten the "Travel" on the same page. The angles of a joystick are in "Properties".

4. Lay one hand on the real handle and press "Put it into my hand" with the other. The virtual handle comes into the palm. Correct height, tilt and rotation on the page of the control or with "Arrange controls". From then on it stays there: "Put the cockpit in front of me" moves only the rest. If the room itself has shifted, after a restart of the headset for example, put it into the hand again.

A hand on the real handle works nothing in the cockpit: no fist, pinch or ray, and the game does not get them either. Take it away by a palm's width and it works switches again. While you arrange controls this does not hold, so keep the hand off the handle then.

The game gets the real joystick directly, as without AnyCockpit. The control that follows sends nothing, no hand takes it, and its own bindings rest until you press "Do not follow". vJoy and the Xbox gamepad of AnyCockpit cannot be followed. `AnyCockpit-cli.exe --joysticks` names what is connected.

### All controls

All of them come from "Add a control" in the menu. A name that is a link leads to the details. The menu shows them by sections, at the left; at the right every control of the section has a tile with a small model of it. Those that come in several models ("from the floor", "hand on top", "racing", "wide") have a tile for each, side by side. The model can also be changed later: "Properties" → "Model".

<img src="menu-add.png" alt="Add a control: the section with the throttles" width="400">

| <img src="controls/joystick.png" alt="Joystick" width="200"> | <img src="controls/joystick-floor.png" alt="Floor joystick" width="200"> | <img src="controls/throttle.png" alt="Throttle" width="200"> | <img src="controls/throttle-flat.png" alt="Throttle, hand on top" width="200"> |
|:---:|:---:|:---:|:---:|
| Joystick | [Floor joystick](#floor-joystick) | [Throttle](#detents) | [Throttle, hand on top](#detents) |
| <img src="controls/mode-lever.png" alt="Mode lever" width="200"> | <img src="controls/mode-lever-flat.png" alt="Mode lever, hand on top" width="200"> | <img src="controls/collective.png" alt="Collective" width="200"> | <img src="controls/shifter.png" alt="Gear shifter" width="200"> |
| [Mode lever](#mode-lever) | [Mode lever, hand on top](#mode-lever) | [Collective](#helicopter) | [Gear shifter](#gear-shifter) |
| <img src="controls/wheel.png" alt="Steering wheel" width="200"> | <img src="controls/wheel-racing.png" alt="Steering wheel, racing" width="200"> | <img src="controls/handlebar.png" alt="Handlebar" width="200"> | <img src="controls/handlebar-wide.png" alt="Handlebar, wide" width="200"> |
| [Steering wheel](#steering-wheel) | [Steering wheel, racing](#steering-wheel) | [Handlebar](#handlebar) | [Handlebar, wide](#handlebar) |
| <img src="controls/button.png" alt="Button" width="200"> | <img src="controls/toggle.png" alt="Toggle switch" width="200"> | <img src="controls/knob.png" alt="Knob" width="200"> | <img src="controls/rotary.png" alt="Rotary switch" width="200"> |
| Button | [Toggle switch](#switch-under-a-cover) | Knob | [Rotary switch](#rotary-switches) |
| <img src="controls/slider.png" alt="Slider" width="200"> | <img src="controls/numpad.png" alt="Number pad" width="200"> | <img src="controls/keyboard.png" alt="Keyboard" width="200"> | <img src="controls/panel.png" alt="Panel" width="200"> |
| [Slider](#slider) | Number pad | Keyboard | [Panel](#panels) |
| <img src="controls/window.png" alt="Desktop window" width="200"> | <img src="controls/yoke.png" alt="Yoke" width="200"> | <img src="controls/handbrake.png" alt="Handbrake" width="200"> | <img src="controls/media.png" alt="Media keys" width="200"> |
| [Desktop window](#a-window-of-the-desktop) | [Yoke](#yoke) | [Handbrake](#handbrake) | [Media keys](#media-keys) |
| <img src="controls/throttle-twin.png" alt="Twin throttle" width="200"> | <img src="controls/gear-lever.png" alt="Landing gear lever" width="200"> | <img src="controls/pull-handle.png" alt="Pull handle" width="200"> | <img src="controls/mfd.png" alt="MFD display" width="200"> |
| [Twin throttle](#twin-throttle) | [Landing gear lever](#landing-gear-lever) | [Pull handle](#pull-handle) | [MFD display](#mfd-display) |
| <img src="controls/coffee-mug.png" alt="Mug of coffee" width="200"> | <img src="controls/drink-can.png" alt="Can of drink" width="200"> | <img src="controls/christmas-tree.png" alt="Christmas tree" width="200"> | <img src="controls/mistletoe.png" alt="Mistletoe" width="200"> |
| [Mug of coffee](#trinkets) | [Can of drink](#trinkets) | [Christmas tree](#trinkets) | [Mistletoe](#trinkets) |

### Floor joystick

"Add a control" → "Joystick, from the floor": a long stick between the knees, as in an F/A-18. It leans with the movement of the whole hand, not the wrist: the grip stays under your palm, the stop is about 11 cm to the side. Yaw is the twist of the wrist, with a wide dead zone, because a hand turns a little by itself when it moves sideways. If you do not want it, leave `twist` unbound.

"Properties" → "Lean with" changes this for both joysticks: wrist or whole hand (`"lean": "wrist"` or `"hand"`). Set the height for your chair with "Height from the eyes" on the page of the control.

### Helicopter

Profile `helicopter`: the collective at the left hip and a floor joystick as the cyclic. Each can also be added on its own.

- **Collective**: take it with the left hand and pull it up. It turns about an axis behind the hand and stays where you let go. "Properties" → "Travel" is 28° normally, about 19 cm of the hand.
- **Cyclic**: in this profile it does not return to the centre ("Properties" → "Returns to centre" → "no", `"returns": false`). You can let go to press a button, and the next grab goes on from the same lean. A click marks the centre. If the game has a force trim that expects you to centre the stick, set it to "yes".
- **Pedals**: twist the cyclic, or move the thumbstick of the collective sideways. Both are on one axis, the stronger wins.
- In the game bind roll and pitch to X and Y, the collective to Z, the pedals to RZ. If the collective works the wrong way round, invert that axis in the game.

### Yoke

Not tried in a headset yet. For light aircraft and airliners: profile `yoke` (with a throttle on the right and a panel with flaps, trim and gear), or "Add a control" → "Yoke". Each hand takes its own grip, one hand is enough.

- **Turn** it for the roll, 90° to a side normally. **Pull and push** it along its shaft for the pitch, 7 cm each way. The tilt of the wrists does not matter. The hands are fast to the grips: straight hands where you took it are always the middle.
- **Yaw without pedals** is on the triggers: the right one is the right pedal, the left one the left pedal, smoothly. The profile `yoke` has it so. On a yoke that you add from the menu the triggers are buttons at first: turn it on with "Properties" → "Triggers" → "rudder", then bind the rudder on the page "Bindings".
- **Properties**: the way from stop to stop, how far it is pulled and pushed, return to the centre, thumbsticks.
- Channels: `x`, `y`, `rudder`; the buttons of the hands are separate: `yoke.left.lower`, `yoke.right.lower` and so on. In the game bind roll and pitch to X and Y, the throttle to Z, the rudder to RZ.
- It can also [follow a real yoke](#with-a-real-joystick-or-throttle).

### Steering wheel

Profile `car`, or "Add a control" → "Steering wheel". Take the rim anywhere with the grip, with one hand or two, and shift your hands as you like. Two hands turn it together. Let go with both and it returns smoothly to the centre.

- **Pedals**: right trigger is gas, left trigger is brake, both smooth. They work while at least one hand is on the wheel, the gear shifter or the handbrake, also with the trigger of the free hand. So the ray does not press buttons then, only a finger does. If the other hand holds a joystick, for example, its trigger is a button of the joystick.
- **Buttons** of the two hands are separate: `wheel.left.lower`, `wheel.right.lower` and so on. The rim carries the upper part of your controller for each hand. It goes along the rim with the hand, so the buttons are always under the thumb.
- **Model** in "Properties": the round one, or a racing one with a grip for each hand and paddles that show the gas and the brake. On that the hands do not slide, so its travel is 270° normally.
- **Properties**: travel from lock to lock (180–1080°, normally 540°; set the same in the game), return to centre, thumbsticks.

### Handlebar

"Add a control" → "Handlebar". Each hand takes its own grip. Steer with both hands or one; let go with both and it straightens.

- **Gas**: turn the right wrist towards you, as on a motorcycle. Zero is the pose of the hand when it took hold; letting go closes the throttle. The travel (normally 50°) is in "Properties".
- **Model** in "Properties": that of a sports bike, low and narrow with little travel, or a wide one. Both have the buttons of the controllers at the thumbs.
- **Lean**: "Properties" → "Lean in turns". Lean into the turn with your body and your hands go along: one lower, the other higher. The slope of the line between them is the lean of the motorcycle, and the bar leans with it. Your head does not count, look wherever you like. "Steers" turns by the lean alone, "steers with the bar" adds both together, "own axis" sends it as `lean` for games that have an axis for the weight of the rider. "Lean to a side" is the angle for a full turn (normally 25°, one hand about 20 cm lower than the other). Zero is how you held the bar when you took it.
- **Levers**: right trigger is the brake, left trigger the clutch. In the game you can also bind the rear brake to the left lever.
- **Properties** → "Gas" → "trigger": right trigger is gas, left trigger brake, as on the steering wheel.
- Channels: `steer`, `lean`, `gas`, `brake`, `clutch`; the buttons of the hands are separate: `handlebar.right.lower` and so on.

### Gear shifter

Take the knob with the grip. The pattern is chosen in "Properties": 5, 6 or 7 gears and reverse, or sequential. The engaged gear is lit on the gate.

- **H pattern**: the gear stays engaged after you let go, and its button stays down all that time, as with a real shifter. A lever that was not pushed all the way returns to neutral, between 3rd and 4th.
- **Reverse** after another gear engages only if you pause in neutral for a moment: so 5-4 does not turn into 5-R. A dull thud means that the lever is blocked.
- **Sequential**: towards you is up, away from you is down.
- There is no clutch pedal: turn on the automatic clutch in the game. If you bind gears in the menu of a game, "Send a signal in 3 s" is easier: on its way the lever may touch the gear next to it.

### Handbrake

Not tried in a headset yet. "Add a control" → "Handbrake"; the profiles `car` (with the lock) and `car-xbox` (without it) have one. Take it with the grip and pull it up. "Properties" → "Lock":

- **yes**: it clicks from tooth to tooth and stays where you let go. To lower it, hold **A/X** under your thumb, as the button of a real one, and move it down. Without the button it does not go down: you feel a dull thud. If your hand is already lower when you press, the lever goes to it. The game does not get A/X from this hand then.
- **no**: it goes with the hand both ways and falls when you let go, for drifting. A/X is an ordinary button.
- "Travel" is 35° normally, about 12 cm of the hand. The triggers stay the pedals while you hold it, as on the gear shifter.
- Channels: `value` is how far it is pulled (for games with an axis for it), `on` is a button that is down while it is pulled, from about a fifth of the way. In the game bind one of them.

## The menu in VR

<img src="menu.png" alt="The AnyCockpit menu" width="400">

Turn the palm of your left hand to your face: a MENU button appears on the wrist. Press it with a finger of the right hand (the ray does not work on it), and the menu opens above the wrist. It stays in place, by the bar under it either hand carries it elsewhere with the grip, and either hand can press it: with a finger, or with the ray and the trigger. The ray goes on from the tip of the index finger; a free hand has its fingers open, the grip closes them. Close it with the cross, or just take hold of a control; next time it opens on the same page.

The tab "Control" always shows the control that you used last: take the joystick or press a button, and its page is there, with "Arrange controls" or without. The tabs "Look" and "Profile" stay open meanwhile.

Five tabs are always at the top: **Cockpit** (arranging, new controls, the list of all of them), **Control** (everything about the selected one), **Look** (style, material, gloves, watch, colour, transparency), **Profile** (choosing, copies, the game) and **Settings** (vibration, sound, hands of the game, language). Point at a line with a finger or the ray, and the title says what it is for. "Back", "Undo" and "Save" are always at the bottom.

"All controls" lists every panel with what stands on it. Long lists are scrolled with the thumbstick of a free hand, or by dragging the bar at the right with a finger or with the ray and the trigger.

- **Arrange controls**: the grip moves controls, the trigger selects them. What stands on a panel or is joined to it is fixed: see "Panels". They do not control the game meanwhile; the whole hand is busy with arranging.
- **Stretch with both hands**: while arranging, take a panel, a desktop window, an MFD or a keyboard with one hand and close the other one at its opposite edge. Move the hands apart or together, and it grows or shrinks between them and goes along with them, keeping its tilt. Let go with either hand and it stays as it is. With "Snap to a grid" the size changes in steps of 5 %, without it in steps of 1 %.
- **Size** on the page of a control: 60 to 200 %, up to 130 % for what has a handle. Buttons, switches, keyboards, wheels and shifters change as a whole, a panel together with everything on it. A joystick, throttle or collective keeps its handle, because it is as large as your controller: its base changes, and the travel of a throttle. On the same page the base has a height of its own, down to a flat plate (`base_height`, 0.1 to 1.5), and a throttle or a mode lever a length of the travel, 50 to 150 % (`base_length`, 0.5 to 1.5): a longer one is finer, a shorter one quicker. Below about 75 % small buttons are hard to hit with a finger. In the profile: `"params": {"size": 0.8}`.
- **Add a control**: a new one gets free vJoy axes and buttons at once.
- **Replace** a control: another model of it is chosen in "Properties" → "Model", everything else stays. If you delete one and add another of the same kind, the new one takes over its bindings and settings, so nothing has to be bound anew in the game. If you added the new one first, the menu asks when you delete the old one. This works until another profile is loaded.
- **Rename** a control: letters appear in the menu, and the name changes on the control at once. On a rotary switch the arrows go on to the names of its marks. Up to 5–6 letters are read best, longer names get smaller. A stick or a throttle has no name plate, its name is seen only in the menu.
- **Bindings** of a control: an axis, a button, a key with Ctrl/Shift/Alt or a gamepad button. "Send a signal in 3 s" presses only this channel: in the meantime click the binding field in the menu of the game.
- **When** on the page of a binding: the action can depend on how another control stands. "Works: always" → a mark of a rotary switch, a position of a toggle switch or a button that stays down; then bind it as usual. So the hat picks enemies or cargo, whichever the switch shows. The page lists all the marks with what is bound to each. Deleting a control that others depend on asks first.
- **Rename** and **Delete** on the tab "Profile" → "This profile..." are for the profile that is loaded. A deleted one moves to the folder `profiles\deleted` and can be put back from there.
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

### Twin throttle

"Add a control" → "Twin throttle": two levers side by side for aircraft with two engines, each with an axis of its own. The switch at the near end says what your hand takes:

- **L**: only the left lever. The right one stays where it is.
- **L+R**: both. This is how it starts; "Properties" → "Hand takes at first" changes that.
- **R**: only the right lever.

Press one of the three with a finger or the ray, or take the knob with the trigger and move it. The handle goes to the chosen lever, or between the two. The other hand can move the switch while you hold the handle.

The hand on the handle can choose as well: move it 2.5 cm to the side, and the handle clicks over to the next lever, from L to L+R to R and back. Pushing the levers does not count as moving aside. "Properties" → "Hand chooses sideways" turns this off, and "Handle turned, °" sets how far the handle is turned: 0 points along the levers, 90 lies across them.

Choosing never moves a lever. If the two are not level and you choose L+R, the handle first moves the lever it stood on last. When it passes the other one, you feel a kick, and from there both go together.

The modes and detents are those of the [throttle](#detents), the buttons are the same whichever lever you hold. Channels: `left` and `right`. In the game bind them to the thrust of engine 1 and engine 2. A game with a single axis for the thrust needs only the ordinary throttle. On a panel it takes 3×6 cells.

### Mode lever

A lever with 2 to 7 positions and the handle of a throttle. The **lever** chooses a mode, the **trigger** is the thrust, the buttons and the thumbstick stay under the fingers. It never rests between two positions, and the game sees a position only once the lever has stopped there, not those it was pushed through. It has two models, as the throttle.

What the positions mean is up to you: flight modes of a spaceship, stages of a jump, gears, stances, power settings. Everything is set in "Properties":

- **Positions**: how many. "Rename" gives them their names, "→" goes to the next one.
- **Thrust**: "while pulled" follows the trigger; "stays" keeps the deepest pull, and A/X takes it off.
- **Each position**: a page of its own. Choose the position at the top, then:
  - **Place, %**: where the lever holds, 0 is nearest to you. It changes over a little past half of the way to the next one. With 0, 40, 80 and 100 the first position takes the lowest fifth, and there is a long way to the last two.
  - **Trigger**: thrust forward, thrust back, or an ordinary button.
  - **Holding**: "stays"; "stiff" needs a much stronger push and has a red bar on the scale, so that it is not chosen by accident; "springs back" returns the lever as soon as you let go.

In "Bindings", "Mark 1", "Mark 2"… are on for as long as the lever stands there. "Arrival" and "Leaving" are short presses, for games that turn a mode on and off with the same key. The thrust is an axis with zero in the middle; for a gamepad bind its halves to RT and LT. Other actions can depend on the position: "Depends on" on the page of an action.

As an example, a spaceship: REV (trigger back), NORM, TURBO (its mark holds the boost), CRUISE and SUPRA (stiff, their marks hold the button that charges the drive).

In the profile: `"params": {"positions": 3, "marks": ["REV", "NORM", "JUMP"], "trigger": ["back", "forward", "button"], "lever": ["stays", "stays", "stiff"], "initial": 2}`.

### Rotary switches

Take the knob with the grip and twist the wrist: every step is a click that is felt and heard. If the wrist has no more room, let go and take it again. **Press** it with the trigger while you hold it, with a tap of the finger, or by pointing at it and pulling the trigger. The trigger does not turn it.

- **Rotary switch**: 2 to 10 marks with names. Turn it to a mark, then press: each mark can have an action of its own (`press_1`, `press_2`…), so one switch replaces a row of buttons. `pos_1`, `pos_2`… are on for as long as it stands there, for games that know such switches.
- **Knob**: turns without end and takes one cell of a panel. Clockwise is `next`, back is `previous`: targets, menus, more and less.

"Properties" sets the number of marks, the turn per click, and which of the two it is. "Rename" gives the marks their names; in the profile: `"params": {"positions": 2, "marks": ["BOMB", "CARGO"]}`.

### Switch under a cover

For what must not happen by accident, such as the master arm or dropping everything: a toggle switch → "Properties" → "Safety cover". The first press only opens the red cover; then the switch works as always. Or take the cover with the trigger and turn it up, as a real one.

To close it, press its raised edge with a finger or the ray, or take that edge with the trigger and turn it down. If the switch is on, the cover puts it back as it closes. With "Properties" → "Cover closes" → "by itself" it also closes 2.5 seconds after you have put the switch back.

In "Bindings" there is also "Cover open", for games that have a key for the cover.

### Landing gear lever

Not tried in a headset yet. "Add a control" → "Landing gear lever": a lever with a wheel at its end, two cells of a panel deep. Take it with the grip, or with the trigger as a small switch, and move it: up for the gear in, down for the gear out. A finger or the ray moves it too. It starts down.

It is a toggle switch as far as the game goes: `up` and `down` are on while it stands there, `flip` is a short press at every move, for a game with one key for the gear. "Properties" → "Signal of a position" makes `up` and `down` short presses too. With 3 positions it does for flaps.

### Pull handle

Not tried in a headset yet. "Add a control" → "Pull handle": for ejecting, dropping the canopy, a fire handle. Take it with the grip and pull it out of the panel. Only a pull almost to the end counts, about 6 cm, so touching it does nothing. "Properties":

- **Let go**: "goes back" into the panel; "stays out" until you push it in.
- **Signal**: "while out" is a button that is down all that time; "once" is a short press; "three times" is three in a row, for games such as DCS that eject only then.
- **Colour** of the stripes.

### Slider

"Add a control" → "Slider": a small axis for a panel, for trim, flaps, volume or zoom. Far from you is more, and it stays where you leave it. Touch it with a finger or the ray and it goes there; or bring a finger to the cap and pull the trigger, then it follows the hand from where it stands. The light beside the slot shows how far it is.

"Properties": "Holds in the middle" for trim, "Returns to middle" for something that is only pushed for a while, "Steps" for flaps: 3 stops at 0, 1/3, 2/3 and 1. In a profile the channel is `level`.

### MFD display

Not tried in a headset yet. "Add a control" → "MFD display": a screen with twenty keys around it, as in a fighter. Press them with a finger or the ray; each is a button of its own, `btn_1` to `btn_20`, clockwise from the far left corner. It takes 4×3 cells of a panel.

What is on the screen is up to you:

- **Names of the keys**: "Rename", then "→" from key to key. They stand on the screen beside the keys, as on a page of a real MFD, and light up when pressed. The name of the display itself is large in the middle. This works with every game: a page for targets, one for systems, one for the radio.
- **A window**: "Window" on the page of the display, any program or a whole screen, as with the [desktop window](#a-window-of-the-desktop): a map in the browser, a chat, telemetry. It covers the whole display, and the names lie on it. A wide window loses its sides that way; to see all of it, set "Properties" → "The window fills" to "in full, with bars".
- **Nothing, over a display of the game**: "Properties" → "Without a window" → "see-through". Only the frame with its keys is left, and in the middle you see the game. Turn off "Snap to a grid", put the frame round the display in the cockpit of the game and stretch it with both hands until it fits. If the frame is in the way, raise its "Transparency". On a panel the panel would show in the middle, so leave this one free.
- **The game's own displays**, if it can put them on a second monitor. Choose that screen; for two displays side by side on it, set "Properties" → "Part of the window" to the left half on one MFD and to the right half on the other.

AnyCockpit does not read data from games, so it cannot draw a radar or fuel by itself. "Window" → "No window" takes the picture away again.

### Media keys

"Add a control" → "Media keys": previous, play and pause, stop, next, mute, quieter, louder. They are bound already and take 2×1 cells of a panel. Windows passes them to the player, the game stays in front. Any other button can do the same: "Bindings" → "Key", at the end of the list, or `key:MediaPlay` in the profile.

### Panels

"Add a control" → "Panel": a field that carries other controls. "Layout" in its "Properties" says how they stand: in cells, 4×2 for example, up to 30 columns and 16 rows, or anywhere, see "A panel as a table". You can change it at any time, the controls stay on it.

- **Fill it**: "Add to the panel" puts new controls into free cells. A button, a switch or a knob takes one cell, larger ones take several: a slider 1×2, a rotary switch and a number pad 2×2, a joystick 3×3, a throttle 3×5, a keyboard 8×3. The menu shows the size; what has no room is greyed out, then add columns or rows. Bring an existing control to the panel with the grip and it settles in the nearest free place.
- **Move everything together**: take the panel with the grip, at its bar, an empty cell or anything on it. All that will move lights up. The bar can carry the name of the group: "Rename", or `"params": {"label": "RADIO"}` in the profile.
- **Move or take off a single control**: hold the panel with one hand, take the control with the other. One hand alone always takes the whole panel. Or press "Take off the panel".
- "Copy with its buttons" repeats the whole group with bindings of its own. When a panel is deleted, its controls stay where they are.

In the profile these are the fields `"panel": "grid", "slot": [column, row]` of a control; the slot is its far left cell, and its position comes from there. For a model of your own, `"cells": [columns, rows]` in its `control.json` says how much it takes, and `"mount": [x, y, z]` which point of it stands in the middle of them; without them the size is estimated from `bounds`.

### A panel as a table, panels joined at an angle

With "Layout: anywhere" a panel has a width and a depth, up to 150 × 100 cm, instead of cells. Anything stands anywhere on it, turned as you like, and moves with it. So a joystick and a throttle keep their places to each other, and the whole desk is moved, tilted and copied as one.

- **Put something on**: bring it close over the surface with the grip, it settles there. "Put on it" on the page of the panel adds new controls. If a cockpit is ready already, put a large panel under it and press "Attach": all that stands over it is fixed to it.
- **Join panels**: bring the edge of a panel, with cells or without, to an edge of another one. Within 10 cm both edges light up with "A: dock" between them (X on the left controller): press it, and the panel is docked by the edge that you brought, without turning round. The hand still has it and can set the angle at once, like a door. "Angle" on its page goes from -150° to 150° in steps of 5°: 45° for a console that looks at you, 90° for a wall, below zero for one that hangs down, 0° makes the surface larger, for an L or a U for example. "Add to the panel" or "Put on it" → "Panel" adds one that is joined already. A panel can also stand in the middle of a free one, its angle and turn are then in "Properties". A window of the desktop is joined and stands in the same way, only nothing can be put on it.
- **Move everything**: take any part of it with one hand.
- **Turn a joint**: hold the desk with one hand and take the joined panel with the other. It swings about its joint like a door and slides along the edge. With "Snap to a grid" in steps of 5° and 1 cm, without it at any angle. Pulling does not part it.
- **Undock**: take the joined panel with the grip and press A (X on the left controller): it comes off in your hand, the rest stays. While you hold it, "A: undock" is shown at the joint. Press again near the edge to dock it again. Or press "Undock" on the page of the joined panel, or on that of the main one, where with several of them you choose which.
- **On the page of a control that stands there**: "To the right", "Towards me" and "Turn by 45°", or for a joined panel "Along the edge", the angle and which edge. "Take off" makes it stand on its own again.
- What stands on a free panel has a size of its own. When a panel is deleted, everything stays where it is.

The profile `table` is an example. In a profile file the panel has `"layout": "free", "width_cm": 95, "depth_cm": 40` in `params`. A control on it has `"panel": "table", "place": [0.3, 0.05, 0]`: metres to the right and towards you from the middle of the surface, and degrees. A joined panel has `"panel": "table", "edge": "far", "angle": 45`; the edge is `far`, `left`, `right` or `near`, `"own_edge"` says in the same way which edge of the joined panel is there (normally `near`), and the first number of `place` goes along it.

### A window of the desktop

"Add a control" → "Desktop window" puts a window of any program, or a whole screen, into the cockpit: a map, a chat, a checklist, a video. Choose it on the page of the control with "Window"; width, shape and pictures a second are under "Properties". The shape "Auto" follows the window, also when you resize it; the width is then its longer side. While arranging, take it by the bar under it. It is kept in the profile by the name of the program (`"window": "Discord.exe"`, or `"screen:1"`), and appears again when that program is opened.

It is only to look at: a hand or the ray does nothing to it, so the game never loses the keyboard. A minimised window stands still; a covered one normally goes on. Protected video stays black. Of several windows of one program the one used last is shown. Fewer pictures a second cost less; what does not change, or is behind you, costs almost nothing.

### Trinkets

They do nothing for the game and take no buttons of it: they are for the mood.

- **Mug of coffee** and **can of drink** stand in a holder. Take one with the grip and move it as you like, the fingers close round it; let go, and it flies back to its holder. The coffee stays level when you tilt the mug. "Inscription" on the page of the mug, or in the [editor in the window](#the-editor-in-the-window), puts your own words on it, up to 24 letters: they are broken into lines and made as large as fits.
- **Christmas tree** and **mistletoe** sway when you steer, with a joystick, a yoke, a wheel or a handlebar: outwards in a turn, towards you when the nose goes up. They can be flicked with a finger. "Swing" and the lights of the tree are under "Properties".

All of them stand on panels too, in the cells or anywhere on a table.

### Look

There are two styles, switched on the fly on the tab "Look" → "Controls": **hologram**, a dark base with glowing edges, and **solid**, whose edges light up near a hand. A solid cockpit has a material, chosen in the same place: steel, aluminium, carbon, olive, desert, wood and brass, white, racing, festive.

![Materials](materials.png)

"Main colour" and "Colour of the handles" on the same page paint the material in twelve ready colours or any other, by hue and brightness; the finish stays. "Original colour" takes the paint off. In the profile: `"material_colors": {"main": [0.6, 0.6, 0.6], "second": [0.45, 0.02, 0.015]}`. Another material comes in its own colours. A hologram has only the colour of the light.

![By day and with backlight](night.png)

"Backlight" on the same page is for the night: the higher it is, the darker the controls and the gloves, while letters, marks and edges shine in the colour of the light and warning buttons in their own (`backlight` in the profile, 0 to 1). A hologram shines by itself and has no such setting.

A material of your own is one file, without building anything: copy `assets\materials\steel.json` and change it. The name of the file is the value of `material` in the profile. It gives a `color` and a `finish` (`metal`, `brushed`, `paint`, `rubber`, `carbon`, `wood`, `leather`) to the `body`, the `grip`, the mechanical `parts`, the `trim` and the dark `inset`.

"Colour of the light" has eight ready colours of the light and a smooth hue. Coloured buttons keep their own colour. Style, material and colour are kept in the profile (`style`, `material`, `color`), so every game can have its own.

![Gloves](gloves.png)

"Gloves" on the tab "Look" dresses the hands, whatever the style: neutral ones for any cockpit, a pilot's, tactical ones with hard knuckles, a spacesuit whose lines shine in the colour of the profile, Santa's, or bare hands that look like the controls. They are kept in the profile too (`gloves`).

They have a main and a second colour as well (`glove_colors`): the fabric, and what stands out on it.

"Transparency" on the page "Gloves" is that of a free hand, "Holding a control" that of a hand which holds a control, each from 0 to 100 %. "Auto" is as it was made: a hand is solid, only on a holographic handle the buttons show through it. At 100 % there is no hand, but the finger, the ray and the grip work as before. In the profile `glove_opacity` and `glove_opacity_held`, from 0 (invisible) to 1.

A control can have its own: "Control" → "Look" → "Hand on it" (`hand_opacity` in its line). So the hand disappears on a joystick that lies over the one of the game, and is seen on a lever or a switch. While both settings are on automatic, there is no hand on a control that is itself invisible.

A glove of your own is one file, without building anything: copy `assets\gloves\neutral.json` and change it. The name of the file is the value of `gloves`. Every zone of the hand has a `color`, a `finish` (`fabric`, `leather`, `hard`, `light`) and may stand out as a plate (`raise_mm`); `dye` says which of the two colours it takes (`main`, `second`, `none`); the zones are listed in the file, and those you leave out are not there. The shape of the hand comes from SteamVR.

On the tab "Look" you can put a watch on the left or the right wrist (`watch` in the profile: `off`, `left`, `right`). It shows the time and, below, how long the cockpit has been running, in hours and minutes: `+1:25`. Turn the back of the hand to you to read it.

Transparency goes up to 100 % (`opacity` in the profile, 0 is invisible). Up to 50 % only the dark base of the hologram fades, beyond that the glowing lines do too; metal fades as a whole. Invisible controls still work and do not cover the cockpit of the game: you can put them right on the levers drawn in it. When a free hand reaches for them they show up (`reveal`, turned off on the same page). With the menu open and while arranging, everything is visible.

**A look of its own.** What is set on the tab "Look" is for the menu, the gloves "like the controls" and every control that has nothing else. On the page of a control, "Look" gives it a style, material, colours and transparency of its own: a carbon throttle beside a holographic keyboard, or an invisible stick over the one in the cockpit of the game. "As all" goes back. What stands on a panel follows the panel until it gets a look itself. The colour of the light, the backlight and showing near a hand are the same for all.

**Vibration of the game**, on the tab "Settings" when the profile has an Xbox gamepad: what the game sends to the gamepad is felt by the hand that holds a control. Clicks and stops of the cockpit break through it, so they stay clear. 0 turns it off. Games send nothing to a vJoy joystick this way.

### Profiles and games

There are two kinds. **Templates** are ready cockpits to start from; they come with the program, are in the folder `templates` and are never changed. **Your profiles** are in the folder `profiles`, those for a game in a folder of their own, such as `profiles\EVERSPACE 2\ES2.json`: a game can have as many as you like. A new player starts with the template `festive`, after that the profile used last is opened.

The tab "Profile" works like "Add a control". At the left are **Templates**, **Games** (your profiles that are for a game, those of the running one first) and **Others** (yours without a game); at the right each profile has a tile with a picture of its joysticks, throttles and wheels in their own colours, closer together than in reality; panels and small things are left out. A press opens the profile. A dot marks the one that loads by itself when its game starts.

To make a profile, choose a template ("New profile" on the tab "Cockpit" leads there too) or "Empty". The chosen cockpit stands before you at once: add, remove and move what you like. Nothing is written until you press "Save" at the bottom right; the template itself stays as it is. If a game is running, the profile is put under that game and tied to it, otherwise the menu asks which game it is for.

"This profile..." at the bottom left has everything for the profile that is open. "Game" puts it under another game, a new one or none, and can rename the game; "Save a copy" makes a second profile for the same game; "Drop changes" goes back to what was saved. If the open profile has unsaved changes when you choose another, the menu asks whether to save them. In the window your profiles are in one list and the templates in another below it.

Older versions copied the templates into `profiles`. Copies that you have not changed go to `profiles\deleted` at the first start of the new version; changed ones stay among yours.

Templates: `hotas` (joystick and throttle), `table` (the same on a table with angled consoles), `hosas` (two joysticks: the right one is the first vJoy device, the left one the second), `xbox` (gamepad: the middle of the throttle is neutral, forward is the right trigger, back the left one), `helicopter` (collective and cyclic), `yoke` (yoke, throttle, flaps, trim), `car` and `car-xbox` (steering wheel, gear shifter, handbrake, for driving simulators and for games with a gamepad), `race` (racing wheel, sequential shifter, switches for the setup of the car), `moto` (handlebar), `sw-xw` (floor joystick, throttle, S-foils, shields and power), `sw-tf` (yoke with the yaw on its triggers and the fire under the thumbs, a throttle for two engines), `festive` (joystick and throttle in red, green and gold, with [trinkets](#trinkets), for the New Year and Christmas). `race`, `moto`, `sw-xw`, `sw-tf`, and the panels of `hotas`, `hosas` and `car`, have not been tried in a headset yet.

While a game is running, "Copy for …" saves the current set under that game, and "Keep for …" ties the open profile to it. From then on it loads by itself as soon as AnyCockpit sees that game, unless there are unsaved changes. AnyCockpit itself is only started by hand.

Ready profiles for games are not in the archive but in the repository, in the folder [`examples`](../examples): Ace Combat 8, Automobilista 2, Elite Dangerous, EVERSPACE 2, Project Wingman, Fate of the Galaxy 2 and X Rebirth VR. For each there is a profile, a description of the controls and, if the game needs it, its settings file with the bindings already made. Put the `.json` that lies beside the description into `profiles` or a folder in it with the name of the game, and do with the settings file as the description says.

A profile can also name its games itself: `"games": ["AceCombat8.exe"]`. Your choice on the tab "Profile" comes first.

Which profile belongs to which game, and the last profile, are kept in `user.json`. With `--profile name` this does not apply.

## Profile files

- `profiles\hotas.json`: which controls there are, where (metres from the head: right, up, back) and what they are bound to. Another profile: `AnyCockpit.exe --profile name` or `--profile "Game/name"`. `"haptics"` is the strength of the vibration, from 0 (off) to 2, `"game_vibration"` that of the game (see Look), from 0 to 1, `"sound"` the volume of the clicks, from 0 to 1.
- Look: `"style": "hologram"` or `"metal"`, with it `"material": "steel"` or another file of `assets\materials`. Controls light up as a hand comes near and are brightest while in use. `"gloves": "neutral"`, `"flight"`, `"tactical"`, `"suit"`, `"santa"` or `"plain"` (like the controls). `"watch": "left"`, `"right"` or `"off"`. `style`, `material`, `material_colors` and `opacity` can also stand in the line of one control, for it alone (or for a panel with everything on it), and `hand_opacity` for the hand that holds it.
- Targets: `vjoy:1:axis:X` (X Y Z RX RY RZ SL0 SL1), `vjoy:1:button:5`, `key:LCtrl+G`, `key:Home, PageUp, PageUp` (one after the other), `xbox:1:axis:LX` (LX LY RX RY LT RT), `xbox:1:button:A`. `"invert": true` turns an axis round, `"part": "+"` or `"-"` takes only one half of it. `"when": "kind.pos_2"` lets it work only while that channel is on, so one switch can choose what another one does.
