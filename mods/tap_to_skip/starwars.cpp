// SPDX-License-Identifier: GPL-3.0-or-later
// tap-to-skip: a tap counts the remaining birds of a won level at once.
//
// A won level counts the remaining birds every 0.5 s (updateLevelEnding); a tap
// on no HUD button counts them all at once.
#include "common/game_scripts.hpp"
#include "mod.hpp"

namespace {

constexpr const char* kLua = R"(
local G = _G
local function skip_won(g)
    for _ = 1, 100 do
        if not g.getNextBird(g.birdsLeftCounter) then break end
        g.birdBuffTimer = -1  -- the next bird's turn
        g.updateLevelEnding(0)
    end
    g.levelCompleteTimer = G.math.min(g.levelCompleteTimer or 0, 0.001)
end

local pointer = GameHud.onPointerEvent
function GameHud:onPointerEvent(event, x, y, ...)
    local results = {pointer(self, event, x, y, ...)}
    local g = gamelua
    if event ~= 'LRELEASE' or results[1] ~= nil or (self:getChild('pausePage') or {}).visible
        or not g.isInGameMode() then
        return G.unpack(results)
    end
    if g.flyingBird and g.birdSpecialtyAvailable then  -- that tap is the ability
    elseif g.levelCompleted and (g.levelCompleteTimer or 0) > 0 then
        skip_won(g)
    end
    return G.unpack(results)
end
)";

class TapToSkip final : public slingshot::Mod {
public:
    TapToSkip() { slingshot::mods::append_lua("data/scripts/menus/GameHud.lua", kLua); }
};

}  // namespace

SLINGSHOT_MOD(TapToSkip, "tap-to-skip", "Tap anywhere to count the remaining birds of a won level at once");
