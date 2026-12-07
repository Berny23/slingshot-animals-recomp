// SPDX-License-Identifier: GPL-3.0-or-later
// System alert dialogs: com.rovio.fusion.AlertDialogWrapper (Classic, Rio, Space,
// Star Wars, Star Wars II) and ShowAlertRunnable (Seasons, Stella).
//
// The original shows an android.app.AlertDialog with up to three buttons
// (positive, neutral, negative; not cancelable) and, once it is dismissed, posts
// showAlertResultCallback(a, h, b, button) to the GL thread, button being 0, 1 or
// 2 for those buttons. The game waits for that callback: Space's level end keeps
// a spinner up until the app rater's prompt ("Remind me later", "No, thanks",
// "Rate now") is answered. No dialog is shown here: every alert is answered at
// once with its neutral button, else the negative or positive one ("No, thanks"
// for the rater, which then never asks again; "Cancel" for OK/Cancel).
#include <cstdio>
#include <memory>
#include <string>

#include "recomp/java.hpp"
#include "recomp/jni.hpp"
#include "recomp/runtime.hpp"

namespace recomp::java {
namespace {

using namespace recomp::jni;

constexpr const char* kWrapper = "com/rovio/fusion/AlertDialogWrapper";
constexpr const char* kRunnable = "com/rovio/fusion/ShowAlertRunnable";
constexpr const char* kResultRunnable = "com/rovio/fusion/ShowAlertResultRunnable";

struct Alert {
    int64_t a = 0, h = 0;  // the game's handles (h = 0 after dismiss(): no callback)
    int32_t b = 0;
    std::string title, message;
    std::string buttons[3];  // positive, neutral, negative
    bool present[3] = {};
    Ref self = 0;  // global reference while the callback is pending
};

// (long a, long h, int b, String title, String message, String positive, String neutral, String negative)
constexpr const char* kShowSig =
    "(JJILjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V";

std::shared_ptr<Alert> read_alert(const Call& c) {
    auto al = std::make_shared<Alert>();
    al->a = c.j(0);
    al->h = c.j(1);
    al->b = c.i(2);
    al->title = string_utf8(c.l(3));
    al->message = string_utf8(c.l(4));
    for (int i = 0; i < 3; ++i) {
        al->present[i] = c.l(5 + i) != 0;
        al->buttons[i] = string_utf8(c.l(5 + i));
    }
    return al;
}

// Answers like a click on the neutral button (else negative, else positive) and
// the dismissal after it: showAlertResultCallback(a, h, b, button) on `cls`.
void answer(const char* cls, Ref self, std::shared_ptr<Alert> al) {
    int button = -1;
    for (int i : {1, 2, 0})
        if (al->present[i]) {
            button = i;
            break;
        }
    std::fprintf(stderr, "host: alert \"%s\" answered with \"%s\"\n", al->message.c_str(),
                 button >= 0 ? al->buttons[button].c_str() : "");
    al->self = new_global(self);
    post_to_game_thread([cls, al, button] {
        const uint32_t fn = native_method(cls, "showAlertResultCallback");
        if (fn && al->h) {
            NativeFrame frame;
            const uint64_t a = uint64_t(al->a), h = uint64_t(al->h);
            // (env, this, jlong a in r2:r3, then h, b and the button on the stack)
            guest_call(fn, {env(), al->self, uint32_t(a), uint32_t(a >> 32), uint32_t(h), uint32_t(h >> 32),
                            uint32_t(al->b), uint32_t(button)});
        }
        delete_global(al->self);
        al->self = 0;
    });
}

std::shared_ptr<Alert> alert(Ref self) { return std::static_pointer_cast<Alert>(host_data(self)); }

RECOMP_JAVA_METHOD(kWrapper, "<init>", kShowSig, [](Call& c) {
    set_host_data(c.self, read_alert(c));
    return Value(0);
});
RECOMP_JAVA_METHOD(kWrapper, "show", "()V", [](Call& c) {
    if (auto al = alert(c.self); al && !al->self) answer(kWrapper, c.self, al);
    return Value(0);
});
RECOMP_JAVA_METHOD(kWrapper, "dismiss", "()V", [](Call& c) {
    if (auto al = alert(c.self)) al->h = 0;
    return Value(0);
});

// ShowAlertRunnable.showAlert: the result comes through a new ShowAlertResultRunnable.
RECOMP_JAVA_METHOD(kRunnable, "showAlert", kShowSig, [](Call& c) {
    answer(kResultRunnable, new_object(kResultRunnable), read_alert(c));
    return Value(0);
});

}  // namespace
}  // namespace recomp::java
