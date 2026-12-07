// SPDX-License-Identifier: GPL-3.0-or-later
// gamepad-controls: play with a gamepad.
//
// The game only reacts to touches and BACK, so the gamepad makes the touches a
// player would make. In a level (nothing over it):
//   left stick       pull the bird back: the stick's direction and distance are
//                    the band's; let go of the stick to put the bird back
//                    (Rio, which shoots a bird let go anywhere: it stays held)
//   A                shoot; while a bird flies: its ability (a touch, held as
//                    long as A is; the left stick moves it, which aiming
//                    abilities follow)
//   right stick, LB / RB   move the camera
//   left / right trigger   zoom out / in (emulated pinch)
//   X                switch between the close and the far view, where the game has it
//   Y                restart the level (pause, then the pause menu's restart)
//   Back             switch to the cursor and back, for the level's buttons
// Elsewhere (menus, pause menu, level end), and in a level after Back, a cursor:
//   left stick       move the cursor (right stick: slower, for fine moves)
//   A                touch at the cursor; hold and move to drag
//   left / right trigger   zoom out / in
//   Y                the shown restart button
// Always: B and Start are BACK (pause, close dialogs).
// The gamepad's own events are not passed on to the game. Where the bird and the
// buttons are comes from common/level_status.hpp.
#include <algorithm>
#include <array>
#include <cmath>

#include "common/level_status.hpp"
#include "common/pinch.hpp"
#include "mod.hpp"

namespace {

using slingshot::ModContext;
using slingshot::SurfaceRect;
namespace android = slingshot::android;
namespace level = slingshot::mods::level;

constexpr float kDeadzone = 0.15f;
constexpr float kAimDeadzone = 0.25f;  // stick distance that grabs the bird; below it the bird goes back
constexpr float kAimLimit = 1.2f;      // × reach at full deflection (some games need more on diagonals)
constexpr float kFastSpeed = 1.1f;     // cursor speed at full deflection, surface heights per second
constexpr float kSlowSpeed = 0.25f;
constexpr float kSteerSpeed = 0.9f;    // ability touch, surface heights per second
constexpr float kPanSpeed = 0.8f;      // surface widths per second
constexpr float kZoomRate = 1.2f;      // natural log of the finger distance change per second at full trigger
constexpr uint64_t kPinchIdleNs = 100'000'000;
constexpr uint64_t kCursorTimeoutNs = 5'000'000'000;  // hide the cursor when the gamepad is idle
constexpr uint64_t kRestartWaitNs = 2'000'000'000;
constexpr uint64_t kBirdStillNs = 150'000'000;  // the camera has stopped
constexpr int kRestFrames = 15;  // frames the bird is held at rest before it is let go (Space eases it back)

float shaped(float v) {
    const float a = std::fabs(v);
    if (a < kDeadzone) return 0;
    const float t = (a - kDeadzone) / (1 - kDeadzone);
    return std::copysign(t * t, v);
}

float axis_value(Sint16 v) { return std::clamp(v / 32767.0f, -1.0f, 1.0f); }

class GamepadControls final : public slingshot::Mod {
public:
    GamepadControls() { level::install(); }

    bool on_event(const SDL_Event& e, ModContext& ctx) override {
        switch (e.type) {
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                if (e.gaxis.axis < SDL_GAMEPAD_AXIS_COUNT) axes_[e.gaxis.axis] = axis_value(e.gaxis.value);
                touched(ctx);
                return true;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                button(e.gbutton.button, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN, ctx);
                touched(ctx);
                return true;
            case SDL_EVENT_MOUSE_MOTION:
                shown_ = false;  // the mouse is in use
                return false;
            default:
                return false;
        }
    }

