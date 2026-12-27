// SPDX-License-Identifier: GPL-3.0-or-later
// pig-days-map: the Pig Days map reaches the end of its last page on wide screens.
//
// LSPigDayLayout (seasons_layouts.lua) builds the map of three tiles a page
// (CELEBRATION_MAP_1 to _4 in turn) between a start and an end piece, scaled to
// the screen height, while a page is a screen wide. From about 2.1:1 the map ends
// within the last page. After the layout of page 1 places them, the mod adds tiles
// until the map reaches the last page's right edge and puts the end piece at that
// edge, over the last tile; tiles a narrower screen no longer needs are hidden.
#include "common/game_scripts.hpp"
#include "mod.hpp"

namespace {

constexpr const char* kLua = R"(
local function width(image) return (_G.res.getSpriteBounds(image.image)) end

local function index_of(list, item)
    for i, v in ipairs(list) do if v == item then return i end end
end

local function extend(frame, page)
    local pages = #getLocalEpisode(page.episode).pages
    local count = pages * 3  -- the game's tiles
    local previous = frame:getChild('PigsDayBackground_' .. count)
    local finish = frame:getChild('PigsDayBackground_END')
    if not previous or not finish then return end
    local scale = previous.scaleX
    local x = math.floor(previous.x + width(previous) / 2 * scale)  -- right edge, as the layout counts
    local reach = pages * screenWidth  -- the last page's right edge
    local i, added = count, false
    while true do
        i = i + 1
        local tile = frame:getChild('PigsDayBackground_' .. i)
        if x >= reach then
            if not tile then break end
            tile.visible = false
        else
            if not tile then
                tile = ui.Image:new()
                tile.name = 'PigsDayBackground_' .. i
                tile:setImage('CELEBRATION_MAP_' .. ((i - 1) % 4 + 1))
                frame:addChild(tile)
                -- drawn with the other tiles, under the level buttons
                local children = frame.children
                table.remove(children, index_of(children, tile))
                table.insert(children, index_of(children, previous) + 1, tile)
            end
            tile.visible = true
            local w = width(tile)
            x = math.floor(x + w / 2 * scale)
            tile.x, tile.y, tile.scaleX, tile.scaleY = x, screenHeight / 2, scale, scale
            x = math.floor(x + w / 2 * scale)
            previous, added = tile, true
        end
    end
    -- else the game's map is long enough and keeps its end piece
    if added then finish.x = math.floor(reach - width(finish) / 2 * scale) end
end

local layout = LSPigDayLayout.layout
function LSPigDayLayout.layout(frame, page, ...)
    local results = {layout(frame, page, ...)}
    if page.index == 1 then extend(frame, page) end
    return unpack(results)
end
)";

class PigDaysMap final : public slingshot::Mod {
public:
    PigDaysMap() { slingshot::mods::append_lua("data/scripts/menus/seasons_layouts.lua", kLua); }
};

}  // namespace

SLINGSHOT_MOD(PigDaysMap, "pig-days-map", "The Pig Days map fills its last page on wide screens");
