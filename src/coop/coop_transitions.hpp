#pragma once

// coop-transitions (Jep 11-23): the Transitions setting (game.coop_fast_transitions; Options > Co-op), one switch for every speed-up.
// Normal (the default): every transition as the game has it. Fast: each fade, black screen and card at its shortest; the characters'
// and the world's animations (the dungeon's walk-in, a door's opening) keep their length either way. The setting is the session's:
// a link plays by the host's value (netplay_hello.cpp: Hello bit 6, a shared key), single player by its own.
// DC_COOP_MUTATE=transitions_normal (the Fast tests' twin): always Normal.

// Fast transitions on now.
bool CoopFastTransitions();

// The house doors' fade-out (in: GotoInterior, out: the room's door), in frames: Normal 100 (retail), Fast 10 (the door's own least
// wait: its stage ends no sooner than ten frames in).
int CoopHouseDoorFadeFrames();

// A transition is running here (Fast on, in a town or a dungeon, no story scene: a town's or room's scene, a dungeon's event):
// the screen's fades shortened (editloop3.cpp's EdFadeIn/EdFadeOut, dispctrl.cpp's CDispCtrl fades).
bool CoopTransitionHere();
// A fade of frames frames: at most kFastFadeFrames under a transition (frames <= 0: as given).
int CoopTransitionFadeFrames(int frames);
// A CDispCtrl fade's speed (alpha a tick out of 128): at least 128 / kFastFadeFrames under a transition.
float CoopTransitionFadeSpeed(float speed);
inline constexpr int kFastFadeFrames = 10;