    void on_frame(ModContext& ctx) override {
        const SurfaceRect& a = ctx.screen;
        if (!placed_) {
            x_ = a.x + a.width * 0.5f;
            y_ = a.y + a.height * 0.5f;
            placed_ = true;
        }
        const float dt = last_ns_ ? std::min((ctx.now_ns - last_ns_) * 1e-9f, 0.1f) : 0.0f;
        last_ns_ = ctx.now_ns;
        std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> pressed = pressed_;
        pressed_.fill(false);

        // The script reports game pixels; touches are surface pixels.
        level::Status s = level::status();
        const bool bird_still = SDL_GetTicksNS() - s.bird_moved_ns >= kBirdStillNs;
        for (level::Point* p : {&s.bird, &s.rest, &s.restart, &s.next})
            p->x = a.x + p->x * ctx.screen_scale, p->y = a.y + p->y * ctx.screen_scale;
        s.reach *= ctx.screen_scale;
        s.rest_reach *= ctx.screen_scale;

        if (!s.playing) cursor_in_level_ = false;
        else if (pressed[SDL_GAMEPAD_BUTTON_BACK]) cursor_in_level_ = !cursor_in_level_;
        const bool level_mode = s.playing && !cursor_in_level_;
        if (!level_mode) end_level_touches(ctx);
        level_mode_ = level_mode;

        if (tap_ >= 0) {  // the second frame of a tap
            ctx.input.pointer_up(tap_);
            tap_ = -1;
        }
        if (restart(s, pressed, ctx)) return;
        if (level_mode) play(s, bird_still, pressed, dt, ctx);
        else move_cursor(dt, ctx);

        // Triggers: values are 0..1 (SDL reports them as 0..32767).
        const float zoom = std::max(0.0f, axes_[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER]) -
                           std::max(0.0f, axes_[SDL_GAMEPAD_AXIS_LEFT_TRIGGER]);
        if (std::fabs(zoom) > kDeadzone && pointer_ < 0 && aim_ < 0 && pan_ < 0 && ability_ < 0) {
            const float cx = level_mode ? a.x + a.width * 0.5f : x_, cy = level_mode ? a.y + a.height * 0.5f : y_;
            pinch_.zoom(std::exp(zoom * kZoomRate * dt), cx, cy, ctx.now_ns);
        }
        pinch_.update(ctx, kPinchIdleNs);

        if (shown_ && ctx.now_ns - last_use_ns_ > kCursorTimeoutNs && pointer_ < 0) shown_ = false;
    }

    void on_overlay(slingshot::Overlay& overlay, ModContext& ctx) override {
        if (!shown_ || level_mode_) return;
        const float r = std::max(8.0f, ctx.screen.height * 0.018f);
        overlay.ring(x_, y_, r + 2, 0, 0x00000060);  // shadow for contrast on bright backgrounds
        overlay.ring(x_, y_, r, pointer_ >= 0 ? 0 : r * 0.55f, 0xffffffe0);
    }

private:
    void touched(ModContext& ctx) {
        last_use_ns_ = ctx.now_ns;
        shown_ = true;
    }

    void button(Uint8 b, bool down, ModContext& ctx) {
        if (b >= SDL_GAMEPAD_BUTTON_COUNT) return;
        if (down && !down_[b]) pressed_[b] = true;
        down_[b] = down;
        switch (b) {
            case SDL_GAMEPAD_BUTTON_SOUTH:  // the cursor's touch; in a level, on_frame
                if (down && pointer_ < 0 && !level_mode_) {
                    if (pinch_.active()) pinch_.release(ctx);
                    pointer_ = ctx.input.pointer_down(x_, y_);
                } else if (!down && pointer_ >= 0) {
                    ctx.input.pointer_up(pointer_);
                    pointer_ = -1;
                }
                break;
            case SDL_GAMEPAD_BUTTON_EAST:
            case SDL_GAMEPAD_BUTTON_START:
                ctx.input.key(down, android::key::kBack, 0, android::kBuiltInKeyboard);
                break;
            default:
                break;
        }
    }

    // The left stick as a direction and a distance 0..1 beyond the dead zone.
    void left_stick(float& x, float& y, float deadzone) const {
        x = axes_[SDL_GAMEPAD_AXIS_LEFTX];
        y = axes_[SDL_GAMEPAD_AXIS_LEFTY];
        const float length = std::hypot(x, y);
        if (length < deadzone) {
            x = y = 0;
            return;
        }
        const float scale = std::min(1.0f, (length - deadzone) / (1 - deadzone)) / length;
        x *= scale;
        y *= scale;
    }

    void move_cursor(float dt, ModContext& ctx) {
        const SurfaceRect& a = ctx.screen;
        const float fast = kFastSpeed * a.height * dt, slow = kSlowSpeed * a.height * dt;
        const float dx = shaped(axes_[SDL_GAMEPAD_AXIS_LEFTX]) * fast + shaped(axes_[SDL_GAMEPAD_AXIS_RIGHTX]) * slow;
        const float dy = shaped(axes_[SDL_GAMEPAD_AXIS_LEFTY]) * fast + shaped(axes_[SDL_GAMEPAD_AXIS_RIGHTY]) * slow;
        // Kept on the game's screen, also when it moved (bars, window size).
        const float x = std::clamp(x_ + dx, a.x, a.x + a.width - 1.0f), y = std::clamp(y_ + dy, a.y, a.y + a.height - 1.0f);
        if (x != x_ || y != y_) {
            x_ = x;
            y_ = y;
            if (pointer_ >= 0) ctx.input.pointer_move(pointer_, x_, y_);
        }
    }

