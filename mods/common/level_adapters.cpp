// SPDX-License-Identifier: GPL-3.0-or-later
// The level status adapters of the games (see level_status.hpp).
#include <cstring>

#include "level_status.hpp"
#include "recomp/game.hpp"

namespace slingshot::mods::level {
namespace {

// For menus built from `ui` Frames (children, visible, returnValue):
// find_button(frame, value) gives the screen position of the shown, enabled
// button returning `value`. Frames place themselves with getPositionOnScreen or
// transformToScreen, or else by x, y (the centre of a button) within their
// parent.
#define FRAME_BUTTONS_LUA R"(
local function find_button(frame, value, left, top)
    left, top = left or 0, top or 0
    for _, child in _G.ipairs(frame and frame.children or {}) do
        if child.visible ~= false then
            local cx, cy = left + (child.x or 0), top + (child.y or 0)
            if child.returnValue == value and child.enabled ~= false then
                local at = child.getPositionOnScreen or child.transformToScreen
                local x, y = cx, cy
                if at then x, y = at(child, 0, 0) end
                if x and x >= 0 and y >= 0 and x < screenWidth and y < screenHeight then return x, y end
            end
            local x, y = find_button(child, value, cx, cy)
            if x then return x, y end
        end
    end
end
local VALUES = {restart = 'RESTART_LEVEL', next = 'NEXT_LEVEL'}
)"

// The screen position of the bird and the screen length of `band` physics
// units; the bird's rest position is kept for LV.rest.
#define SCREEN_OF_LUA R"(
local function on_screen(bird, band)
    LV.rest = {x = bird.x, y = bird.y, band = band}
    return LV.to_screen(LV.rest)
end
local function world_bird() return currentBirdName and objects and objects.world and objects.world[currentBirdName] end
)"

constexpr const char* kClassic = FRAME_BUTTONS_LUA SCREEN_OF_LUA R"(
local function popup_open()
    for _, child in _G.ipairs(notificationsFrame and notificationsFrame.children or {}) do
        if child.visible ~= false and child.name ~= 'IngameCurrencyFrame' and child.name ~= 'loading' then return true end
    end
    return false
end
local function root() return menuManager and menuManager.menus and menuManager.menus.root end
function LV.playing()
    local r = root()
    if _G.levelMaker and _G.levelMaker.editing then return false end  -- level-maker's editor
    return r ~= nil and r.name == 'gameHud' and not skipInput and not levelCompleted and not popup_open()
end
function LV.bird()
    local slingshot = SlingshotSystem and SlingshotSystem:instance()
    local bird = world_bird()
    if not bird or not slingshot or slingshot:isBirdDragged() then return nil end
    if slingshot.isSlingshotAvailable and not slingshot:isSlingshotAvailable() then return nil end
    return on_screen(bird, slingshot.getRubberBandMaxLength and slingshot:getRubberBandMaxLength() or 5)
end
function LV.flying() return flyingBird ~= nil and birdSpecialtyAvailable == true end
function LV.level() return levelName end
function LV.button(name)
    if popup_open() then return nil end
    return find_button(root(), VALUES[name])
end
function LV.zoom() if cameraSystem then cameraSystem:toggleBetweenCloseAndFarZoom() end end
)";

constexpr const char* kRio = SCREEN_OF_LUA R"(
local BAND = 5.4  -- the rubber band's full stretch, physics units

LV.release_shoots = true  -- a bird let go at its rest position falls off the slingshot

local function in_scene(name) return sm ~= nil and sm.scenes ~= nil and sm.currentScene == sm.scenes[name] end
local function popup_open()
    local engine = menuengine and menuengine.instance
    return engine ~= nil and engine.popupManager ~= nil and engine.popupManager:isPopupVisible()
end
function LV.playing() return in_scene('game') and not levelCompleted and not popup_open() end
function LV.bird()
    if not birdReady or dragStarted then return nil end
    local bird = world_bird()
    if bird then return on_screen(bird, BAND) end
end
-- flyingBird stays set after the bird landed.
function LV.flying() return not birdReady and flyingBird ~= nil and birdSpecialtyAvailable == true end
function LV.level() return levelName end
local ITEMS = {restart = 'restart', next = 'nextLevel'}
function LV.button(name)
    local scene = sm and sm.currentScene
    for _, page in _G.pairs(scene and scene.pages or {}) do
        local item = page.visible and page.items and page.items[ITEMS[name]]
        if item and item.visible ~= false and item.enabled ~= false and item.action then
            return (page.x or 0) + (item.x or 0), (page.y or 0) + (item.y or 0)
        end
    end
end
function LV.zoom() if toggleZoom then toggleZoom() end end
)";

constexpr const char* kSeasons = FRAME_BUTTONS_LUA SCREEN_OF_LUA R"(
local BAND = 5.4  -- the rubber band's full stretch, physics units

local function root() return menuManager and menuManager.menus and menuManager.menus.root end
local function hud()
    local r = root()
    return r and r.name == 'gameHud' and r or nil
