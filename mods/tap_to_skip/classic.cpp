// SPDX-License-Identifier: GPL-3.0-or-later
// tap-to-skip: a tap counts the remaining birds of a won level at once.
//
// A tap on no HUD button does what the game's skip button does once every pig is
// gone (skipToLevelEnd). A level that is not won yet ends as without the mod:
// falling blocks can still pop pigs.
#include "common/game_scripts.hpp"
#include "mod.hpp"

namespace {

constexpr const char* kLua = R"(
local function can_skip()
    local g = gamelua
    if g.g_skip_to_level_end or g.skipInput then return false end
    if g.flyingBird and g.birdSpecialtyAvailable then return false end  -- that tap is the ability
    return g.levelCompleted and g.isLevelSucceeding()
end

local pointer = GameHud.onPointerEvent
function GameHud:onPointerEvent(event, x, y, ...)
    local results = {pointer(self, event, x, y, ...)}
    if event == 'LRELEASE' and results[1] == nil and not (self:getChild('pausePage') or {}).visible
        and can_skip() then
        gamelua.skipToLevelEnd()
        local button = self:getChild('skip_button')
        if button then button.state = 'CLICKED' end
    end
    return unpack(results)
end
)";

class TapToSkip final : public slingshot::Mod {
public:
    TapToSkip() { slingshot::mods::append_lua("data/scripts/menus/GameHud.lua", kLua); }
};

}  // namespace

SLINGSHOT_MOD(TapToSkip, "tap-to-skip", "Tap anywhere to count the remaining birds of a won level at once");
