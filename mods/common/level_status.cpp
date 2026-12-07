// SPDX-License-Identifier: GPL-3.0-or-later
#include "level_status.hpp"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <mutex>

#include "common/game_scripts.hpp"
#include "common/script_link.hpp"
#include "recomp/game.hpp"
#include "recomp/vfs.hpp"

namespace slingshot::mods::level {
namespace {

constexpr const char* kStatusPrefix = "cache/slingshot-level/";
constexpr const char* kActionsFile = "cache/slingshot-level.lua";

constexpr const char* kLoopLua = R"(
local STATUS = 'cache/slingshot-level/'
local ACTIONS = 'cache/slingshot-level.lua'
local seen, last = {}, nil
local function point(x, y) return G.string.format('%.1f,%.1f', x, y) end
function LV.to_screen(p)
    local x, y = physicsToScreenTransform(p.x, p.y)
    local x2 = physicsToScreenTransform(p.x + 1, p.y)
    return x, y, p.band * G.math.abs(x2 - x)
end
each_frame(function()
    local actions = read(ACTIONS)
    for name, n in G.pairs(G.type(actions) == 'table' and actions or {}) do
        if n ~= (seen[name] or 0) and LV[name] then LV[name]() end
        seen[name] = n
    end
    local parts = {}
    if LV.playing() then
        parts[#parts + 1] = 'p=1'
        local x, y, reach = LV.bird()
        if x and (x < 0 or y < 0 or x >= screenWidth or y >= screenHeight) then x = nil end  -- the camera is elsewhere
        if x then parts[#parts + 1] = 'b=' .. point(x, y) .. G.string.format(',%.1f', reach) end
        if LV.rest then  -- also while the bird is pulled, when the camera may move
            x, y, reach = LV.to_screen(LV.rest)
            parts[#parts + 1] = 'a=' .. point(x, y) .. G.string.format(',%.1f', reach)
        end
        if LV.flying() then parts[#parts + 1] = 'f=1' end
        if LV.release_shoots then parts[#parts + 1] = 's=1' end
        parts[#parts + 1] = 'l=' .. G.tostring(LV.level() or ''):gsub('[^%w_]', ''):sub(1, 24)
    end
    for key, name in G.pairs({R = 'restart', N = 'next'}) do
        local x, y = LV.button(name)
        if x then parts[#parts + 1] = key .. '=' .. point(x, y) end
    end
    local status = G.table.concat(parts, ';')
    if status ~= last then
        last = status
        send(STATUS, status)
    end
end)
)";

Status parse(const std::string& text) {
    Status s;
    size_t i = 0;
    while (i < text.size()) {
        size_t end = text.find(';', i);
        if (end == std::string::npos) end = text.size();
        const std::string part = text.substr(i, end - i);
        i = end + 1;
        if (part.size() < 2 || part[1] != '=') continue;
        const char* v = part.c_str() + 2;
        float a = 0, b = 0, c = 0;
        switch (part[0]) {
            case 'p': s.playing = true; break;
            case 'f': s.flying = true; break;
            case 's': s.release_shoots = true; break;
            case 'l': s.level = v; break;
            case 'b':
                if (std::sscanf(v, "%f,%f,%f", &a, &b, &c) == 3) s.bird = {true, a, b}, s.reach = c;
                break;
            case 'a':
                if (std::sscanf(v, "%f,%f,%f", &a, &b, &c) == 3) s.rest = {true, a, b}, s.rest_reach = c;
                break;
            case 'R':
            case 'N':
                if (std::sscanf(v, "%f,%f", &a, &b) == 2) (part[0] == 'R' ? s.restart : s.next) = {true, a, b};
                break;
        }
    }
    return s;
}

constexpr float kStillPixels = 2;

std::mutex mutex;
Status current;
Point rest;  // where the bird was when it last moved
uint64_t moved_ns = 0;
unsigned zooms = 0;

}  // namespace

void install() {
    static const bool installed = [] {
        append_lua(recomp::game.main_script,
                   std::string(kEachFrameLua) + "local LV = {}\n" + adapter_lua() + "\n" + kLoopLua);
        on_script_message(kStatusPrefix, [](const std::string& text) {
            std::lock_guard lk(mutex);
            Status s = parse(text);
            // A resting bird wobbles a little.
            if (!s.bird.set || !rest.set || std::fabs(s.bird.x - rest.x) > kStillPixels ||
                std::fabs(s.bird.y - rest.y) > kStillPixels) {
                rest = s.bird;
                moved_ns = SDL_GetTicksNS();
            }
            s.bird_moved_ns = moved_ns;
            current = std::move(s);
        });
        recomp::vfs_add_virtual_file(kActionsFile, [] {
            std::lock_guard lk(mutex);
            return "return {zoom=" + std::to_string(zooms) + "}";
        });
        return true;
    }();
    (void)installed;
}

Status status() {
    std::lock_guard lk(mutex);
    return current;
}

void toggle_zoom() {
    std::lock_guard lk(mutex);
    ++zooms;
}

}  // namespace slingshot::mods::level