end
local function popup_open()
    for _, child in _G.ipairs(notificationsFrame and notificationsFrame.children or {}) do
        if child.visible ~= false and child.name ~= 'IngameCurrencyFrame' and child.name ~= 'loading' then return true end
    end
    return false
end
function LV.playing()
    local h = hud()
    if not h or skipInput or levelCompleted or popup_open() then return false end
    local pause = h:getChild('pausePage')
    return not (pause and pause.visible)
end
function LV.bird()
    if not birdReady or birdSelected then return nil end
    local bird = world_bird()
    if bird then return on_screen(bird, BAND * (g_slingshot_power or 1)) end
end
-- flyingBird stays set after the bird landed.
function LV.flying() return not birdReady and flyingBird ~= nil and birdSpecialtyAvailable == true end
function LV.level() return levelName end
function LV.button(name)
    local x, y = find_button(notificationsFrame, VALUES[name])
    if x then return x, y end
    return find_button(root(), VALUES[name])
end
function LV.zoom() if toggleZoom then toggleZoom() end end
)";

constexpr const char* kSpace = FRAME_BUTTONS_LUA SCREEN_OF_LUA R"(
local BAND = 5.4  -- the rubber band's full stretch, physics units
-- The bird stops at the band's full stretch, but the shot gets stronger until
-- the finger is 2.2 (straight back) to 2.9 (diagonally) times as far.
local FULL_SHOT = 2.5

local function menus() return GameSystem and GameSystem.menuManager end
function LV.playing()
    local top = menus() and menus():getTopFrame()
    if not top or top.name ~= 'gameHud' or levelCompleted or levelFailed then return false end
    local pause = top:getChild('pausePage')
    return not (pause and pause.visible)
end
function LV.bird()
    if not birdReady or selectedBird then return nil end
    local bird = world_bird()
    if bird then return on_screen(bird, BAND * FULL_SHOT) end
end
-- flyingBird stays set after the bird landed.
function LV.flying() return not birdReady and flyingBird ~= nil and birdSpecialtyAvailable == true end
function LV.level() return levelName end
function LV.button(name) return find_button(menus() and menus():getRoot(), VALUES[name]) end
)";

// Star Wars and Star Wars II.
#define STAR_WARS_LUA(band) FRAME_BUTTONS_LUA SCREEN_OF_LUA \
    "local BAND = " band "  -- the rubber band's full stretch, physics units, until shootMaxLength is set\n" R"(
-- The bird stops at the band's full stretch, but the shot gets stronger until
-- the finger is 2.2 (straight back) to 2.9 (diagonally) times as far.
local FULL_SHOT = 2.5
local function root() return menuManager and menuManager.currentRoot end
function LV.playing()
    local r = root()
    local hud = r and r:getChild('gameHud')
    if not hud or not isInGameMode() or levelCompleted or levelFailed then return false end
    local pause = hud:getChild('pausePage')
    return not (pause and pause.visible)
end
function LV.bird()
    if not birdReady or dragStarted then return nil end
    local bird = world_bird()
    if bird then return on_screen(bird, (shootMaxLength or BAND) * FULL_SHOT) end
end
-- flyingBird stays set after the bird landed.
function LV.flying() return not birdReady and flyingBird ~= nil and birdSpecialtyAvailable == true end
function LV.level() return levelName end
function LV.button(name) return find_button(root(), VALUES[name]) end
function LV.zoom() toggleZoom() end
)"

constexpr const char* kStarWars = STAR_WARS_LUA("5.4");
constexpr const char* kStarWars2 = STAR_WARS_LUA("0.405");

constexpr const char* kStella = FRAME_BUTTONS_LUA SCREEN_OF_LUA R"(
local function root() return menuManager and menuManager.currentRoot end
function LV.playing()
    local r = root()
    local hud = r and r:getChild('gameHud')
    if not hud or not isInGameMode() or g_levelCompleted or g_levelFailed then return false end
    local pause = hud:getChild('pausePage')
    return not (pause and pause.visible)
end
function LV.bird()
    if not birdReady or dragStarted or not g_slingshot then return nil end
    local bird = world_bird()
    -- The shot's power is the band's length over controlRadius.
    if bird then return on_screen(bird, g_slingshot.controlRadius) end
end
-- flyingBird stays set after the bird landed.
function LV.flying() return not birdReady and flyingBird ~= nil and birdSpecialtyAvailable == true end
function LV.level() return levelName end
function LV.button(name) return find_button(root(), VALUES[name]) end
)";

}  // namespace

const char* adapter_lua() {
    static const struct {
        const char* id;
        const char* lua;
    } adapters[] = {
        {"classic", kClassic}, {"rio", kRio}, {"seasons", kSeasons}, {"space", kSpace},
        {"starwars", kStarWars}, {"starwars2", kStarWars2}, {"stella", kStella},
    };
    for (const auto& a : adapters)
        if (!std::strcmp(a.id, recomp::game.id)) return a.lua;
    return "function LV.playing() return false end\nfunction LV.button() end\n";
}

}  // namespace slingshot::mods::level
