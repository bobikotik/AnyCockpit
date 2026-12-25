---
name: new-profile
description: Make an AnyCockpit profile for a game by its name - find out its controls, lay them out on the virtual joystick, throttle and buttons, check and describe the result. Use when asked to make or add a profile for a game.
argument-hint: Name of the game [wishes]
---

Make an AnyCockpit profile for the game: $ARGUMENTS

1. Read all of `templates/README.md`, and `templates/REFERENCE.md`. This is the complete task: steps, rules, what the result must be. No need to read the code.
2. Look at a finished example: `examples/Ace-Combat-8` for a gamepad, `examples/EVERSPACE-2` for vJoy (in the repository; a release has only the templates).
3. Go through steps 1-8 of the guide. Look for the controls of the game on the internet and in the files of the installed game (read only); write the sources into the note.
4. Repeat `--check` and look at the pictures until there are no errors or warnings.
5. In the repository, put the finished profile into `examples/GAME/` (git sees nothing in `profiles/`) and make a local commit of your own files only, by name (not `git add -A`: the working folder may have edits by the player). Do not push it.

Work on your own; where there is a reasonable default, decide yourself and mention it in the report. Ask only if a profile with that name already exists, if files outside the repository have to be changed, or if the profile would be useless without the player's answer. If there is nobody to ask, do not do it and say so in the report.

Report briefly, in the language of the player: what was done, what to turn on in the game, how to start, what to check in the headset.
