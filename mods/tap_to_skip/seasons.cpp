// SPDX-License-Identifier: GPL-3.0-or-later
// tap-to-skip: a tap counts the remaining birds of a won level at once.
//
// A won level counts the remaining birds one by one; a tap on no HUD button does
// what the HUD's skip button does (skipToLevelEnd), which Seasons never shows.
#include "common/game_scripts.hpp"
#include "mod.hpp"

namespace {

constexpr const char* kLua = R"(
local function skip()
    local g = gamelua
    if g.g_skip_to_level_end or g.skipInput then return end
    if g.flyingBird and g.birdSpecialtyAvailable then return end  -- that tap is the ability
    if g.levelCompleted and (g.levelCompleteTimer or 0) > 0 then g.skipToLevelEnd() end
end

local pointer = GameHud.onPointerEvent
function GameHud:onPointerEvent(event, x, y, ...)
    local results = {pointer(self, event, x, y, ...)}
    if event == 'LRELEASE' and results[1] == nil and not (self:getChild('pausePage') or {}).visible then
        skip()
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
