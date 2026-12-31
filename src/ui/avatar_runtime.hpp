#pragma once
// File handoff provided by an authorized game-profile source. It is not
// obtained by scanning game memory, guessing names, or invoking private APIs.
#include "../game/avatar_feed.hpp"
#include "../game/game.hpp"
#include <unordered_set>
#include "preview/assets.h"
#include "avatar_icon.hpp"
#include <cstdio>
#include <string>
#include <sys/stat.h>


namespace avatar_runtime {
struct State {
    avatar_feed::Snapshot snapshot{};
    int pid = -1;
    uint64_t world = 0;
    long long next_check = 0;
    avatar_feed::Status last_status = avatar_feed::Status::MissingHeader;
    unsigned loaded = 0;
    std::unordered_set<std::string> owned_files;
    unsigned recovered = 0;
    const char* last_source = "none";
    std::array<long long, 65> next_probe{};
    std::unordered_set<std::string> sampled_ids;
    unsigned sample_decoded = 0;
    unsigned sample_invalid = 0;
    unsigned sample_missing = 0;
};
inline State& state() { static State s; return s; }
inline const char* status_text(avatar_feed::Status v) {
    switch (v) {
        case avatar_feed::Status::Accepted: return "feed-accepted";
        case avatar_feed::Status::MissingHeader: return "header-missing";
        case avatar_feed::Status::WrongSession: return "wrong-session";
        case avatar_feed::Status::InvalidRow: return "invalid-row";
        case avatar_feed::Status::DuplicateActor: return "duplicate-actor";
        case avatar_feed::Status::TooLarge: return "feed-too-large";
    }
    return "unknown";
}
inline void refresh(int pid, uint64_t world, long long now) {
    State& st = state();
    if (st.pid != pid || st.world != world || pid <= 0 || world == 0) {
        // A different match may reuse an actor slot and image filename. Drop
        // all old GPU images before accepting a roster for the new session.
        preview::assets::clear_dynamic_avatars();
        // Do not persist other users' images beyond the current session.
        for (const auto& name : st.owned_files) {
            const std::string& dir = preview::assets::dir();
            if (!dir.empty()) std::remove((dir + "/" + name).c_str());
        }
        st = State{}; st.pid = pid; st.world = world;
        avatar_live_scan::bind(world);
    }
    if (pid <= 0 || world == 0) return;
    if (now < st.next_check) return;
    st.next_check = now + 1500; // no blocking work every frame
    st.snapshot = {}; // never keep a roster after its source disappears
    st.last_status = avatar_feed::Status::MissingHeader;
    const std::string& dir = preview::assets::dir();
    if (dir.empty()) return;
    std::string file_path = dir + "/avatar_roster.tsv";
    struct stat s{};
    if (stat(file_path.c_str(), &s) != 0 || !S_ISREG(s.st_mode) || s.st_size <= 0 || s.st_size > 32768) return;
    FILE* f = std::fopen(file_path.c_str(), "rb");
    if (!f) return;
    std::string blob((size_t)s.st_size, '\0');
    bool ok = std::fread(&blob[0], 1, blob.size(), f) == blob.size();
    std::fclose(f);
    if (!ok) return;
    st.last_status = avatar_feed::parse(blob, pid, world, st.snapshot);
}
// Verify at most one previously unseen cached image per log interval.
// It is diagnostic only: decoding does NOT create an actor association.
inline void sample_one_image() {
    State& st = state();
    for (const auto& candidate : avatar_live_scan::avatars) {
        if (!st.sampled_ids.insert(candidate.first).second) continue;
        const auto data = avatar_live_scan::bytes(candidate.first);
        if (data.empty()) ++st.sample_missing;
        else if (preview::assets::can_decode_avatar_bytes(data)) ++st.sample_decoded;
        else ++st.sample_invalid;
        break;
    }
}
inline avatar_icon::Photo lookup(uint32_t net_id, int pid, uint64_t world, long long now) {
    refresh(pid, world, now);
    const avatar_feed::Entry* entry = state().snapshot.for_net_id(net_id);
    avatar_icon::Photo photo{};
    state().last_source = "none";
    if (entry) {
        photo.texture = preview::assets::dynamic_avatar(entry->filename.c_str(), &photo.width, &photo.height);
        if (photo) { state().last_source = "external-profile-feed"; return photo; }
    }
    // Read a portrait only if the same game session contains both a validated
    // live actor profile and an already-loaded BoltAvatar byte[] with the
    // exact avatar ID. No fabricated assets or external authentication.
    const auto* player = avatar_live_scan::profile(net_id);
    if (!player) return {};
    State& st = state();
    const unsigned actor = net_id >> 24;
    if (actor < 1 || actor > 64) return {};
    // Retry an unavailable image once every 4 seconds, not every ESP frame.
    const std::string pending_name = avatar_live_probe::filename(player->avatar, avatar_live_probe::Format::Png);
    const std::string pending_jpeg = avatar_live_probe::filename(player->avatar, avatar_live_probe::Format::Jpeg);
    if (st.owned_files.count(pending_name)) {
        photo.texture = preview::assets::dynamic_avatar(pending_name.c_str(), &photo.width, &photo.height);
        if (photo) st.last_source = "game-cache";
        return photo ? photo : avatar_icon::Photo{};
    }
    if (st.owned_files.count(pending_jpeg)) {
        photo.texture = preview::assets::dynamic_avatar(pending_jpeg.c_str(), &photo.width, &photo.height);
        if (photo) st.last_source = "game-cache";
        return photo ? photo : avatar_icon::Photo{};
    }
    if (now < st.next_probe[actor]) return {};
    st.next_probe[actor] = now + 4000;
    const auto image_bytes = avatar_live_scan::bytes(player->avatar);
    const auto format = avatar_live_probe::inspect(image_bytes);
    const std::string filename = avatar_live_probe::filename(player->avatar, format);
    const std::string& dir = preview::assets::dir();
    if (filename.empty() || dir.empty()) return {};
    const std::string path = dir + "/" + filename;
    if (!st.owned_files.count(filename)) {
        const std::string temp = path + ".part";
        FILE* f = std::fopen(temp.c_str(), "wb");
        if (!f) return {};
        const bool written = std::fwrite(image_bytes.data(), 1, image_bytes.size(), f) == image_bytes.size();
        const bool closed = std::fclose(f) == 0;
        if (!written || !closed || std::rename(temp.c_str(), path.c_str()) != 0) {
            std::remove(temp.c_str()); return {};
        }
        st.owned_files.insert(filename);
        ++st.recovered;
    }
    photo.texture = preview::assets::dynamic_avatar(filename.c_str(), &photo.width, &photo.height);
    if (photo) st.last_source = "game-cache";
    return photo ? photo : avatar_icon::Photo{};
}
} // namespace avatar_runtime
