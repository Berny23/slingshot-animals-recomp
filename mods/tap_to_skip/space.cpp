// SPDX-License-Identifier: GPL-3.0-or-later
// tap-to-skip: a tap counts the remaining birds of a won level at once.
//
// A won level counts the remaining birds every 0.5 s (the level mode's
// updateLevelEnding); a tap on no HUD button counts them all at once.
#include "common/game_scripts.hpp"
#include "mod.hpp"

namespace {

constexpr const char* kLua = R"(
local function skip_won(mode)
    for _ = 1, 100 do
        if not getNextBird(birdsLeftCounter) then break end
        birdBuffTimer = -1  -- the next bird's turn
        mode:updateLevelEnding(0)
    end
    levelCompleteTimer = math.min(levelCompleteTimer or 0, 0.001)
end

local Hud = menu.GameHud
local pointer = Hud.onPointerEvent
function Hud:onPointerEvent(event, x, y, ...)
    local results = {pointer(self, event, x, y, ...)}
    if event ~= 'LRELEASE' or results[1] ~= nil or (self:getChild('pausePage') or {}).visible then
        return unpack(results)
    end
    local mode = objects and objects.levelMode
    if flyingBird and birdSpecialtyAvailable then  -- that tap is the ability
    elseif levelCompleted and (levelCompleteTimer or 0) > 0 and mode and mode.updateLevelEnding then
        skip_won(mode)
    end
    return unpack(results)
end
)";

class TapToSkip final : public slingshot::Mod {
public:
    TapToSkip() { slingshot::mods::append_lua("data/scripts/menu/GameHud.lua", kLua); }
};

}  // namespace

SLINGSHOT_MOD(TapToSkip, "tap-to-skip", "Tap anywhere to count the remaining birds of a won level at once");
