// SPDX-License-Identifier: GPL-3.0-or-later
// tap-to-skip: a tap counts the remaining birds of a won level at once.
//
// A won level counts the remaining birds every 0.5 s (updateLevelEnding); a tap
// counts them all at once. Taps on the HUD strip at the top left (pause, Mighty
// Eagle, power-ups) stay what they are, and so does a tap that is the flying
// bird's ability.
#include <string>

#include "common/game_scripts.hpp"
#include "common/script_link.hpp"
#include "mod.hpp"
#include "recomp/game.hpp"

namespace {

constexpr const char* kLua = R"(
local HUD_W, HUD_H = 0.5, 0.16  -- the HUD strip, fractions of the screen

local function popup_open()
    local engine = menuengine and menuengine.instance
    return engine ~= nil and engine.popupManager ~= nil and engine.popupManager:isPopupVisible()
end
local function skip_won()
    for _ = 1, 100 do
        if not getNextBird(birdsLeftCounter) then break end
        birdBuffTimer = -1  -- the next bird's turn
        updateLevelEnding(0)
    end
    levelCompleteTimer = G.math.min(levelCompleteTimer or 0, 0.001)
end
each_frame(function()
    if not (keyReleased and keyReleased.LBUTTON) then return end
    if not (sm and sm.scenes and sm.currentScene == sm.scenes.game) or popup_open() then return end
    if cursor.x < screenWidth * HUD_W and cursor.y < screenHeight * HUD_H then return end
    if flyingBird and birdSpecialtyAvailable then return end  -- that tap is the ability
    if levelCompleted and (levelCompleteTimer or 0) > 0 then skip_won() end
end)
)";

class TapToSkip final : public slingshot::Mod {
public:
    TapToSkip() {
        slingshot::mods::append_lua(recomp::game.main_script, std::string(slingshot::mods::kEachFrameLua) + kLua);
    }
};

}  // namespace

SLINGSHOT_MOD(TapToSkip, "tap-to-skip", "Tap anywhere to count the remaining birds of a won level at once");
