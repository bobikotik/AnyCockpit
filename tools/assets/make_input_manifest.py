"""Generates the SteamVR Input manifest and default bindings in assets/input/.

Run after changing actions or adding a controller: python tools/assets/make_input_manifest.py
"""
import json
import pathlib

OUT = pathlib.Path(__file__).resolve().parents[2] / "assets" / "input"
SET = "/actions/main"
HANDS = ("left", "right")
INPUTS = {"pose": "pose", "aim": "pose", "grip": "vector1", "trigger": "vector1", "stick": "vector2",
          "stick_click": "boolean", "lower": "boolean", "upper": "boolean", "thumbrest": "boolean"}
XY_AB = {"left": ("x", "y"), "right": ("a", "b")}
AB_AB = {"left": ("a", "b"), "right": ("a", "b")}
# controller_type: (thumbstick name, lower/upper button per hand, grip component)
CONTROLLERS = {
    "oculus_touch": ("joystick", XY_AB, ("trigger", "pull")),
    "frame_controller": ("thumbstick", {"left": ("dpad_down", ("dpad_up", "dpad_left", "dpad_right")), "right": ("a", "b")}, ("trigger", "pull")),
    "knuckles": ("thumbstick", AB_AB, ("force_sensor", "force")),
}

# Hands without controllers, as Virtual Desktop and Steam Link hand them to SteamVR. They have no buttons and do not vibrate;
# src/core/hand.cpp makes the rest out of the skeleton.
BARE_HANDS = ("vd_hand_controller", "svl_hand_interaction_augmented")


def bare_bindings(controller):
    sources, poses, skeletons = [], [], []
    for hand in HANDS:
        root = f"/user/hand/{hand}"
        for path, name in (("grip", "grip"), ("index_pinch", "trigger")):
            sources.append({"path": f"{root}/input/{path}", "mode": "trigger", "inputs": {"pull": {"output": f"{SET}/in/{name}_{hand}"}}})
        poses += [{"output": f"{SET}/in/pose_{hand}", "path": f"{root}/pose/raw"}, {"output": f"{SET}/in/aim_{hand}", "path": f"{root}/pose/tip"}]
        skeletons.append({"output": f"{SET}/in/skeleton_{hand}", "path": f"{root}/input/skeleton/{hand}"})
    return {"action_manifest_version": 0, "controller_type": controller, "name": "AnyCockpit default",
            "bindings": {SET: {"sources": sources, "poses": poses, "skeleton": skeletons}}}


def bindings(controller):
    stick, buttons, (grip_mode, grip_input) = CONTROLLERS[controller]
    sources, poses, haptics, skeletons = [], [], [], []

    def source(path, mode, **inputs):
        sources.append({"path": path, "mode": mode, "inputs": {k: {"output": v} for k, v in inputs.items()}})

    for hand in HANDS:
        root, action = f"/user/hand/{hand}", lambda name: f"{SET}/in/{name}_{hand}"
        source(f"{root}/input/grip", grip_mode, **{grip_input: action("grip")})
        source(f"{root}/input/trigger", "trigger", pull=action("trigger"))
        source(f"{root}/input/{stick}", "joystick", position=action("stick"), click=action("stick_click"))
        for name, some in zip(("lower", "upper"), buttons[hand]):
            for button in [some] if isinstance(some, str) else some:
                source(f"{root}/input/{button}", "button", click=action(name))
        if controller == "oculus_touch":
            source(f"{root}/input/thumbrest", "button", touch=action("thumbrest"))
        poses.append({"output": action("pose"), "path": f"{root}/pose/handgrip"})
        poses.append({"output": action("aim"), "path": f"{root}/pose/tip"})
        skeletons.append({"output": action("skeleton"), "path": f"{root}/input/skeleton/{hand}"})
        haptics.append({"output": f"{SET}/out/haptic_{hand}", "path": f"{root}/output/haptic"})
    return {"action_manifest_version": 0, "controller_type": controller, "name": "AnyCockpit default",
            "bindings": {SET: {"sources": sources, "poses": poses, "haptics": haptics, "skeleton": skeletons}}}


def write(name, data):
    (OUT / name).write_text(json.dumps(data, indent=1) + "\n", encoding="utf-8")


OUT.mkdir(parents=True, exist_ok=True)
actions = [{"name": f"{SET}/in/{n}_{h}", "type": t, "requirement": "optional"} for h in HANDS for n, t in INPUTS.items()]
actions += [{"name": f"{SET}/in/skeleton_{h}", "type": "skeleton", "skeleton": f"/skeleton/hand/{h}", "requirement": "optional"}
            for h in HANDS]
actions += [{"name": f"{SET}/out/haptic_{h}", "type": "vibration"} for h in HANDS]
write("actions.json", {
    "default_bindings": [{"controller_type": c, "binding_url": f"bindings_{c}.json"} for c in (*CONTROLLERS, *BARE_HANDS)],
    "actions": actions, "action_sets": [{"name": SET, "usage": "leftright"}], "localization": []})
for c in CONTROLLERS:
    write(f"bindings_{c}.json", bindings(c))
for c in BARE_HANDS:
    write(f"bindings_{c}.json", bare_bindings(c))
