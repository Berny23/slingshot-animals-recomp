// SPDX-License-Identifier: GPL-3.0-or-later
// A copy of the save folder in a second, slower folder (Android's shared storage,
// where every file operation goes through the system's FUSE daemon). The game
// writes to the fast folder; a thread copies changed files to the copy.
//
// At start the copy's changes come back first: a file that differs from the copy
// (or is missing there) and has not changed since the last complete pass is taken
// from the copy, so saves put into or deleted from the copy take effect. Files the
// game changed after that pass, which a crash kept from the copy, stay.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace slingshot {

class SaveMirror {
public:
    // Takes the copy's changes into `dir`, then keeps `copy` up to date.
    SaveMirror(std::string dir, std::string copy);
    ~SaveMirror();  // a last pass
    // A pass now, returning once it is done (before the app may be stopped).
    void sync();

private:
    struct State {
        uintmax_t size;
        std::filesystem::file_time_type time;
        bool operator==(const State&) const = default;
    };
    void restore();
    void pass();
    void run();

    const std::filesystem::path dir_, copy_, stamp_;
    std::map<std::filesystem::path, State> mirrored_;  // as last copied
    bool first_ = true;
    std::mutex pass_lock_;
    std::mutex lock_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread thread_;
};

}  // namespace slingshot