    // Y: the shown restart button, or in play the pause menu's once it came.
    // True when it touched the screen this frame.
    bool restart(const level::Status& s, const std::array<bool, SDL_GAMEPAD_BUTTON_COUNT>& pressed, ModContext& ctx) {
        if (restart_ns_ && ctx.now_ns > restart_ns_) restart_ns_ = 0;  // no pause menu came
        if (restart_ns_ && s.restart.set) {
            // The pause menu slides in: tap once its button stopped moving.
            if (s.restart.x == restart_x_ && s.restart.y == restart_y_) {
                restart_ns_ = 0;
                tap(s.restart.x, s.restart.y, ctx);
                return true;
            }
            restart_x_ = s.restart.x;
            restart_y_ = s.restart.y;
        }
        const bool pause = pause_next_frame_;
        pause_next_frame_ = false;
        if (!pause && (!pressed[SDL_GAMEPAD_BUTTON_NORTH] || pointer_ >= 0)) return false;
        if (s.restart.set) {
            tap(s.restart.x, s.restart.y, ctx);
            return true;
        }
        if (s.playing && aim_ >= 0) {  // let go of the bird first, the pause comes a frame later
            let_go(ctx);
            pause_next_frame_ = true;
            return true;
        }
        if (s.playing) {
            end_level_touches(ctx);
            ctx.input.key(true, android::key::kBack, 0, android::kBuiltInKeyboard);
            ctx.input.key(false, android::key::kBack, 0, android::kBuiltInKeyboard);
            restart_ns_ = ctx.now_ns + kRestartWaitNs;
            restart_x_ = restart_y_ = -1;
        }
        return false;
    }

    void play(const level::Status& s, bool bird_still, const std::array<bool, SDL_GAMEPAD_BUTTON_COUNT>& pressed,
              float dt, ModContext& ctx) {
        const SurfaceRect& a = ctx.screen;
        if (ability_ >= 0) {
            if (down_[SDL_GAMEPAD_BUTTON_SOUTH]) return steer(dt, ctx);
            ctx.input.pointer_up(ability_);
            ability_ = -1;
        }
        float sx, sy;
        left_stick(sx, sy, kAimDeadzone);
        if (sx == 0 && sy == 0) wait_neutral_ = false;
        if (aim_ >= 0) return aim(s, sx, sy, pressed, ctx);

        if (s.flying && pressed[SDL_GAMEPAD_BUTTON_SOUTH]) {
            end_pan(ctx);
            if (pinch_.active()) pinch_.release(ctx);
            ability_x_ = a.x + a.width * 0.5f;
            ability_y_ = a.y + a.height * 0.5f;
            ability_ = ctx.input.pointer_down(ability_x_, ability_y_);  // released with A
            return;
        }
        if ((sx != 0 || sy != 0) && !wait_neutral_ && !s.flying && s.bird.set && bird_still) return grab(s, ctx);
        if (pressed[SDL_GAMEPAD_BUTTON_WEST]) level::toggle_zoom();
        pan(s, dt, ctx);
    }

    void grab(const level::Status& s, ModContext& ctx) {
        end_pan(ctx);
        if (pinch_.active()) pinch_.release(ctx);
        anchor_x_ = s.bird.x;
        anchor_y_ = s.bird.y;
        reach_ = s.reach;
        aim_ = ctx.input.pointer_down(anchor_x_, anchor_y_);  // the stick moves it from the next frame
    }

    // The bird follows the stick, A lets go. The stick's return to the middle
    // takes the bird back to its rest position and lets go there a few frames
    // later, where the game puts the bird back. Where that would shoot it, the
    // bird stays held at rest instead, and A does nothing there.
    void aim(const level::Status& s, float sx, float sy, const std::array<bool, SDL_GAMEPAD_BUTTON_COUNT>& pressed,
             ModContext& ctx) {
        if (s.rest.set) anchor_x_ = s.rest.x, anchor_y_ = s.rest.y, reach_ = s.rest_reach;  // the camera moved
        const bool neutral = sx == 0 && sy == 0;
        if (pressed[SDL_GAMEPAD_BUTTON_SOUTH] && !neutral) return let_go(ctx);
        if (neutral) {
            ctx.input.pointer_move(aim_, anchor_x_, anchor_y_);
            ++rest_frames_;
            if (rest_frames_ > kRestFrames && !s.release_shoots) let_go(ctx);
            return;
        }
        rest_frames_ = 0;
        const SurfaceRect& a = ctx.screen;
        const float x = std::clamp(anchor_x_ + sx * kAimLimit * reach_, a.x, a.x + a.width - 1.0f);
        const float y = std::clamp(anchor_y_ + sy * kAimLimit * reach_, a.y, a.y + a.height - 1.0f);
        ctx.input.pointer_move(aim_, x, y);
    }

