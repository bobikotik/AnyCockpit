# Ace Combat 8

Copy `AC8.json` into the folder `profiles` of AnyCockpit and install [ViGEmBus](https://github.com/nefarius/ViGEmBus/releases). The game sees an Xbox gamepad, its layout stays the standard one, and nothing has to be set up in it. For full roll turn on the Expert controls in the game. Steam Input is better off for this game: it has a dead zone of its own.

**UEVR.** The profile AC8-VR requires OpenXR, and Virtual Desktop normally hands OpenXR games to its own runtime VDXR, in which AnyCockpit cannot be seen. So before starting the game: Virtual Desktop Streamer → Options → OpenXR Runtime → SteamVR. In UEVR still choose OpenXR. Order of starting: SteamVR, AnyCockpit, the game, injecting UEVR. To give the other games VDXR back, change the setting back.

| Hand | Action |
|---|---|
| Joystick: lean, twist of the wrist | roll and pitch, yaw |
| Joystick: trigger, A, B | gun, missile or special weapon, change target |
| Joystick: tap on the thumb rest, stick click, thumbstick | change weapon, view, camera |
| Throttle: forward, middle, back | accelerate, cruising speed, brake |
| Throttle: trigger | high-G turn: both triggers at once |
| Throttle: X, Y, stick click | change weapon, countermeasures, radar |
| Throttle: thumbstick | orders to wingmen |
| Buttons PAUSE, AUTO, GEAR | pause, autopilot (key Z), landing gear (key R) |

Roll and pitch have a "Game threshold" of 18 %: players report that the game has a dead zone of its own of about 20 %. If the aircraft drifts, lower it; if it answers sluggishly near the centre, raise it.

## Checked

- [x] in the headset, December 2026: works together with the UEVR profile AC8-VR
