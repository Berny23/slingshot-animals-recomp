// SPDX-License-Identifier: GPL-3.0-or-later
// Classic: fixes for bugs of the original game, always on (not a mod).
//
// The egg sprites of the shop's egg tab and of the egg opening popup
// (ML_EGG_*) are in the ML_MAIN_MENU sheets, which the shop's asset profile
// (mainShopAssets) leaves out. The shop keeps the screen's assets loaded, so
// they show when it opens from the main menu, but not from a level's pause
// menu. The profile is registered again with ML_MAIN_MENU added.
#include "common/game_scripts.hpp"

namespace {

constexpr const char* kLua = R"(
if dynamic and dynamic.addreq then
    dynamic.addreq({mainShopAssets = {
        'MODERN_SHOP', 'MODERN_SHOP_COMMON', 'MODERN_IAP_POPUP', 'HUD', 'MODERN_SHOP_MIGHTY_EAGLE',
        'ML_MAIN_MENU',
    }})
end
)";

const bool registered = [] {
    slingshot::mods::append_lua("data/scripts/dynamic/default.lua", kLua);
    return true;
}();

}  // namespace
