// SPDX-License-Identifier: GPL-3.0-or-later
#include "save_mirror.hpp"

#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <vector>

namespace slingshot {
namespace {

namespace fs = std::filesystem;

constexpr auto kInterval = std::chrono::seconds(2);

std::optional<std::string> read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) return std::nullopt;
    return s;
}

// Through <name>.part, synced before the rename: a cut-off copy never replaces a good one.
bool write_file(const fs::path& p, const std::string& data) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    fs::path part = p;
    part += ".part";
    std::FILE* f = std::fopen(part.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size() && std::fflush(f) == 0 && ::fsync(fileno(f)) == 0;
    ok = std::fclose(f) == 0 && ok;
    if (ok) fs::rename(part, p, ec);
    if (!ok || ec) {
        fs::remove(part, ec);
        return false;
    }
    return true;
}

// Regular files below `root`, relative to it; nullopt if `root` cannot be read.
std::optional<std::set<fs::path>> list_files(const fs::path& root) {
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return std::nullopt;
    std::set<fs::path> files;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec) && it->path().extension() != ".part")
            files.insert(fs::relative(it->path(), root, ec));
    if (ec) return std::nullopt;
    return files;
}

}  // namespace

SaveMirror::SaveMirror(std::string dir, std::string copy)
    : dir_(std::move(dir)), copy_(std::move(copy)), stamp_(dir_.string() + ".mirrored") {
    restore();
    // The copy's files as unknown: the first pass compares them, and removes those the game has not.
    if (const auto files = list_files(copy_))
        for (const fs::path& rel : *files) mirrored_[rel] = State{uintmax_t(-1), {}};
    thread_ = std::thread([this] { run(); });
}

SaveMirror::~SaveMirror() {
    {
        std::lock_guard lk(lock_);
        stop_ = true;
    }
    cv_.notify_all();
    thread_.join();
    pass();
}

void SaveMirror::sync() { pass(); }

void SaveMirror::restore() {
    const auto copy_files = list_files(copy_);
    if (!copy_files) return;  // no copy yet (or unreadable): the first pass makes it
    // Files changed after the last complete pass are newer than the copy; without
    // such a pass every file of the game's is.
    std::error_code ec;
    const auto mirrored_at = fs::last_write_time(stamp_, ec);
    const bool passed = !ec;
    const auto unchanged = [&](const fs::path& p) {
        std::error_code e;
        const auto t = fs::last_write_time(p, e);
        return passed && !e && t <= mirrored_at;
    };
    int taken = 0, removed = 0;
    for (const fs::path& rel : *copy_files) {
        const fs::path mine = dir_ / rel;
        std::error_code e;
        if (fs::exists(mine, e) && !unchanged(mine)) continue;
        const auto theirs = read_file(copy_ / rel);
        if (!theirs || read_file(mine) == theirs) continue;
        if (write_file(mine, *theirs)) ++taken;
    }
    if (const auto my_files = list_files(dir_))
        for (const fs::path& rel : *my_files)
            if (!copy_files->count(rel) && unchanged(dir_ / rel) && fs::remove(dir_ / rel, ec)) ++removed;
    if (taken || removed)
        std::fprintf(stderr, "host: took %d changed and %d removed saves from %s\n", taken, removed, copy_.c_str());
}

void SaveMirror::pass() {
    std::lock_guard pass_lk(pass_lock_);
    // Taken before the files are looked at: what changes during the pass is newer.
    const auto started = fs::file_time_type::clock::now();
    const auto files = list_files(dir_);
    if (!files) return;
    bool complete = true, changed = first_;
    first_ = false;
    for (const fs::path& rel : *files) {
        std::error_code ec;
        const fs::path mine = dir_ / rel;
        const State st{fs::file_size(mine, ec), fs::last_write_time(mine, ec)};
        if (ec) continue;  // just replaced or removed: the next pass sees it
        if (auto it = mirrored_.find(rel); it != mirrored_.end() && it->second == st) continue;
        changed = true;
        const auto data = read_file(mine);
        if (!data) continue;
        if (read_file(copy_ / rel) != data && !write_file(copy_ / rel, *data)) {
            complete = false;
            continue;
        }
        mirrored_[rel] = st;
    }
    for (auto it = mirrored_.begin(); it != mirrored_.end();) {
        if (files->count(it->first)) {
            ++it;
            continue;
        }
        changed = true;
        std::error_code ec;
        fs::remove(copy_ / it->first, ec);
        if (ec) {
            complete = false;
            ++it;
        } else {
            it = mirrored_.erase(it);
        }
    }
    if (!complete || !changed) return;
    std::error_code ec;
    if (!fs::exists(stamp_, ec)) std::ofstream(stamp_).put('\n');
    fs::last_write_time(stamp_, started, ec);
}

void SaveMirror::run() {
    std::unique_lock lk(lock_);
    while (!cv_.wait_for(lk, kInterval, [this] { return stop_; })) {
        lk.unlock();
        pass();
        lk.lock();
    }
}

}  // namespace slingshot
