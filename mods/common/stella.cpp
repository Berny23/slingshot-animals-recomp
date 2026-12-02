// SPDX-License-Identifier: GPL-3.0-or-later
// Stella: fixes for screen sizes, always on (not a mod).
//
// On a new screen size the game lays out its frames and recalculates the
// cameras (screenDimensionsChanges), but the island map's level limits, which
// decide its zoom, are set only when the map opens (IslandMap:onEntry). The map
// then keeps the zoom of the old size: on a narrower window it is cut off at
// the sides. They are set again here, as onEntry does.
//
// A level places its theme layers (native_refreshThemeSystem) from the
// cameras' tops. The game was made for screens up to 16:9 (Android shows it
// letterboxed to 16:9 on wider phones); on a wider screen the dark foreground
// bushes end up far too high and cover the level. While the layers are placed,
// each camera's distance from its centre to its top is scaled by 16:9 over the
// screen's aspect ratio. The cameras the game plays with stay as they are.
#include "common/game_scripts.hpp"
#include "recomp/game.hpp"

namespace {

constexpr const char* kLua = R"(
local changed = screenDimensionsChanges
if changed then
    function screenDimensionsChanges(...)
        local results = {changed(...)}
        local root = menuManager and menuManager.currentRoot
        local map = root and root:getChild('IslandMap')
        if map and map.entered and gameCamera and recalculateLevelLimits then
            recalculateLevelLimits(gameCamera:getEdgeCameras())
            gameCamera:updateActiveCameras()
        end
        return unpack(results)
    end
end

local refreshTheme = native_refreshThemeSystem
if refreshTheme then
    function native_refreshThemeSystem(...)
        local cameras = gameCamera and gameCamera.resolutionCorrectedCameras
        local w, h = screenWidth, screenHeight
        if not (cameras and g_respectLevelLimits and w and h and w * 9 > h * 16) then
            return refreshTheme(...)
        end
        local scale = h * 16 / (w * 9)
        local tops = {}
        for i, c in ipairs(cameras) do
            tops[i] = c.top
            if c.py > c.top then c.top = c.py - (c.py - c.top) * scale end
        end
        local results = {refreshTheme(...)}
        for i, c in ipairs(cameras) do c.top = tops[i] end
        return unpack(results)
    end
end
)";

const bool registered = [] {
    slingshot::mods::append_lua(recomp::game.main_script, kLua);
    return true;
}();

}  // namespace
