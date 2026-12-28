# AnyCockpit: development

## Building and checking

You need Visual Studio 2022 or its Build Tools with "Desktop development with C++". All libraries are in `third_party`.

- `build.bat` builds into `build\bin` and runs the tests. AnyCockpit must be closed.
- `tools\package.ps1` makes the archive for Releases. The folder `profiles` with your own profiles is not in it.
- `AnyCockpit-cli.exe --check NAME` tells what is wrong with a profile; `--profile NAME --picture FOLDER` shows it as the pilot sees it, without a headset.
- `AnyCockpit-cli.exe --desktop` is a window without a headset, the mouse moves the hand. `--script FOLDER` runs a scripted sequence with pictures, `--language CODE` in another language.
- `AnyCockpit-cli.exe --describe templates\REFERENCE.md` updates the reference after changes to controls; the tests will remind you.
- `AnyCockpit-cli.exe --mirror FILE` saves what SteamVR shows to each eye.
- `tools\assets` has the Python scripts that make the models and the controller bindings. They are needed only to change those: the results are already in `assets`.

## How it is built

Hand → control (`IControl`) → named channels → bindings of the profile → output (`IOutput`).

- **A new model**: a folder in `assets\controls` with `control.json` and `model.glb`, no code. The moving part is the glTF node named in `moving_node`. No textures are needed: sharp edges glow by themselves, a saturated material keeps its colour, a grey one takes the colour of the hologram, and the lighter it is, the brighter the part. Materials go by four greys: 0.02 inset, 0.06 body and grip, 0.35 parts, 0.8 trim.
- **A new behaviour**: one file in `src\controls`, and its line in `behaviors.h` and `factory.cpp`. The file has
  - the class. What a hand holds derives from `HeldByOne` (a handle; it only says where the handle is, `moved()`, and what the hand does to it) or `HeldByTwo` (a wheel, a yoke), and has the buttons of the controller, their vibration and the place of the hand from there; anything else from `IControl`. What the hand carries away tells with `away()` where it is, and is drawn on a stereo panel of its own (`trinkets.cpp`), and `clasped()` closes the drawn fingers round something of any thickness; what should feel the steering has `sway()`. The small rules that all follow, such as "beyond the end it answers at once on the way back", are in `held.h`;
  - its `Behavior`: the section of the menu, the names of its channels, its settings, lines for the reference. The menu, its picture there, the check and the reference are made from that.

  A new section of the menu is a line in `Section` and in `sections()`. A new setting of the whole cockpit is a member of `Taste` and a row of `kTaste` in `src\core\config.cpp`.
- **A new output**: a class `IOutput` and a line in `make_outputs()`.

Every control is drawn on its own stereo panel (`src\core\panel.h`), which SteamVR holds in its place in the world. The picture is drawn again only when the control has changed or when it would be off by more than a pixel because the head has moved (`src\vr\picture.h`); what is out of view is not drawn. SteamVR lays whole pictures over each other, by their distance in every point and not by the sort order it is told; so `src\core\stack.h` stands them one before the other, in the order of `src\core\order.h`; where one that comes later is behind an earlier one, it is left out (`ScenePanel::hiding`). `--picture` puts them together in the same way. Common projection overlays did not work out: SteamVR compensates them for the turning of the head but not for its shifting. The model of the hands is taken from the installed SteamVR.

### A profile for a new game

Everything needed is in [templates/README.md](../templates/README.md): a guide, templates, a reference of controls and channels. In Claude Code opened in this folder it is one command: `/new-profile Name of the game`.

### Adding a language

Copy `assets\lang\ru.json` under the code of the language, `de.json` for example, fill in `name` and translate the right side of every line; `{}` is the place of a value, and their number must stay the same. `letters`, optional, are the keys for typing names: up to three rows of up to 12. After a restart the language is in the list. The headset draws the letters of the Windows fonts, up to about 800 different ones at a time; languages written from right to left or in joined letters, such as Arabic or Hindi, do not come out right. The texts in the code are English and go through `tr("…")` from `src\core\language.h`; a test finds the ones without a translation.

### Adding a controller

The upper part of the controller is the same on everything that is held, so there is one for each controller: a folder in `assets\heads`. Nothing has to be built again.

- `model.glb`: the nodes `handle` (what does not move), `rest`, `trigger`, `lower`, `upper` and `ministick`, each with `_left` and `_right`. All stand in one space: the handle along +Z, the palm at (0, 0.003, 0.097). `tools\assets\make_models.py heads` makes the ones that are there from the table `HEADS`.
- `head.json`, for the right hand; the left one is its mirror image:
  - `controllers`: what SteamVR calls it (`Prop_ControllerType_String`; the log has it at the start). A controller that no folder names looks like the Quest 3;
  - `face_deg`, `face_roll_deg`: how the face with the buttons lies;
  - `trigger`, `ministick`: the points around which they turn;
  - `palm`, optional: where the palm is on the controller, if the "handgrip" of SteamVR is not in the middle of the hand.

A controller that SteamVR cannot translate from `oculus_touch` also needs bindings: `tools\assets\make_input_manifest.py`. `--controller NAME` with `--picture` shows a profile with it.

### Adding your own joystick

1. Copy the folder `assets\controls\stick_basic` under a new name, `stick_f16` for example. For a throttle, `throttle_basic` or `throttle_flat`.
2. Replace `model.glb` with a model from Blender: metres, +Y up, -Z away from the pilot, origin at the centre of the base. Name the moving part `handle`; the rest as you like.
3. In `control.json` adjust:
   - `name`: the name in the menu, in English; translations are in `assets\lang`;
   - `variant`: with `"variant_of": "stick_basic"` it is one more model of the joystick: its tile in "Add a control" stands beside that one with this short name below, and "Properties" → "Model" changes one for the other; delete both lines for a control of its own;
   - `bounds`: a sphere that the model fits into in any position, otherwise it is cut off;
   - `pivot`: the point around which the handle swings; for a throttle `travel` is the vector of its travel;
   - `grip`: where a hand takes hold and from how far;
   - `place`, optional: where to put a new one, metres from the head.
4. The buttons of the controller on the handle are optional. The block `head` says where in the model the controller itself is. AnyCockpit puts the upper part of the player's own controller there, whichever it is, and the hand sits exactly on the handle. So the model ends where the fingers do. To have buttons of your own shape, add the nodes `trigger`, `lower`, `upper`, `ministick` and `rest`: they move and light up together with the real ones, and nothing else is put there. Nodes ending in `_left` and `_right` are visible only for that hand. If you do not need the buttons, delete the block `head`.
5. Restart AnyCockpit: the model appears in "Add a control". Nothing has to be built again.
