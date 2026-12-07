// SPDX-License-Identifier: GPL-3.0-or-later
// Shared mod helper: where the bird and the level's buttons are, for mods that
// play with touches a player would make (keyboard, gamepad-controls).
//
// A script in the game (one per game, level_adapters.cpp) reports each change;
// positions are game pixels. install() starts it once, whichever mod asks first.
#pragma once

#include <cstdint>
#include <string>

namespace slingshot::mods::level {

struct Point {
    bool set = false;
    float x = 0, y = 0;
};

struct Status {
    bool playing = false;  // a level is played, nothing over it
    bool flying = false;   // a bird flies and a tap triggers its ability
    Point bird;            // the bird ready in the slingshot (on the screen)
    bool release_shoots = false;  // a bird let go at its rest position is shot (no way to put it back)
    float reach = 0;       // the finger distance of the strongest shot
    Point rest;            // where the last bird ready rested, also while it is pulled
    float rest_reach = 0;  // reach there now (the camera may zoom while the bird is pulled)
    Point restart, next;   // the shown restart / next level button
    std::string level;     // the level's name
    uint64_t bird_moved_ns = 0;  // SDL_GetTicksNS() when the bird's position last changed
};

// Starts the script. Call from a mod's constructor.
void install();
// The latest report.
Status status();
// The game's own switch between the close and the far view, where it has one:
// runs in the game on its next frame.
void toggle_zoom();

// The adapter of this game: Lua defining
//   LV.playing()     a level is played, nothing over it
//   LV.bird()        x, y, reach: the bird ready in the slingshot and the
//                    finger distance of the strongest shot, screen pixels
//   LV.flying()      a bird flies and a tap triggers its ability
//   LV.button(name)  x, y of the shown 'restart' or 'next' button
//   LV.level()       the level's name
//   LV.zoom()        optional: toggle_zoom
//   LV.release_shoots  optional: true where a bird let go at its rest position is shot
const char* adapter_lua();

}  // namespace slingshot::mods::level