    void let_go(ModContext& ctx) {
        ctx.input.pointer_up(aim_);
        aim_ = -1;
        rest_frames_ = 0;
        wait_neutral_ = true;  // the next bird waits for the stick to come back
    }

    // The held ability touch follows the left stick: abilities that aim
    // (Stella's birds) point at the finger.
    void steer(float dt, ModContext& ctx) {
        const float dx = shaped(axes_[SDL_GAMEPAD_AXIS_LEFTX]), dy = shaped(axes_[SDL_GAMEPAD_AXIS_LEFTY]);
        if (!dx && !dy) return;
        const SurfaceRect& a = ctx.screen;
        const float step = kSteerSpeed * a.height * dt;
        ability_x_ = std::clamp(ability_x_ + dx * step, a.x, a.x + a.width - 1.0f);
        ability_y_ = std::clamp(ability_y_ + dy * step, a.y, a.y + a.height - 1.0f);
        ctx.input.pointer_move(ability_, ability_x_, ability_y_);
    }

    // The camera follows a finger on the scenery: it moves against the stick.
    // At the screen's edge the finger lifts and lands again.
    void pan(const level::Status& s, float dt, ModContext& ctx) {
        float dx = shaped(axes_[SDL_GAMEPAD_AXIS_RIGHTX]), dy = shaped(axes_[SDL_GAMEPAD_AXIS_RIGHTY]);
        dx += float(down_[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER]) - float(down_[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]);
        dx = std::clamp(dx, -1.0f, 1.0f);
        if ((dx == 0 && dy == 0) || s.flying || pinch_.active()) return end_pan(ctx);
        const SurfaceRect& a = ctx.screen;
        const float step = kPanSpeed * a.width * dt;
        if (pan_ >= 0) {
            pan_x_ -= dx * step;
            pan_y_ -= dy * step;
            const float margin = a.height * 0.1f;
            if (pan_x_ < a.x + margin || pan_x_ > a.x + a.width - margin || pan_y_ < a.y + margin ||
                pan_y_ > a.y + a.height - margin) {
                return end_pan(ctx);
            }
            ctx.input.pointer_move(pan_, pan_x_, pan_y_);
            return;
        }
        // Land where the scenery is: away from the HUD and the slingshot.
        pan_x_ = a.x + a.width * (0.5f + 0.25f * (dx > 0 ? 1 : dx < 0 ? -1 : 0));
        pan_y_ = a.y + a.height * (0.5f + 0.25f * (dy > 0 ? 1 : dy < 0 ? -1 : 0));
        if (s.bird.set && std::hypot(pan_x_ - s.bird.x, pan_y_ - s.bird.y) < s.reach * 2) pan_x_ = a.x + a.width * 0.6f;
        pan_ = ctx.input.pointer_down(pan_x_, pan_y_);
    }

    void tap(float x, float y, ModContext& ctx) {
        end_level_touches(ctx);
        if (pinch_.active()) pinch_.release(ctx);
        tap_ = ctx.input.pointer_down(x, y);
    }

    void end_pan(ModContext& ctx) {
        if (pan_ < 0) return;
        ctx.input.pointer_up(pan_);
        pan_ = -1;
    }

    // Leaving play: the game cancels a drag of the bird itself.
    void end_level_touches(ModContext& ctx) {
        end_pan(ctx);
        for (int* id : {&aim_, &ability_}) {
            if (*id < 0) continue;
            ctx.input.pointer_up(*id);
            *id = -1;
        }
        rest_frames_ = 0;
    }

    float axes_[SDL_GAMEPAD_AXIS_COUNT] = {};
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> down_{}, pressed_{};
    float x_ = 0, y_ = 0;
    bool placed_ = false, shown_ = false;
    bool level_mode_ = false, cursor_in_level_ = false, wait_neutral_ = false;
    int rest_frames_ = 0;
    bool pause_next_frame_ = false;  // Y while the bird was held
    int pointer_ = -1, tap_ = -1, aim_ = -1, ability_ = -1, pan_ = -1;
    uint64_t last_ns_ = 0, last_use_ns_ = 0;
    uint64_t restart_ns_ = 0;  // Y in play: until when to wait for the pause menu
    float restart_x_ = -1, restart_y_ = -1;
    float anchor_x_ = 0, anchor_y_ = 0, reach_ = 0;
    float pan_x_ = 0, pan_y_ = 0, ability_x_ = 0, ability_y_ = 0;
    slingshot::mods::EmulatedPinch pinch_;
};

}  // namespace

SLINGSHOT_MOD(GamepadControls, "gamepad-controls",
              "Play with a gamepad: left stick + A to aim and shoot, A for abilities, right stick for the camera, "
              "Y to restart; a stick cursor in menus");
