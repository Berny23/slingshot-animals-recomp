// SPDX-License-Identifier: GPL-3.0-or-later
// mouse-wheel for Seasons (see mouse_wheel.hpp).
#include "mouse_wheel/mouse_wheel.hpp"

namespace {

constexpr const char* kAdapter = R"(
function WH.in_level()
    local root = menuManager and menuManager.menus and menuManager.menus.root
    return root ~= nil and root.name == 'gameHud'
end
)";

// The Pig Challenge's two pages, which a swipe changes: the wheel turns them,
// and on the weekend page it scrolls the leaderboard (its right part).
constexpr const char* kTournamentMenu = R"(
local BOARD_LEFT = 0.6  -- of the screen width
local pointer = SeasonsTournamentMenu.onPointerEvent
function SeasonsTournamentMenu:onPointerEvent(event, x, y, ...)
    local cursor = gamelua.cursor
    if event ~= 'WHEEL' or (self.currentPage == 1 and x >= screenWidth * BOARD_LEFT) then
        return pointer(self, event, x, y, ...)
    end
    local notches = cursor.wheel or 0
    if self.pageChangeTo == nil and cursor.wheelId ~= self.wheelId and notches ~= 0 then
        self.wheelId = cursor.wheelId
        local page = notches < 0 and 1 or 0
        if page ~= self.currentPage then self.pageChangeTo = page end
    end
    cursor.wheel = 0  -- not for the leaderboard
    local results = {pointer(self, event, x, y, ...)}
    cursor.wheel = notches
    return unpack(results)
end
)";

// Free scrolling frames (the Pig Days pages) follow only a drag's inertia: the
// target anchor bounds them at the ends but does not move them. Here a notch
// slides the frame to the next anchor (page) in its direction.
constexpr const char* kFreeScrollFrame = R"(
local function next_anchor(anchors, x, dir)
    if dir > 0 then
        for i = 1, #anchors do if anchors[i].x > x + 1 then return i end end
        return #anchors
    end
    for i = #anchors, 1, -1 do if anchors[i].x < x - 1 then return i end end
    return 1
end
local pointer = ui.ScrollFrame.onPointerEvent
function ui.ScrollFrame:onPointerEvent(event, x, y, ...)
    if event == 'LPRESS' then self.wheelAnchor = nil end  -- a drag takes over
    if event ~= 'WHEEL' or not self.freeScroll then return pointer(self, event, x, y, ...) end
    local cursor = gamelua.cursor
    local notches = cursor.wheel or 0
    local anchors = self.anchors or {}
    if notches ~= 0 and cursor.wheelId ~= self.wheelId and #anchors > 0 and not self.dragging
            and (not self.clip or (cursor.x >= self.clip.x and cursor.y >= self.clip.y
                                   and cursor.x < self.clip.x + self.clip.w and cursor.y < self.clip.y + self.clip.h)) then
        self.wheelId = cursor.wheelId
        local index = self.wheelAnchor
        local from = index and anchors[index] and anchors[index].x or self.scroll.x
        for _ = 1, math.abs(notches) do
            index = next_anchor(anchors, from, notches < 0 and 1 or -1)
            from = anchors[index].x
        end
        self.wheelAnchor, self.target_anchor = index, index
    end
    cursor.wheel = 0  -- the anchor steps for frames that snap
    local results = {pointer(self, event, x, y, ...)}
    cursor.wheel = notches
    return unpack(results)
end
local updateSelf = ui.ScrollFrame.updateSelf
function ui.ScrollFrame:updateSelf(dt, ...)
    local results = {updateSelf(self, dt, ...)}
    local anchor = self.wheelAnchor and (self.anchors or {})[self.wheelAnchor]
    if anchor and self.dragging then
        self.wheelAnchor = nil
    elseif anchor then
        local s = self.scroll
        local k = math.min(1, dt * 8)  -- as the anchor approach at velocity 8
        s.x, s.y = s.x + (anchor.x - s.x) * k, s.y + (anchor.y - s.y) * k
        if math.abs(anchor.x - s.x) < 0.5 and math.abs(anchor.y - s.y) < 0.5 then
            s.x, s.y = anchor.x, anchor.y
            self.wheelAnchor = nil
        end
        s.prevX, s.prevY, s.inertiaX, s.inertiaY = s.x, s.y, 0, 0
    end
    return unpack(results)
end
)";

}  // namespace

SLINGSHOT_MOUSE_WHEEL_MOD(kAdapter, {{"data/scripts/ui_components/ScrollFrame2.lua",
                                      slingshot::mods::mouse_wheel::kScrollFrameLua},
                                     {"data/scripts/ui_components/ScrollFrame2.lua", kFreeScrollFrame},
                                     {"data/scripts/menus/tournament/seasons_tournament_menu.lua", kTournamentMenu}});
