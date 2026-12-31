
// ================================================================================
// -----------------[ TELEGRAM SOURCE ]-----------------
// * BOT:     t.me/imguisource_bot
// * CHANNEL: t.me/ImGui_Source_FIXNEY (ImGui Source)
// * CH 2:    t.me/il2cpp_src (shit src 🧨)
// -----------------------------------------------------
// ================================================================================

#pragma once

#include "../other/memory.hpp"
#include "offsets_authoritative_110.hpp"
#include "aim_dump_profile_110.hpp"
#include "il2cpp_meta.hpp"
#include "../other/memory_async_pipeline.hpp"
#include "round_recovery.hpp"
#include "registry_resilience.hpp"
#include "roster_priority.hpp"
#include "registry_region_search.hpp"
#include "registry_smart_read.hpp"
#include "registry_map_policy.hpp"
#include "registry_snapshot_guard.hpp"
#include "registry_roster_window.hpp"
#include "registry_metadata_direct.hpp"
#include "registry_vcontainer_root.hpp"
#include "registry_direct_only.hpp"
#include "registry_runtime_anchor.hpp"
#include "registry_word_search.hpp"
#include "registry_scan_refresh.hpp"
#include "component_array_lookup.hpp"
#include "../other/frame_metrics.hpp"
#include "registry_round_history.hpp"
#include "registry_scan_order.hpp"
#include "registry_heap_priority.hpp"
#include "registry_adaptive_priority.hpp"
#include "registry_scan_lifecycle.hpp"
#include "scan_boost_policy.hpp"
#include "typeinfo_guard.hpp"
#include "nickname_profile.hpp"
#include "nickname_roster.hpp"
#include "nickname_source_evidence.hpp"
#include "nickname_component_port.hpp"
#include "nickname_link_policy.hpp"
#include "nickname_reference_guard.hpp"
#include "nickname_quality.hpp"
#include "avatar_live_probe.hpp"
#include "avatar_probe_diagnostics.hpp"
#include "../protect/oxorany.hpp"
#include "nickname_priority.hpp"
#include <stdint.h>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <string>
#include <cctype>
#include <unordered_map>
#include <array>
#include <utility>
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>

struct matrix {
    float m11, m12, m13, m14;
    float m21, m22, m23, m24;
    float m31, m32, m33, m34;
    float m41, m42, m43, m44;
};

namespace v100 {
    // Standoff 2 1.1.0 ARM64. Values below come from the supplied verified
    // profile "Standoff2-1.1.0-arm64-visuals"; the previous v16 numbers are
    // kept in the comments so any entry can be reverted on its own.
    //   libunity.so sha256 ba0966976204fa3f7a2755c9588d32299fe7eb794b712c9f1a444e046cbe7c13
    //   libunity build-id 69815f2befe135c2
    //   dump.cs     sha256 06bf67d75455cd36911f2a0e3b72533788b4a555a51c4a15dcc08583d2ccf77d
    // 27 of the 34 constants this file already used matched the profile
    // byte for byte, which is what justifies taking the other 7 from it.

    // ---- TypeInfo slots (metadata usage table) ----------------------------
    inline constexpr uint64_t registry_typeinfo = astra::offsets::typeinfo::kRegistry;      // gat (canonical profile)
    inline constexpr uint64_t store_typeinfo = astra::offsets::typeinfo::kStore;         // gzx   (unchanged)
    inline constexpr uint64_t player_typeinfo = astra::offsets::typeinfo::kPlayer;        // ake   (unchanged)
    inline constexpr uint64_t transforms_typeinfo = astra::offsets::typeinfo::kTransforms;    // dwc   (was 0xCD2BB30)
    inline constexpr uint64_t model_typeinfo = astra::offsets::typeinfo::kModel;         // jgi   (unchanged)
    inline constexpr uint64_t stats_typeinfo = astra::offsets::typeinfo::kStats;         // ylw   (unchanged)
    // uyg is WeaponPart. nrk is graffiti, NOT the WeaponPart class; jrx (active weapon)
    // is its own slot below, which is what the old "ruz (was qjf)" note
    // conflated. See weapon_instance_typeinfo.
    inline constexpr uint64_t weapon_part_typeinfo = astra::offsets::typeinfo::kWeaponPart;   // uyg (old name was incorrect)
    inline constexpr uint64_t weapon_instance_typeinfo = astra::offsets::typeinfo::kWeaponInstance; // jrx
    inline constexpr uint64_t client_world_typeinfo = astra::offsets::typeinfo::kClientWorld;  // njh
    inline constexpr uint64_t net_object_typeinfo = astra::offsets::typeinfo::kNetObject;    // mfc
    inline constexpr uint64_t visibility_typeinfo = astra::offsets::typeinfo::kVisibility;    // qdp
    inline constexpr uint64_t actor_typeinfo = astra::offsets::typeinfo::kActor;         // stn
    inline constexpr uint64_t camera_typeinfo = 0xCD1F798;        // UnityEngine.Camera; no counterpart in the profile, left as is
    inline constexpr uint64_t aim_component_typeinfo = astra::offsets::typeinfo::kAimComponent;    // yjp (canonical profile)
    inline constexpr uint64_t ios_typeinfo = aim_component_typeinfo;                             // compatibility alias
    inline constexpr uint64_t actor_props_typeinfo = 0xCD30B70; // jjw: actor id + strings at +0x18/+0x20 (dump.cs)
    inline constexpr uint64_t player_string_literal = 0xCDADA30;  // Unverified; name lookup validates runtime String class instead

    // ---- libunity.so image ranges ----------------------------------------
    // All four were stale: they must come from the same libunity as the
    // native call below, and the profile ships that file's hash.
    inline constexpr uint64_t text_begin = astra::offsets::elf::kTextBegin;             // was 0x535F940
    inline constexpr uint64_t text_end = astra::offsets::elf::kTextEnd;               // was 0xB882E00
    inline constexpr uint64_t data_relro_begin = astra::offsets::elf::kDataRelRoBegin;       // was 0xB886F80
    inline constexpr uint64_t data_begin = astra::offsets::elf::kDataBegin;
    inline constexpr uint64_t data_end = astra::offsets::elf::kDataEnd;               // was 0xC46CF80
    inline constexpr uint64_t native_camera_get_main = astra::offsets::unity::kNativeCameraGetMain; // was 0x54C1338

    // ---- object field offsets --------------------------------------------
    // Every one of these already matched the profile.
    inline constexpr uint64_t registry_store = astra::offsets::field::gat::kStore;              // gat::store
    inline constexpr uint64_t store_objects = astra::offsets::field::gzx::kObjects;               // gzx::objects
    inline constexpr uint64_t list_items = astra::offsets::managed::kListItems;
    inline constexpr uint64_t list_count = astra::offsets::managed::kListSize;
    inline constexpr uint64_t array_length = astra::offsets::managed::kArrayLength;
    inline constexpr uint64_t array_data = astra::offsets::managed::kArrayData;
    inline constexpr uint64_t player_local = astra::offsets::field::mfc::kLocalOwned;                // mfc::localOwned
    inline constexpr uint64_t player_parts = astra::offsets::field::mfc::kPartsContainer;                // mfc::partsContainer
    inline constexpr uint64_t player_world = astra::offsets::field::mfc::kWorld;                // mfc::world
    inline constexpr uint64_t net_object_id = astra::offsets::field::mfc::kNetObjectId;               // mfc::netObjectId
    inline constexpr uint64_t player_stats = astra::offsets::field::ake::kStats;                // ake::stats
    inline constexpr uint64_t player_team = astra::offsets::field::ake::kTeam;                 // ake::team
    inline constexpr uint64_t player_visibility = astra::offsets::field::ake::kVisibility;           // ake::visibility
    inline constexpr uint64_t stats_hp = astra::offsets::field::ylw::kHp;                    // ylw::hp
    inline constexpr uint64_t stats_max_hp = astra::offsets::field::ylw::kMaxHp;                // ylw::maxHp
    inline constexpr uint64_t stats_armor = astra::offsets::field::ylw::kArmor;                 // ylw::armor
    inline constexpr uint64_t stats_max_armor = astra::offsets::field::ylw::kMaxArmor;             // ylw::maxArmor
    inline constexpr uint64_t stats_helmet = astra::offsets::field::ylw::kHelmet;                // ylw::helmet
    inline constexpr uint64_t parts_list = astra::offsets::field::part_container::kPartList;                  // rct::partList
    inline constexpr uint64_t transform_a = astra::offsets::field::dwc::kTransformA;                 // dwc::transformA
    inline constexpr uint64_t transform_b = astra::offsets::field::dwc::kTransformB;                 // dwc::transformB
    inline constexpr uint64_t model_transform = astra::offsets::field::jgi::kTransform;             // jgi::transform
    inline constexpr uint64_t model_animator = astra::offsets::field::jgi::kAnimator;              // jgi::animator
    inline constexpr uint64_t unity_cached_ptr = astra::offsets::managed::kUnityObjectCachedPtr;
    inline constexpr uint64_t camera_view = astra::offsets::managed::kNativeCameraWorldToCameraMatrix;
    inline constexpr uint64_t camera_projection = astra::offsets::managed::kNativeCameraProjectionMatrix;

    // ---- uyg (WeaponPart); nrk_* aliases kept for legacy callers ----------
    // The profile separates team from the hit transform. The camera fallback
    // in player.hpp was reading +0x40 and calling it the hit transform; that
    // slot is the team id, and the transform is at +0x48.
    inline constexpr uint64_t nrk_weapon_context = astra::offsets::field::uyg::kWeaponContext;
    inline constexpr uint64_t nrk_team = astra::offsets::field::uyg::kTeam;
    inline constexpr uint64_t nrk_hit_transform = astra::offsets::field::uyg::kHitTransform;           // was read as +0x40
    inline constexpr uint64_t nrk_active_weapon = astra::offsets::field::uyg::kActiveWeapon;
    inline constexpr uint64_t nrk_aim_state = astra::offsets::field::uyg::kAimState;

    // ---- jrx (active weapon) --------------------------------------------
    inline constexpr uint64_t qjf_weapon_id = astra::offsets::field::jrx::kWeaponId;
    inline constexpr uint64_t qjf_magazine_ammo = astra::offsets::field::jrx::kMagazineAmmo;
    inline constexpr uint64_t qjf_reserve_ammo = astra::offsets::field::jrx::kReserveAmmo;
}

struct remote_map { uint64_t begin{}, end{}; bool writable{}; };
inline std::vector<remote_map> g_scan_maps;
// Registry-only scan order: sample small prefixes of likely heaps first, then
// scan the remaining bytes in full. This does NOT change the read-rate ceiling
// or the scan coverage of the target process.
inline std::vector<remote_map> g_registry_scan_maps;
// Large anonymous mappings are a secondary phase. The first sweep retains
// the original low-latency set; later sweeps cover bounded large mappings.
inline std::vector<remote_map> g_registry_deferred_maps;
inline size_t g_registry_map = 0, g_camera_map = 0;
inline uint64_t g_registry_cursor = 0, g_camera_cursor = 0;
inline uint64_t g_camera_next_address = 0;
inline std::atomic<uint64_t> g_registry{0};
// Last confirmed address is only a same-process recovery hint. It is always
// validated again against the current class, store and roster before reuse.
inline std::atomic<uint64_t> g_registry_resume_hint{0};
inline long long g_registry_resume_next_ms = 0;
inline long long g_registry_unreadable_region_until_ms = 0;
inline uint64_t g_camera = 0;
inline uint64_t g_registry_last_region_begin = 0, g_registry_last_region_end = 0;
inline registry_round_history::History g_registry_region_history{};
inline registry_adaptive_priority::Learner g_registry_adaptive_priority{};
inline registry_runtime_anchor::Resolver g_registry_runtime_anchor{};
inline registry_resilience::Health g_registry_health{};
inline registry_resilience::RegionProbe g_registry_region_probe{};
inline round_recovery::Watchdog g_round_watchdog{};
inline round_recovery::EpochMonitor g_round_epoch{};
inline long long g_fast_probe_after_ms = 0;
inline long long g_recovery_started_ms = 0;
inline std::atomic<bool> g_registry_recovery_active{false};
// Recovery requests originate on the renderer; scan maps and cursors belong
// to the background scanner. Never rebuild its vectors on the UI thread.
inline registry_scan_refresh::Signal g_registry_refresh_requested{};
inline void reset_scan_liveness();
inline int g_scan_pid = -1;
inline uint64_t g_scan_lib = 0;
inline uint64_t g_registry_scanned = 0, g_camera_scanned = 0;
inline unsigned g_registry_cycles = 0, g_camera_cycles = 0;
struct player_cache_entry { uint32_t id{}; uint64_t object{}; long long seen_ms{}; };
inline std::vector<player_cache_entry> g_player_cache;
inline size_t g_player_scan_map = 0;
inline uint64_t g_player_scan_cursor = 0;
inline uint64_t g_player_scan_bytes = 0;
struct camera_candidate { uint64_t address{}; matrix view{}; matrix projection{}; int view_off{-1}; int proj_off{-1}; };
inline std::vector<camera_candidate> g_camera_candidates;
struct vtable_check { uint64_t address{}; bool valid{}; };
inline std::vector<vtable_check> g_vtable_checks;
inline bool g_get_main_dumped = false;

inline void reset() {
    reset_scan_liveness();
    g_registry_health.reset();
    g_registry_region_probe.reset();
    g_registry_adaptive_priority.reset();
    g_registry_runtime_anchor.reset();
    g_round_watchdog.reset();
    g_round_epoch.reset();
    g_fast_probe_after_ms = 0;
    g_recovery_started_ms = 0;
    g_registry_recovery_active = false;
    g_registry_refresh_requested.reset();
    g_registry.store(0, std::memory_order_release);
    g_registry_resume_hint.store(0, std::memory_order_release);
    g_registry_resume_next_ms = 0;
    g_registry_unreadable_region_until_ms = 0;
    g_camera = 0; g_scan_maps.clear(); g_registry_scan_maps.clear();
    g_registry_deferred_maps.clear();
    g_registry_map = g_camera_map = 0; g_registry_cursor = g_camera_cursor = 0;
    g_camera_next_address = 0;
    g_registry_scanned = g_camera_scanned = 0;
    g_registry_cycles = g_camera_cycles = 0;
    g_player_cache.clear();
    g_camera_candidates.clear();
    g_vtable_checks.clear();
    g_get_main_dumped = false;
    g_player_scan_map = 0; g_player_scan_cursor = 0; g_player_scan_bytes = 0;
}

inline void ensure_scan_context() {
    if (g_scan_pid != proc::pid || g_scan_lib != proc::lib) {
        reset();
        game_reset::full();   // clears camera/il2cpp globals declared later
        // Old region addresses are meaningless in a new process.
        g_registry_last_region_begin = g_registry_last_region_end = 0;
        g_registry_region_history.reset();
        g_scan_pid = proc::pid;
        g_scan_lib = proc::lib;
        diag::log("INFO", "scan context reset pid=%d libunity=0x%llx", proc::pid,
                  (unsigned long long)proc::lib);
    }
}

inline bool plausible(uint64_t p) { return p >= 0x10000 && p < 0x0001000000000000ULL; }

// An il2cpp metadata-usage slot holds an ENCODED TOKEN until the runtime
// initializes that class, and only then becomes an Il2CppClass*. The encoding
// is (usageType << 29) | index, so an unresolved slot reads as a small value
// such as 0x20022C4B (usageType 1 = TypeInfo, index 142411).
//
// Treating that token as a class pointer is silently fatal: no object's class
// word can ever equal it, every comparison fails, and the registry search then
// sweeps the entire address space forever. Mapped pointers on this 64-bit
// runtime are always above 4 GiB, which separates the two cases cleanly.
inline void registry_async_mark_invalid();
inline bool registry_async_ready();
// Diagnostic only. The scanner worker publishes the metadata state,
// and the UI reads it without touching the remote process.
inline std::atomic<typeinfo_guard::State> g_registry_metadata_state{typeinfo_guard::State::Unknown};
inline bool typeinfo_resolved(uint64_t slot) {
    return typeinfo_guard::resolved_class(slot);
}

// Reads a TypeInfo slot, returning 0 while it still holds an unresolved
// token. Every consumer treats 0 as "class not available yet" already, so
// this turns a silent mismatch into a clean wait.
inline bool typeinfo_is_token(uint64_t slot) {
    return typeinfo_guard::metadata_token(slot);
}
inline bool exact_class(uint64_t object, uint64_t klass) {
    return object && klass && rpm<uint64_t>(object) == klass;
}

// TypeInfo is stable within one engine epoch; avoid the same remote read for
// each registry, camera and name lookup. Pending TypeInfo tokens are retried.
// This cache never touches player state or the ESP rendering path.
inline astra::il2cpp_meta::TypeInfoCache g_metadata_typeinfo_cache;
inline uint64_t class_at(uint64_t rva) {
    auto& engine = memv2::engine();
    if (proc::pid <= 0 || !proc::lib) return 0;
    // mem_read() binds the engine before every read in the legacy path.
    // Preserve that behavior for the first metadata request too.
    if (engine.pid() != proc::pid || engine.base() != proc::lib)
        engine.bind(proc::pid, proc::lib);
    return g_metadata_typeinfo_cache.resolve(
        {proc::pid, proc::lib, engine.epoch()}, rva, memv2::clock_ms(),
        [](uint64_t address, void* destination, size_t size) {
            return mem_read(address, destination, size);
        });
}

// Heap object pointers on this 64-bit runtime are always above 4 GiB; field
// values also contain floats/ints which must not be probed as pointers.
inline bool obj_ptr(uint64_t p) { return p >= 0x100000000ULL && p < 0x800000000000ULL; }

// ---- il2cpp klass resolution ----
// Read class names straight out of the live Il2CppClass so every object can
// be identified by name (dump.cs lookup) instead of guessed typeinfo RVAs.
//
// This build (v1.0.0 remastered) uses a newer il2cpp metadata layout than the
// old v24 `name@+0x10` scheme. Verified live against a running game instance:
//   * klass + 0x198  => pointer to the class's own string table. The first
//     NUL-terminated entry is the CLASS NAME ("Camera", "gat", etc.); the
//     entries that follow are member/method names for that class.
//   * klass + 0x0d8  => pointer into the containing image's string table,
//     whose first entry is the namespace list start (e.g. "UnityEngine").
//   * klass + 0x050/+0x120/+0x180 hold self-pointers (byval_arg etc.), so no
//     name/ns strings live near +0x08..+0x20 on this build.
// Confirmed classes at runtime: registry klass -> "gat", sibling -> 
// "WorldObjectsDebugView", camera klass -> "Camera" — all exact dump.cs names.
namespace il2cpp {
    inline uint64_t k_name_off = 0x188;      // class_layout::kName from offsets.hpp
    inline uint64_t k_ns_hint_off = 0x90;   // class_layout::kNamespace from offsets.hpp
    inline int g_layout = 0;  // 0 unknown, 5 = new-metadata layout verified
    inline int g_cache_pid = -1;
    inline uint64_t g_cache_lib = 0;
    struct klass_names { std::string name, ns; };
    inline std::unordered_map<uint64_t, klass_names> g_names;

    inline void invalidate_if_context_changed() {
        if (g_cache_pid != proc::pid || g_cache_lib != proc::lib) {
            g_layout = 0;
            g_names.clear();
            k_name_off = 0x188;
            k_ns_hint_off = 0x90;
            g_cache_pid = proc::pid;
            g_cache_lib = proc::lib;
        }
    }

    // Read a NUL-terminated ASCII string from the target. When allow_empty is
    // set an empty string counts as valid (namespaces may be empty).
    inline bool read_ascii(uint64_t ptr, std::string& out, bool allow_empty) {
        out.clear();
        if (!plausible(ptr)) return false;
        char buf[129]{};
        if (!mem_read(ptr, buf, 64)) return false;
        size_t len = 0;
        while (len < 64 && buf[len]) ++len;
        if (len == 64) {
            if (!mem_read(ptr + 64, buf + 64, 64)) return false;
            while (len < 128 && buf[len]) ++len;
            if (len == 128) return false;  // no terminator inside the window
        }
        for (size_t i = 0; i < len; ++i) {
            const unsigned char c = static_cast<unsigned char>(buf[i]);
            if (c < 0x20 || c > 0x7E) return false;
        }
        if (len == 0 && !allow_empty) return false;
        out.assign(buf, len);
        return true;
    }

    inline bool looks_like_identifier(const std::string& s) {
        for (size_t i = 0; i < s.size(); ++i) {
            const char c = s[i];
            const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '<' ||
                            c == '>' || c == '`' || c == '+' || c == '[' || c == ']' ||
                            c == ',' || c == '/';
            if (!ok) return false;
        }
        return true;
    }

    inline bool probe_layout(uint64_t klass) {
        if (g_layout) return true;
        if (!plausible(klass)) return false;
        // New-metadata layout: [klass + 0x198] is a pointer to the class string
        // table; its first NUL-terminated entry is the class name.
        std::string name, ns;
        if (!read_ascii(rpm<uint64_t>(klass + k_name_off), name, false)) return false;
        g_layout = 5;
        diag::log("KLIB", "il2cpp klass layout=new(0x198) klass=0x%llx name=%s",
                  (unsigned long long)klass, name.c_str());
        return true;
    }

    inline bool ensure_layout() {
        invalidate_if_context_changed();
        if (g_layout) return true;
        static long long last_probe = 0;
        if (!diag::every(last_probe, 1000)) return false;
        // The currently resolved registry slot is labeled nba in the supplied
        // offsets.hpp. The older 'gat' profile comment was incorrect; match
        // the runtime layout rather than assuming the old label.
        const uint64_t known = class_at(v100::registry_typeinfo);
        if (probe_layout(known)) return true;
        if (!plausible(known)) return false;
        // Last-resort heuristic: walk klass+0x0d8 through klass+0x1d8 and pick
        // the first entry that reads back as an identifier-ish string.
        for (uint64_t off = 0x0d8; off <= 0x1d8; off += 8) {
            std::string name;
            if (!read_ascii(rpm<uint64_t>(known + off), name, false)) continue;
            if (!looks_like_identifier(name)) continue;
            k_name_off = off;
            // Namespace pointer is typically at name_off - 0x10 in IL2CPP metadata
            k_ns_hint_off = (off >= 0x10) ? off - 0x10 : 0x0d8;
            g_layout = 5;
            diag::log("KLIB", "il2cpp klass layout=heur name_off=0x%llx ns_off=0x%llx klass=0x%llx name=%s",
                      (unsigned long long)k_name_off, (unsigned long long)k_ns_hint_off,
                      (unsigned long long)known, name.c_str());
            return true;
        }
        return false;
    }

    inline bool klass_identity(uint64_t klass, std::string& name, std::string& ns) {
        name.clear();
        ns.clear();
        invalidate_if_context_changed();
        if (!plausible(klass)) return false;
        auto cached = g_names.find(klass);
        if (cached != g_names.end()) {
            name = cached->second.name;
            ns = cached->second.ns;
            return !name.empty();
        }
        if (!ensure_layout()) return false;
        if (g_layout != 5) return false;
        if (!read_ascii(rpm<uint64_t>(klass + k_name_off), name, false)) return false;
        // Namespace hint: first string of the image table (may be empty).
        if (!read_ascii(rpm<uint64_t>(klass + k_ns_hint_off), ns, true)) ns.clear();
        g_names[klass] = {name, ns};
        return true;
    }

    inline std::string klass_label(uint64_t klass) {
        std::string name, ns;
        if (!klass_identity(klass, name, ns)) return "?";
        if (ns.empty()) return name;
        return ns + "." + name;
    }

    inline bool is_camera_class(uint64_t klass) {
        std::string name, ns;
        if (!klass_identity(klass, name, ns)) return false;
        return name == "Camera" && ns.find("UnityEngine") != std::string::npos;
    }
}

// Scanner planning tuning. Do not increase these independently of the
// per-slice token bucket and slow-read safety gate below.
namespace registry_smart_tuning {
inline constexpr uint64_t kWaveBytes = 256ULL * 1024;
inline constexpr uint64_t kEdgeDepthBytes = 1ULL * 1024 * 1024;
inline constexpr uint64_t kLargeScoutStripeBytes = 64ULL * 1024;
inline constexpr uint64_t kLargeScoutBudgetBytes = 4ULL * 1024 * 1024;
inline constexpr size_t kRemoteReadGroupBytes = 32ULL * 1024;
}

// Train only from a validated address inside a live eligible region.
// This runs on the scanner worker and resets with its process context.
inline void remember_adaptive_registry(uint64_t address) {
    for (const auto* group : {&g_scan_maps, &g_registry_deferred_maps}) {
        for (const auto& map : *group) {
            if (address >= map.begin && address < map.end) {
                if (g_registry_adaptive_priority.remember(address, map.begin, map.end))
                    diag::log("SCAN_LEARN", "validated heap=0x%llx-0x%llx offset_kib=%llu history=%zu",
                              (unsigned long long)map.begin,
                              (unsigned long long)map.end,
                              (unsigned long long)((address - map.begin) / 1024),
                              g_registry_adaptive_priority.learned_regions());
                return;
            }
        }
    }
}

inline void refresh_scan_maps() {
    g_scan_maps.clear();
    // Do not retain segments of a stale mapping after a failed maps refresh.
    g_registry_scan_maps.clear();
    g_registry_deferred_maps.clear();
    g_registry_map = g_camera_map = 0;
    g_registry_cursor = g_camera_cursor = 0;
    if (proc::pid <= 0) return;
    auto& engine = memv2::engine();
    engine.bind(proc::pid, proc::lib);
    // Single V2 maps snapshot for registry/camera discovery. Do not parse
    // /proc/<pid>/maps independently in different subsystems anymore.
    const auto map_result = engine.refresh_maps();
    if (!map_result) {
        diag::log("MEMV2", "map snapshot failed pid=%d status=%s",
                  proc::pid, memv2::error_name(map_result.error));
        return;
    }
    for (const auto& region : engine.maps()) {
        const auto tier = registry_map_policy::classify(region.begin, region.end,
            region.read, region.write, region.name);
        if (tier == registry_map_policy::Tier::Primary)
            g_scan_maps.push_back({region.begin, region.end, true});
        else if (tier == registry_map_policy::Tier::Deferred)
            g_registry_deferred_maps.push_back({region.begin, region.end, true});
    }
    // Match-independent scan order. In successive sessions the registry has
    // been validated in 1 MiB and 48 MiB anonymous mappings; neither is a
    // reliable fixed location or a reliable fixed heap-size class. Interleave
    // probes across every eligible live map before sweeping the interiors.
    // Recovered process-local regions are only short edge-probe hints.
    constexpr uint64_t kWaveBytes = registry_smart_tuning::kWaveBytes;
    constexpr uint64_t kEdgeDepthBytes = registry_smart_tuning::kEdgeDepthBytes;
    // Preserve full coverage while prioritizing heap sizes that previously
    // contained a validated registry in the original AL1. This changes ONLY
    // search order; no eligible map is excluded and scan rate stays bounded.
    auto ranked_maps = g_scan_maps;
    std::stable_sort(ranked_maps.begin(), ranked_maps.end(),
        [](const remote_map& a, const remote_map& b) {
            return registry_heap_priority::rank(a.end - a.begin) <
                   registry_heap_priority::rank(b.end - b.begin);
        });
    const auto scan_plan = registry_scan_order::build_smart(
        ranked_maps, kWaveBytes, kEdgeDepthBytes);
    g_registry_scan_maps = g_registry_region_history.prioritize(
        scan_plan.segments, g_scan_maps, kEdgeDepthBytes);
    const uint64_t last_registry =
        g_registry_resume_hint.load(std::memory_order_acquire);
    const bool scan_large = registry_map_policy::enable_deferred(
        g_registry_cycles, registry_map_policy::contains(g_registry_deferred_maps, last_registry),
        g_scan_maps.empty());
    if (scan_large) {
        const auto large_plan = registry_scan_order::build_smart(
            g_registry_deferred_maps, kWaveBytes, kEdgeDepthBytes);
        g_registry_scan_maps.insert(g_registry_scan_maps.end(),
            large_plan.segments.begin(), large_plan.segments.end());
    } else if (!g_registry_deferred_maps.empty()) {
        // Try short center/edge samples of large mappings during the first
        // sweep. This does not postpone the full scan after cycle one.
        const auto early_scouts = registry_scan_order::scouts(
            g_registry_deferred_maps,
            registry_smart_tuning::kLargeScoutStripeBytes,
            registry_smart_tuning::kLargeScoutBudgetBytes);
        // Interleave after the first primary edge wave, not before the
        // historically successful small heaps.
        const auto insert_at = std::min(g_registry_scan_maps.size(),
                                       2 * ranked_maps.size());
        g_registry_scan_maps.insert(g_registry_scan_maps.begin() + insert_at,
            early_scouts.begin(), early_scouts.end());
        diag::log("SCAN", "early large-map scouts=%zu capped_kib=4096",
                  early_scouts.size());
    }
    // Automatically move previously successful interior positions forward.
    // These are hints only; every primary scan segment remains covered.
    g_registry_scan_maps = g_registry_adaptive_priority.prioritize(
        g_registry_scan_maps, g_scan_maps, g_registry_deferred_maps);
    if (g_registry_adaptive_priority.learned_regions())
        diag::log("SCAN_LEARN", "hints=%zu failed_sweeps=%u regions=%zu",
                  g_registry_adaptive_priority.learned_regions(),
                  g_registry_adaptive_priority.unsuccessful_sweeps(),
                  g_registry_scan_maps.size());
    // During recovery, search a small neighborhood around the previously
    // validated object before sweeping unrelated segments. Coverage stays
    // exact: this only splits/reorders already eligible mapped bytes.
    g_registry_scan_maps = registry_scan_order::promote_window(
        g_registry_scan_maps, g_registry_resume_hint.load(std::memory_order_acquire));
    diag::log("INFO", "registry dynamic scan: maps=%zu waves=%zu stripe_kib=%llu "
              "edge_kib=%llu head=%.1f MiB tail=%.1f MiB middle=%.1f MiB "
              "stratified=%.1f MiB (%zu windows); no fixed region or heap size",
              g_scan_maps.size(), scan_plan.waves,
              (unsigned long long)(kWaveBytes / 1024),
              (unsigned long long)(kEdgeDepthBytes / 1024),
              double(scan_plan.prefix_bytes) / 1048576.0,
              double(scan_plan.suffix_bytes) / 1048576.0,
              double(scan_plan.middle_bytes) / 1048576.0,
              double(scan_plan.stratified_bytes) / 1048576.0,
              scan_plan.stratified_ranges);
    diag::log("SCAN", "large anonymous maps=%zu phase=%s",
              g_registry_deferred_maps.size(), scan_large ? "included" : "deferred");
    if (g_registry_region_history.size())
        diag::log("SCAN", "recent regions=%zu (edge probes only; current maps validated)",
                  g_registry_region_history.size());
    g_registry_map = g_camera_map = 0;
    g_registry_cursor = g_camera_cursor = 0;
    g_player_scan_map = 0;
    g_player_scan_cursor = 0;
    uint64_t total = 0;
    for (const auto& map : g_scan_maps) total += map.end - map.begin;
    diag::log("INFO", "scan map snapshot: ranges=%zu eligible=%.1f MiB", g_scan_maps.size(),
              double(total) / 1048576.0);
}

inline bool validate_registry(uint64_t candidate, uint64_t registry_class, uint64_t store_class) {
    if (!exact_class(candidate, registry_class)) return false;
    uint64_t store = rpm<uint64_t>(candidate + v100::registry_store);
    if (!exact_class(store, store_class)) return false;
    const uint64_t list = rpm<uint64_t>(store + v100::store_objects);
    if (!obj_ptr(list)) return false;
    const int count = rpm<int>(list + v100::list_count);
    if (count < 0 || count > 4096) return false;
    const uint64_t array = rpm<uint64_t>(list + v100::list_items);
    if (count == 0 && !array) return true; // legitimate empty list during loading
    if (!obj_ptr(array)) return false;
    const uint64_t length = rpm<uint64_t>(array + v100::array_length);
    return length >= static_cast<unsigned>(count) && length <= 8192;
}

// A registry can remain structurally valid with an empty player list after a
// round transition. In recovery mode, accept only a registry that contains
// the current local player; otherwise the first stale empty singleton traps
// discovery forever. Initial startup continues to permit an empty registry.
// Bounded, batch-read recovery roster. The same list owner and header must
// survive the read; a concurrent replacement is not accepted as evidence.
inline bool registry_recovery_slots(uint64_t candidate, size_t cap,
                                    std::vector<uint64_t>& slots,
                                    size_t* total_count = nullptr) {
    constexpr registry_roster_window::Layout fields{
        v100::registry_store, v100::store_objects, v100::list_count,
        v100::list_items, v100::array_length, v100::array_data
    };
    return registry_roster_window::capture(
        [](uint64_t a, void* out, size_t bytes) { return mem_read(a, out, bytes); },
        [](uint64_t p) { return obj_ptr(p) && !(p & 7); },
        candidate, fields, cap, slots, total_count) == registry_roster_window::Status::Valid;
}

inline bool registry_contains_local(uint64_t candidate, uint64_t player_class) {
    if (!candidate || !player_class) return false;
    std::vector<uint64_t> slots;
    if (!registry_recovery_slots(candidate, 128, slots)) return false;
    for (const uint64_t player : slots) {
        if (exact_class(player, player_class) &&
            rpm<uint8_t>(player + v100::player_local) != 0 &&
            obj_ptr(rpm<uint64_t>(player + v100::player_world))) return true;
    }
    return false;
}

inline bool registry_contains_live_players(uint64_t candidate, uint64_t player_class) {
    if (!candidate || !player_class) return false;
    std::vector<uint64_t> slots;
    size_t count = 0;
    if (!registry_recovery_slots(candidate, 128, slots, &count) ||
        slots.empty() || count > 128) return false;
    for (const uint64_t player : slots) {
        if (!exact_class(player, player_class)) continue;
        const uint64_t world = rpm<uint64_t>(player + v100::player_world);
        const uint8_t team = rpm<uint8_t>(player + v100::player_team);
        if (obj_ptr(world) && (team == 1 || team == 2) &&
            rpm<uint32_t>(player + v100::net_object_id) != 0) return true;
    }
    return false;
}

inline bool recovery_accepts_registry(uint64_t candidate, uint64_t player_class) {
    if (!g_registry_recovery_active) return true;
    if (registry_contains_local(candidate, player_class)) return true;
    // Death/spectator/freeze-time can temporarily remove the local flag.
    // After 20 s accept a populated roster provisionally, avoiding an
    // endless full-heap scan. The missing-local watchdog remains active and
    // will re-enter recovery if this roster proves stale.
    if (g_recovery_started_ms > 0 &&
        diag::now_ms() - g_recovery_started_ms >= 20000 &&
        registry_contains_live_players(candidate, player_class)) return true;
    return false;
}

// A learned IL2CPP world backlink is valid only after runtime round-trip
// confirmation. Missing/mismatched fields simply leave the old scanner active.
inline registry_runtime_anchor::Session registry_session() {
    return {proc::pid, proc::lib, memv2::engine().epoch()};
}
inline void learn_registry_world_link(uint64_t registry, uint64_t registry_class,
                                     uint64_t store_class) {
    if (!registry || !registry_class || !store_class) return;
    const uint64_t world_class = class_at(v100::client_world_typeinfo);
    if (!world_class) return;
    const bool learned = g_registry_runtime_anchor.observe(
        registry_session(),
        {static_cast<uint32_t>(astra::offsets::field::gat::kWorld),
         static_cast<uint32_t>(astra::offsets::field::njh::kRegistry)},
        registry, registry_class, world_class,
        [](uint64_t a, void* b, size_t n) { return mem_read(a, b, n); },
        [](uint64_t p) { return obj_ptr(p) && !(p & 7); },
        [&](uint64_t candidate) {
            return validate_registry(candidate, registry_class, store_class);
        });
    if (learned) {
        static long long log_ms = 0;
        if (diag::every(log_ms, 10000))
            diag::log("DIRECT_WORLD", "confirmed runtime world backlink; recovery enabled");
    }
}

// Registry search uses independent bounded startup and round-loss boosts.
// The rate cap is not guaranteed throughput. Slow-slice SAFETY overrides both.
// Camera discovery keeps its separate 8 MiB/s rate and 2 MiB burst.
inline constexpr size_t kScanRateNormal = 8 * 1024 * 1024;
inline constexpr size_t kScanRateBoost  = 224 * 1024 * 1024;
inline constexpr size_t kScanRateRecovery = 64 * 1024 * 1024;
inline constexpr size_t kScanRateRoundBoost = 128 * 1024 * 1024;
inline constexpr size_t kScanBurst     = 6 * 1024 * 1024;
inline constexpr size_t kCameraScanBurst = 2 * 1024 * 1024;
inline constexpr long long kBoostWindowMs = 15000;
inline constexpr long long kCooldownWindowMs = 1000;
inline constexpr long long kRoundBoostWindowMs = 12000;
inline constexpr long long kRoundBoostRearmMs = 45000;

inline long long g_scan_ramp_start = 0;
inline int       g_scan_ramp_pid = -1;
inline uint64_t  g_scan_ramp_lib = 0;
inline bool      g_scan_has_players = false;
inline bool      g_scan_ever_validated_players = false;
inline long long g_scan_last_player_ms = 0;
inline int       g_scan_logged_mode = -1;
inline long long g_scan_safety_until = 0;
inline unsigned  g_scan_slow_slices = 0;
inline long long g_scan_sweep_backoff_until_ms = 0;
inline std::atomic<long long> g_scan_round_boost_until_ms{0};
inline std::atomic<long long> g_scan_round_boost_last_start_ms{0};
inline std::atomic<bool> g_registry_scan_running{false};

// 0 = BOOST, 1 = COOLDOWN, 2 = NORMAL, 3 = SAFETY, 4 = RECOVERY.
// One recovery window for an actual verified-registry loss, never for every
// empty roster. Atomic timestamps allow renderer-triggered and worker-triggered
// recovery to coalesce without restarting a boost on each retry.
inline bool arm_round_registry_boost(const char* cause) {
    const long long now = diag::now_ms();
    long long previous = g_scan_round_boost_last_start_ms.load(std::memory_order_acquire);
    if (previous > 0 && now - previous < kRoundBoostRearmMs) return false;
    if (!g_scan_round_boost_last_start_ms.compare_exchange_strong(
            previous, now, std::memory_order_acq_rel)) return false;
    g_scan_round_boost_until_ms.store(now + kRoundBoostWindowMs,
                                      std::memory_order_release);
    diag::log("SCANMODE", "ROUND_BOOST armed cause=%s cap=128 MiB/s window=12s cooldown=45s",
              cause ? cause : "registry_lost");
    return true;
}
// Called by the discovery worker AFTER a previously accepted registry has
// failed its structural/roster checks. This is independent of the short-lived
// UI "players visible" flag, which can be false before a round transition.
inline bool begin_missing_registry_recovery() {
    if (!g_scan_ever_validated_players ||
        g_registry_recovery_active.load(std::memory_order_acquire)) return false;
    const uint64_t old_registry = g_registry.load(std::memory_order_acquire);
    if (old_registry)
        g_registry_resume_hint.store(old_registry, std::memory_order_release);
    g_registry_recovery_active.store(true, std::memory_order_release);
    g_recovery_started_ms = diag::now_ms();
    g_scan_has_players = false;
    const bool boosted = arm_round_registry_boost("async_registry_invalidated");
    diag::log("ROUNDRECOVER", "scanner entered recovery old_registry=0x%llx boosted=%d",
              (unsigned long long)old_registry, int(boosted));
    return true;
}
inline int current_scan_mode() {
    const long long now = diag::now_ms();
    const long long elapsed = g_scan_ramp_start ?
        std::max(0LL, now - g_scan_ramp_start) : kBoostWindowMs;
    return scan_boost_policy::mode(g_scan_ever_validated_players,
        g_scan_has_players, g_registry_recovery_active.load(std::memory_order_acquire),
        g_scan_safety_until > now,
        elapsed % (kBoostWindowMs + kCooldownWindowMs) < kBoostWindowMs,
        g_scan_round_boost_until_ms.load(std::memory_order_acquire) > now);
}
inline size_t current_scan_rate() {
    const int mode = current_scan_mode();
    return mode == 0 ? kScanRateBoost :
           mode == 5 ? kScanRateRoundBoost :
           mode == 4 ? kScanRateRecovery : kScanRateNormal;
}
inline size_t current_scan_burst() { return kScanBurst; }
inline void scan_log_mode() {
    const int mode = current_scan_mode();
    if (mode == g_scan_logged_mode) return;
    g_scan_logged_mode = mode;
    if (mode == 0)
        diag::log("SCANMODE", "BOOST active registry=224 MiB/s burst=6 MiB, bounded 15s window");
    else if (mode == 1)
        diag::log("SCANMODE", "COOLDOWN registry=8 MiB/s for 1s; boost resumes if no players");
    else if (mode == 2)
        diag::log("SCANMODE", "NORMAL registry=8 MiB/s; validated player(s) detected");
    else if (mode == 4)
        diag::log("SCANMODE", "RECOVERY registry=64 MiB/s burst=6 MiB; monitored for slow slices");
    else if (mode == 5)
        diag::log("SCANMODE", "ROUND_BOOST registry=128 MiB/s burst=6 MiB; max 12s, slow-slice safety enabled");
    else
        diag::log("SCANMODE", "SAFETY registry=8 MiB/s; scanner slice latency exceeded limit");
}
inline void scan_mark_players_seen(long long now) {
    g_scan_last_player_ms = now;
    // Initial boost is never re-entered for this process after live players
    // have been validated: a temporary empty roster between rounds is normal.
    g_scan_ever_validated_players = true;
    if (!g_scan_has_players) {
        g_scan_has_players = true;
        scan_log_mode();
    }
}
inline void scan_mark_players_missing(long long now) {
    if (!g_scan_has_players || now - g_scan_last_player_ms < 2000) return;
    g_scan_has_players = false;
    scan_log_mode();
}
inline size_t g_scan_tokens = kScanBurst;
inline long long g_scan_tokens_ms = 0;

inline void reset_scan_liveness() {
    g_scan_ramp_start = 0;
    g_scan_ramp_pid = -1;
    g_scan_ramp_lib = 0;
    g_scan_has_players = false;
    g_scan_ever_validated_players = false;
    g_scan_last_player_ms = 0;
    g_scan_logged_mode = -1;
    g_scan_safety_until = 0;
    g_scan_slow_slices = 0;
    g_scan_sweep_backoff_until_ms = 0;
    g_scan_round_boost_until_ms.store(0, std::memory_order_release);
    g_scan_round_boost_last_start_ms.store(0, std::memory_order_release);
    g_registry_scan_running.store(false, std::memory_order_release);
    g_scan_tokens = kScanBurst;
    g_scan_tokens_ms = 0;
}

// Measure the latency of each scanner slice and downgrade the peak rate
// if repeated reads are slow. This is independent of the ESP renderer.
struct scan_slice_guard {
    long long started_ms = diag::now_ms();
    bool was_fast_mode = current_scan_mode() == 0 ||
                         current_scan_mode() == 4 || current_scan_mode() == 5;
    ~scan_slice_guard() {
        if (!was_fast_mode) return;
        const long long now = diag::now_ms();
        const long long took = std::max(0LL, now - started_ms);
        if (took > 70) {
            if (++g_scan_slow_slices >= 3) {
                g_scan_safety_until = now + 15000;
                g_scan_slow_slices = 0;
                diag::log("SCANMODE", "scan safety fallback for 15s after slow scan slice (%lldms)", took);
                scan_log_mode();
            }
        } else if (took < 35) {
            g_scan_slow_slices = 0;
        }
    }
};

inline size_t scan_take_tokens(size_t want) {
    const long long now = diag::now_ms();
    if (!g_scan_tokens_ms) g_scan_tokens_ms = now;
    const long long elapsed = now - g_scan_tokens_ms;
    const size_t rate = current_scan_rate();
    const size_t burst = current_scan_burst();
    if (elapsed > 0) {
        g_scan_tokens_ms = now;
        const size_t refill = size_t((double(rate) * double(elapsed)) / 1000.0);
        g_scan_tokens = std::min(burst, g_scan_tokens + refill);
    }
    const size_t grant = std::min(want, g_scan_tokens);
    g_scan_tokens -= grant;
    return grant;
}

// Called only after sustained loss of active players or the local flag.
// The existing scan resumes from fresh /proc/maps rather than holding a
// class-valid but obsolete registry across a long defuse/competitive match.
inline void request_round_registry_recovery(const char* reason) {
    if (!g_registry) return;
    // Losing the local flag during a round transition is not proof that the
    // registry has moved. In the 1.0.74 trace this unnecessarily triggered a
    // 1,079 MiB scan and 98 seconds without ESP, only to rediscover the very
    // same registry. Keep a structurally valid, populated registry and let
    // normal player discovery recover the local flag without a heap sweep.
    const bool local_flag_only = reason &&
        std::strcmp(reason, "local_player_missing_15s") == 0;
    if (local_flag_only) {
        const uint64_t registry_class = class_at(v100::registry_typeinfo);
        const uint64_t store_class = class_at(v100::store_typeinfo);
        const uint64_t player_class = class_at(v100::player_typeinfo);
        const bool valid = registry_class && store_class && player_class &&
            validate_registry(g_registry, registry_class, store_class);
        const bool populated = valid && registry_contains_live_players(g_registry, player_class);
        if (registry_resilience::preserve_on_local_gap(local_flag_only, valid, populated)) {
            diag::log("ROUNDRECOVER", "local flag missing; populated registry retained 0x%llx (no full scan)",
                      (unsigned long long)g_registry);
            return;
        }
    }
    const bool empty_roster_reason = reason &&
        (std::strcmp(reason, "async_roster_missing") == 0 ||
         std::strcmp(reason, "players_missing_12s") == 0);
    if (empty_roster_reason && g_scan_last_player_ms > 0) {
        const long long now = diag::now_ms();
        const long long elapsed = now - g_scan_last_player_ms;
        const uint64_t klass = class_at(v100::registry_typeinfo);
        const uint64_t store = class_at(v100::store_typeinfo);
        const bool structure_ok = klass && store &&
            validate_registry(g_registry, klass, store);
        if (registry_round_history::hold_during_empty_transition(
                structure_ok, g_scan_ever_validated_players, elapsed)) {
            static long long last_hold_log = 0;
            if (diag::every(last_hold_log, 10000))
                diag::log("ROUNDHOLD", "empty roster %lldms; retaining valid registry, no heap sweep yet",
                          elapsed);
            return;
        }
    }
    registry_async_mark_invalid();
    g_registry_health.reset();
    const uint64_t old = g_registry.load(std::memory_order_acquire);
    // Hint only. Never render from this address unless live object checks pass.
    if (old) g_registry_resume_hint.store(old, std::memory_order_release);
    g_registry = 0;
    g_registry_recovery_active = true;
    g_recovery_started_ms = diag::now_ms();
    g_fast_probe_after_ms = 0;
    g_player_cache.clear();
    g_registry_cycles = 0;
    g_registry_scanned = 0;
    g_scan_has_players = false;
    if (g_scan_ever_validated_players) arm_round_registry_boost(reason);
    g_scan_ramp_start = diag::now_ms();
    g_scan_tokens = kScanBurst;
    g_scan_tokens_ms = 0;
    g_registry_refresh_requested.request();
    g_scan_sweep_backoff_until_ms = 0;
    diag::log("ROUNDRECOVER", "reason=%s old_registry=0x%llx scan_refresh=queued",
              reason, (unsigned long long)old);

}

inline void log_vcontainer_root_probe() {
    static long long last_probe_log = 0;
    if (!diag::every(last_probe_log, 10000)) return;
    const auto root = registry_vcontainer_root::inspect(
        proc::lib,
        [](uint64_t a, void* out, size_t size) { return mem_read(a, out, size); },
        [](uint64_t p) { return obj_ptr(p) && !(p & 7); });
    diag::log("VCROOT", "status=%s stage=%s root=0x%llx container=0x%llx "
              "settings=%s/raw:0x%llx lifetime=%s/raw:0x%llx "
              "standard=%s/raw:0x%llx scoped=%s/raw:0x%llx "
              "observed_name=%s name_offset=0x%x name_raw_188=0x%llx "
              "name_raw_198=0x%llx client_world_service=unresolved",
              registry_vcontainer_root::status_name(root.status),
              registry_vcontainer_root::stage_name(root.stage),
              (unsigned long long)root.root_scope,
              (unsigned long long)root.root_container,
              registry_vcontainer_root::slot_name(root.settings.state),
              (unsigned long long)root.settings.raw,
              registry_vcontainer_root::slot_name(root.lifetime.state),
              (unsigned long long)root.lifetime.raw,
              registry_vcontainer_root::slot_name(root.standard_container.state),
              (unsigned long long)root.standard_container.raw,
              registry_vcontainer_root::slot_name(root.scoped_container.state),
              (unsigned long long)root.scoped_container.raw,
              root.observed_name.empty() ? "-" : root.observed_name.c_str(),
              unsigned(root.verified_name_offset),
              (unsigned long long)root.name_ptr_primary,
              (unsigned long long)root.name_ptr_legacy);
}

// A missing static IL2CPP chain is not a reason to skip player discovery.
// The active scanner below resolves the registry independently of VContainer.
// Legacy 1.0.145 incremental heap scanner, enabled as a verified fallback.
// Its first stage prefers metadata, confirmed world anchors and cached addresses.
inline bool scan_registry(size_t budget = kScanBurst) {
    ensure_scan_context();
    if (g_registry_refresh_requested.consume()) {
        g_registry_cycles = 0;
        g_registry_scanned = 0;
        g_scan_sweep_backoff_until_ms = 0;
        g_scan_has_players = false;
        g_scan_ramp_start = diag::now_ms();
        g_scan_tokens = kScanBurst;
        g_scan_tokens_ms = 0;
        g_scan_slow_slices = 0;
        g_registry_region_probe.reset();
        refresh_scan_maps();
        diag::log("ROUNDRECOVER", "scan refresh applied on worker; maps=%zu",
                  g_registry_scan_maps.size());
    }
    // Sample each required metadata slot just once per scan invocation. This
    // distinguishes a genuine unresolved token from an unreadable address.
    typeinfo_guard::Sample slots{};
    slots.registry_ok = mem_read(proc::lib + v100::registry_typeinfo,
                                 &slots.registry, sizeof(slots.registry));
    slots.store_ok = mem_read(proc::lib + v100::store_typeinfo,
                              &slots.store, sizeof(slots.store));
    slots.player_ok = mem_read(proc::lib + v100::player_typeinfo,
                               &slots.player, sizeof(slots.player));
    const auto state = typeinfo_guard::evaluate_accessible(
        slots, [](uint64_t a, void* out, size_t bytes) {
            return mem_read(a, out, bytes);
        });
    g_registry_metadata_state.store(state, std::memory_order_release);
    const uint64_t registry_class = typeinfo_resolved(slots.registry) && slots.registry_ok
        ? slots.registry : 0;
    const uint64_t store_class = typeinfo_resolved(slots.store) && slots.store_ok
        ? slots.store : 0;
    const uint64_t player_class = typeinfo_resolved(slots.player) && slots.player_ok
        ? slots.player : 0;
    static typeinfo_guard::State previous = typeinfo_guard::State::Unknown;
    static long long state_since_ms = 0;
    static long long last_status_ms = 0;
    static long long metadata_wait_since_ms = 0;
    static int metadata_pid = -1;
    static uint64_t metadata_base = 0;
    const long long sampled_at = diag::now_ms();
    if (metadata_pid != proc::pid || metadata_base != proc::lib) {
        metadata_pid = proc::pid; metadata_base = proc::lib;
        metadata_wait_since_ms = 0; previous = typeinfo_guard::State::Unknown;
    }
    if (state != typeinfo_guard::State::Ready && !metadata_wait_since_ms)
        metadata_wait_since_ms = sampled_at;
    else if (state == typeinfo_guard::State::Ready && metadata_wait_since_ms) {
        diag::log("SCANNER", "metadata initialization completed after %lldms (game runtime; not heap-scan time)",
                  sampled_at - metadata_wait_since_ms);
        metadata_wait_since_ms = 0;
    }
    if (state != previous) {
        previous = state;
        state_since_ms = sampled_at;
        last_status_ms = 0;
    }
    if (!last_status_ms || sampled_at - last_status_ms >= 5000) {
        last_status_ms = sampled_at;
        diag::log(state == typeinfo_guard::State::Ready ? "TYPEINFO" : "WAIT",
                  "metadata=%s elapsed_ms=%lld registry=0x%llx store=0x%llx player=0x%llx",
                  typeinfo_guard::name(state), sampled_at - state_since_ms,
                  (unsigned long long)slots.registry,
                  (unsigned long long)slots.store,
                  (unsigned long long)slots.player);
    }
    if (state != typeinfo_guard::State::Ready) {
        g_registry_scan_running.store(false, std::memory_order_release);
        return false;
    }

    // Fast path: traverse a verified IL2CPP static root and validate the
    // resulting registry with the same checks as the fallback scanner.
    // The supplied dump does not prove such a root; kTargetPath is therefore
    // deliberately unconfigured. Existing asynchronous discovery remains live.
    if (!registry_metadata_direct::valid_path(registry_metadata_direct::kTargetPath)) {
        static int direct_unavailable_pid = -1;
        static uint64_t direct_unavailable_lib = 0;
        if (direct_unavailable_pid != proc::pid || direct_unavailable_lib != proc::lib) {
            direct_unavailable_pid = proc::pid;
            direct_unavailable_lib = proc::lib;
            diag::log("DIRECT_META", "status=no_verified_path fallback=async_scan");
        }
    }
    if (registry_metadata_direct::valid_path(registry_metadata_direct::kTargetPath)) {
        static long long next_direct_probe_ms = 0;
        const long long direct_now = diag::now_ms();
        if (direct_now >= next_direct_probe_ms) {
            next_direct_probe_ms = direct_now + 250;
            const auto direct = registry_metadata_direct::resolve(
                proc::lib, registry_metadata_direct::kTargetPath,
                [](uint64_t a, void* out, size_t size) { return mem_read(a, out, size); },
                [](uint64_t p) { return obj_ptr(p); },
                [&](uint64_t candidate) {
                    return validate_registry(candidate, registry_class, store_class) &&
                           recovery_accepts_registry(candidate, player_class);
                });
            if (direct.status == registry_metadata_direct::Status::Resolved) {
                g_registry = direct.registry;
                remember_adaptive_registry(direct.registry);
                learn_registry_world_link(direct.registry, registry_class, store_class);
                g_registry_recovery_active = false;
                g_recovery_started_ms = 0;
                g_registry_cycles = 0;
                diag::log("DIRECT_META", "registry resolved and validated at 0x%llx",
                          (unsigned long long)direct.registry);
                return true;
            }
            static long long last_direct_diag_ms = 0;
            if (diag::every(last_direct_diag_ms, 10000))
                diag::log("DIRECT_META", "status=%s fallback=async_scan",
                          registry_metadata_direct::status_name(direct.status));
        }
    }

    // Observe class identities through the external-safe metadata adapter.
    // Diagnostic only: the obfuscated class names and the layout may change;
    // never make player discovery depend on the result of this probe.
    static long long last_meta_diag_ms = 0;
    if (diag::every(last_meta_diag_ms, 15000)) {
        auto remote_read = [](uint64_t address, void* destination, size_t size) {
            return mem_read(address, destination, size);
        };
        astra::il2cpp_meta::Identity registry_id{}, store_id{}, player_id{};
        const auto name_offset = astra::offsets::class_layout::kName;
        const auto namespace_offset = astra::offsets::class_layout::kNamespace;
        const bool registry_named = astra::il2cpp_meta::class_identity(
            registry_class, name_offset, namespace_offset, remote_read, registry_id);
        const bool store_named = astra::il2cpp_meta::class_identity(
            store_class, name_offset, namespace_offset, remote_read, store_id);
        const bool player_named = astra::il2cpp_meta::class_identity(
            player_class, name_offset, namespace_offset, remote_read, player_id);
        const auto cache_stats = g_metadata_typeinfo_cache.stats();
        diag::log("IL2CPP_META", "remote=1 registry=%s store=%s player=%s classes=(0x%llx,0x%llx,0x%llx) cache_entries=%zu cache_hits=%llu remote_reads=%llu pending_skips=%llu invalidations=%llu",
                  registry_named ? registry_id.name.c_str() : "?",
                  store_named ? store_id.name.c_str() : "?",
                  player_named ? player_id.name.c_str() : "?",
                  (unsigned long long)registry_class,
                  (unsigned long long)store_class,
                  (unsigned long long)player_class,
                  cache_stats.entries,
                  (unsigned long long)cache_stats.hits,
                  (unsigned long long)cache_stats.remote_reads,
                  (unsigned long long)cache_stats.pending_skips,
                  (unsigned long long)cache_stats.invalidations);
    }

    // Keep the live registry first. Learn an O(1) recovery anchor only if the
    // exact world <-> registry relation is observed in this process.
    if (validate_registry(g_registry, registry_class, store_class) &&
        recovery_accepts_registry(g_registry, player_class)) {
        if (!g_registry_runtime_anchor.armed())
            learn_registry_world_link(g_registry, registry_class, store_class);
        return true;
    }
    // A failed worker request for a registry previously seen in this process
    // is a real recovery transition even if the UI already cleared its
    // "players present" flag. Otherwise the 12 s recovery boost never arms.
    begin_missing_registry_recovery();
    const uint64_t world_class = class_at(v100::client_world_typeinfo);
    if (world_class && g_registry_runtime_anchor.armed()) {
        const auto direct_world = g_registry_runtime_anchor.resolve(
            registry_session(), registry_class, world_class,
            [](uint64_t a, void* b, size_t n) { return mem_read(a, b, n); },
            [](uint64_t p) { return obj_ptr(p) && !(p & 7); },
            [&](uint64_t candidate) {
                return validate_registry(candidate, registry_class, store_class) &&
                       recovery_accepts_registry(candidate, player_class);
            });
        if (direct_world.status == registry_runtime_anchor::Status::Resolved) {
            g_registry = direct_world.registry;
            remember_adaptive_registry(direct_world.registry);
            g_registry_cycles = 0;
            g_registry_recovery_active = false;
            g_recovery_started_ms = 0;
            diag::log("DIRECT_WORLD", "recovered registry from verified world backlink");
            return true;
        }
        static long long direct_world_log_ms = 0;
        if (diag::every(direct_world_log_ms, 10000))
            diag::log("DIRECT_WORLD", "status=%s fallback=resume_or_scan",
                      registry_runtime_anchor::status_name(direct_world.status));
    }
    // A round transition may recreate the contents at the SAME registry
    // address. Check that validated pointer first: this is a handful of
    // reads, not a second multi-hundred-MiB heap sweep. The hint is scoped to
    // this PID/library and the current /proc/maps snapshot.
    const uint64_t resume_hint = g_registry_resume_hint.load(std::memory_order_acquire);
    const long long resume_now = diag::now_ms();
    if (resume_hint && resume_now >= g_registry_resume_next_ms) {
        g_registry_resume_next_ms = resume_now + 1000;
        if (g_scan_maps.empty()) refresh_scan_maps();
        const bool mapped = std::any_of(g_scan_maps.begin(), g_scan_maps.end(),
            [resume_hint](const remote_map& m) {
                return resume_hint >= m.begin && resume_hint < m.end;
            });
        if (mapped && validate_registry(resume_hint, registry_class, store_class) &&
            recovery_accepts_registry(resume_hint, player_class)) {
            g_registry = resume_hint;
            remember_adaptive_registry(resume_hint);
            learn_registry_world_link(resume_hint, registry_class, store_class);
            g_registry_recovery_active = false;
            g_recovery_started_ms = 0;
            diag::log("ROUNDRECOVER", "validated registry resumed without full memory sweep");
            return true;
        }
    }

    // After TypeInfo resolves, give the game a few seconds to finish its own
    // class initialization before we start the heavy memory sweep.  Scanning
    // during the loading-screen transition is the most common anti-cheat
    // trigger — the game measures process_vm_readv pressure and kills itself.
    {
        static long long resolved_at = 0;
        static int resolved_pid = -1;
        static uint64_t resolved_lib = 0;
        // A library remap within the same PID also needs stabilization.
        if (resolved_pid != proc::pid || resolved_lib != proc::lib) {
            resolved_at = 0;
            resolved_pid = proc::pid;
            resolved_lib = proc::lib;
        }
        if (!resolved_at) resolved_at = diag::now_ms();
        const bool fast_resume = g_registry_runtime_anchor.armed() ||
            g_registry_resume_hint.load(std::memory_order_acquire) != 0;
        const long long stabilize_ms = fast_resume ? 2000 : 3500;
        const long long since = diag::now_ms() - resolved_at;
        if (since < stabilize_ms) {
            static long long delay_log = 0;
            if (diag::every(delay_log, 1000))
                diag::log("WAIT", "delaying scan start %.1fs to let the game stabilize (resume=%d)",
                          (double(stabilize_ms) - double(since)) / 1000.0, fast_resume ? 1 : 0);
            return false;
        }
        // Start the adaptive rate ramp from the moment scanning actually begins.
        if (g_scan_ramp_pid != proc::pid || g_scan_ramp_lib != proc::lib) {
            g_scan_ramp_start = diag::now_ms();
            g_scan_ramp_pid = proc::pid;
            g_scan_ramp_lib = proc::lib;
            g_scan_has_players = false;
            g_scan_last_player_ms = 0;
            g_scan_logged_mode = -1;
            g_scan_tokens = kScanBurst;
            g_scan_tokens_ms = 0;
            g_scan_slow_slices = 0;
            g_scan_safety_until = 0;
            diag::log("INFO", "registry adaptive scan started; BOOST 224 MiB/s, NORMAL 8 MiB/s, 6 MiB burst; 15s/5s cycle; safety enabled");
            scan_log_mode();
        }
    }

    g_registry_scan_running.store(true, std::memory_order_release);

    // Re-enter BOOST when a previously valid registry disappears between maps.
    const uint64_t invalidated_registry = g_registry.load(std::memory_order_acquire);
    const bool registry_invalidated = invalidated_registry != 0;
    if (registry_invalidated)
        g_registry_resume_hint.store(invalidated_registry, std::memory_order_release);
    // Recovery activation is handled once after registry validation fails,
    // not gated on an unreliable UI liveness flag here. Re-entering this
    // loop must not reset the cooldown or extend the boost window.
    if (registry_invalidated) g_scan_has_players = false;
    g_registry = 0;
    // One refresh per actual loss, not every scan tick. Ensures the saved
    // validated heap is searched before re-reading a full 1+ GiB map set.
    if (registry_invalidated && g_registry_last_region_begin)
        refresh_scan_maps();
    scan_log_mode();

    // Token-bucket and per-slice latency caps stay active at all RAM levels.
    // Scan progress is never suspended solely because MemAvailable is low.

    // Opportunistic process-local recovery window, not a fixed region. The
    // full dynamic map scan runs independently and can find a moved registry.
    const long long fast_probe_now = diag::now_ms();
    const auto is_previous_region = [](const remote_map& map) {
        return map.begin == g_registry_last_region_begin &&
               map.end == g_registry_last_region_end;
    };
    const bool last_region_still_mapped =
        std::any_of(g_scan_maps.begin(), g_scan_maps.end(), is_previous_region) ||
        std::any_of(g_registry_deferred_maps.begin(), g_registry_deferred_maps.end(),
                    is_previous_region);
    if (g_registry_last_region_begin && !last_region_still_mapped) {
        g_registry_region_probe.reset();
        g_registry_unreadable_region_until_ms = 0;
        g_registry_last_region_begin = g_registry_last_region_end = 0;
        diag::log("SCAN", "previous registry mapping no longer present; dynamic sweep continues");
    }
    if (last_region_still_mapped && g_registry_last_region_begin &&
        g_registry_last_region_end > g_registry_last_region_begin &&
        fast_probe_now >= g_fast_probe_after_ms &&
        fast_probe_now >= g_registry_unreadable_region_until_ms) {
        g_fast_probe_after_ms = fast_probe_now + 3000;  // one attempt per 3s
        const uint64_t rbegin = g_registry_last_region_begin;
        const uint64_t rend   = g_registry_last_region_end;
        const size_t   rsize  = size_t(rend - rbegin);
        // The last validated region is often 16 MiB. The previous 4 MiB
        // cap silently skipped it and forced a full gigabyte-scale sweep.
        // Probe one 4 MiB window every 3s; remember progress in the worker.
        // Bound the entire region to avoid excessive recovery work.
        if (rsize <= 64 * 1024 * 1024) {
            uint64_t address = 0;
            size_t bytes = 0;
            if (g_registry_region_probe.window(proc::pid, proc::lib, rbegin, rend,
                    4 * 1024 * 1024, address, bytes)) {
                const auto search = registry_region_search::find(address, bytes, registry_class,
                    [](uint64_t addr, void* dst, size_t length) {
                        return mem_read(addr, dst, length);
                    },
                    [&](uint64_t candidate) {
                        return validate_registry(candidate, registry_class, store_class) &&
                               recovery_accepts_registry(candidate, player_class);
                    });
                if (search.found) {
                    g_registry = search.found;
                    remember_adaptive_registry(search.found);
                    learn_registry_world_link(search.found, registry_class, store_class);
                    g_registry_cycles = 0;
                    if (g_registry_recovery_active)
                        diag::log("ROUNDRECOVER", "local registry recovered via bounded region scan");
                    g_registry_recovery_active = false;
                    g_recovery_started_ms = 0;
                    g_registry_region_probe.reset();
                    g_registry_region_history.remember(rbegin, rend);
                    diag::log("INFO", "registry re-found at 0x%llx via region window",
                              (unsigned long long)g_registry.load());
                    return true;
                }
                // Repeated page-by-page retries against an unreadable
                // historical mapping caused I/O spikes during transitions.
                // The dynamic scan continues; suppress only this optional
                // shortcut for 10 s after a completely unreadable window.
                if (search.pages_unreadable && !search.pages_recovered &&
                    !search.chunks_read)
                    g_registry_unreadable_region_until_ms = fast_probe_now + 10000;
                if (search.pages_unreadable || search.pages_recovered) {
                    static long long page_log = 0;
                    if (diag::every(page_log, 10000))
                        diag::log("ROUNDRECOVER", "partial region read: recovered_pages=%zu unreadable_pages=%zu",
                                  search.pages_recovered, search.pages_unreadable);
                }
                static long long region_log = 0;
                if (diag::every(region_log, 10000))
                    diag::log("SCAN", "recovery window 0x%llx size=%.1f MiB (last valid region)",
                              (unsigned long long)address, double(bytes) / 1048576.0);
            }
        }
    }

    // Only pause BETWEEN complete unsuccessful sweeps, never between
    // individual 256 KiB slices. The previous placement reduced a 6 MiB
    // window to a single step every five seconds after three sweeps.
    if (diag::now_ms() < g_scan_sweep_backoff_until_ms) return false;

    if (g_scan_maps.empty()) refresh_scan_maps();
    if (g_registry_scan_maps.empty()) {
        g_registry_scan_running.store(false, std::memory_order_release);
        return false;  // maps not yet available; use slower retry cadence
    }

    scan_log_mode();
    budget = scan_take_tokens(budget);
    if (budget < 16) return false;        // no allowance this frame; try later

    scan_slice_guard latency_guard;
    // Scan slices run on one worker thread. Reuse the 256 KiB word buffer
    // between ticks instead of allocating/freeing it for every discovery pass.
    // The readable-page gate below still rejects data from failed reads.
    thread_local std::vector<uint64_t> words;
    size_t consumed = 0;
    while (g_registry_map < g_registry_scan_maps.size()) {
        if (consumed >= budget) break;         // allowance spent; resume where we stopped
        const auto& map = g_registry_scan_maps[g_registry_map];
        uint64_t cursor = g_registry_cursor ? g_registry_cursor : map.begin;

        // "No bytes left in THIS map" and "no budget left right now" are two
        // different things and must not share one exit. Collapsing them is
        // what let a small per-call allowance mark every map as finished:
        // 1123 maps were retired in milliseconds having read 15 MiB of 1676,
        // the cycle counter ran up, and the search was throttled before it had
        // actually looked anywhere.
        const uint64_t left_in_map = cursor < map.end ? map.end - cursor : 0;
        if (left_in_map < 16) { ++g_registry_map; g_registry_cursor = 0; continue; }

        size_t bytes = size_t(std::min<uint64_t>(budget - consumed,
                                                 std::min<uint64_t>(left_in_map, 256 * 1024)));
        // Keep remote reads page-aligned: unaligned token slices could span
        // two actual target pages and magnify failed-read retries.
        if (bytes >= 4096 && left_in_map >= 4096) bytes &= ~size_t(4095);
        else bytes &= ~size_t(7);
        if (bytes < 16) break;
        words.resize(bytes / 8);
        constexpr size_t kReadPage = 4096;
        thread_local std::vector<uint8_t> readable_pages;
        readable_pages.resize((bytes + kReadPage - 1) / kReadPage);
        // Retry failed bulk reads as 32-KiB groups first, then pages only
        // within failed groups. The mask excludes every failed page.
        const auto read_result = registry_smart_read::read(
            cursor, words.data(), bytes, readable_pages.data(), readable_pages.size(),
            [](uint64_t addr, void* out, size_t length) {
                return mem_read(addr, out, length);
            }, 4096, registry_smart_tuning::kRemoteReadGroupBytes);
        const bool full_read = read_result.complete;
        if (!full_read) {
            static long long salvage_log = 0;
            if (diag::every(salvage_log, 15000))
                diag::log("SCAN", "smart read recovered=%zu unreadable=%zu calls=%zu",
                          read_result.readable_pages, read_result.unreadable_pages,
                          read_result.requests);
        }
        {
            uint64_t found_candidate = 0;
            registry_word_search::visit(cursor, words.data(), words.size(),
                registry_class, full_read ? nullptr : readable_pages.data(),
                readable_pages.size(), kReadPage,
                [&](uint64_t candidate) {
                    if (!validate_registry(candidate, registry_class, store_class) ||
                        !recovery_accepts_registry(candidate, player_class)) return false;
                    found_candidate = candidate;
                    return true;
                });
            if (found_candidate) {
                    g_registry = found_candidate;
                    remember_adaptive_registry(found_candidate);
                    learn_registry_world_link(found_candidate, registry_class, store_class);
                    g_registry_region_probe.reset();
                    g_registry_cycles = 0;
                    if (g_registry_recovery_active)
                        diag::log("ROUNDRECOVER", "local registry recovered after %.1f MiB",
                                  double(g_registry_scanned) / 1048576.0);
                    if (g_registry_recovery_active &&
                        !registry_contains_local(g_registry, player_class))
                        diag::log("ROUNDRECOVER", "provisional registry without local; still monitoring local identity");
                    g_registry_recovery_active = false;
                    g_recovery_started_ms = 0;
                    // Remember which region held the registry so a round change
                    // can re-find it instantly without a full sweep.
                    // Remember the full original mapping, not a synthetic
                    // 2 MiB prefix: the existing fast-region retry must not
                    // suddenly reread 2 MiB on each frame after invalidation.
                    const remote_map* original_map = nullptr;
                    for (const auto& original : g_scan_maps) {
                        if (original.begin <= map.begin && map.end <= original.end) {
                            original_map = &original;
                            break;
                        }
                    }
                    if (!original_map)
                        for (const auto& original : g_registry_deferred_maps) {
                            if (original.begin <= map.begin && map.end <= original.end) {
                                original_map = &original;
                                break;
                            }
                        }
                    g_registry_last_region_begin = original_map ? original_map->begin : 0;
                    g_registry_last_region_end   = original_map ? original_map->end : 0;
                    if (g_registry_last_region_begin)
                        g_registry_region_history.remember(
                            g_registry_last_region_begin, g_registry_last_region_end);
                    diag::log("INFO", "NetObject registry found at 0x%llx after %.1f MiB (region 0x%llx-0x%llx)",
                              (unsigned long long)g_registry, double(g_registry_scanned) / 1048576.0,
                              (unsigned long long)(original_map ? original_map->begin : map.begin),
                              (unsigned long long)(original_map ? original_map->end : map.end));
                    return true;
            }
        }
        cursor += bytes; consumed += bytes; g_registry_scanned += bytes;
        if (cursor >= map.end) { ++g_registry_map; g_registry_cursor = 0; }
        else g_registry_cursor = cursor;
    }
    if (g_registry_map >= g_registry_scan_maps.size()) {
        g_registry_map = 0; g_registry_cursor = 0; ++g_registry_cycles;
        g_registry_adaptive_priority.note_unsuccessful_sweep();
        diag::log("WARN", "registry scan cycle %u complete; no valid registry (%.1f MiB read)",
                  g_registry_cycles, double(g_registry_scanned) / 1048576.0);
        if (g_registry_cycles >= 3) {
            g_scan_sweep_backoff_until_ms = diag::now_ms() + 5000;
            diag::log("SCANMODE", "exhausted sweep: backoff=5s before new cycle");
        }
        refresh_scan_maps();
    }
    return false;
}

// Registry scanning remains off the renderer thread. Each pass has a
// strict read allowance, and the worker self-schedules while unresolved.

// The 1.0.145 scanner performs validated read-only registry scans on this service.
// Session invalidation and result publication retain the original ordering.
namespace registry_async {
inline bool scan_once() { return scan_registry(); }
inline constexpr long long kScanWorkerSleepMs = 4;
inline constexpr long long kMetadataWaitSleepMs = 150;
class Service {
    std::mutex mutex_;
    std::condition_variable event_;
    std::thread worker_;
    bool stopping_ = false;
    bool pending_ = false;
    registry_scan_lifecycle::State lifecycle_{};
    std::atomic<uint64_t> generation_{1};
    int pid_ = -1;
    uint64_t lib_ = 0;
    bool (*step_)() = scan_once;
    long long requested_since_ms_ = 0;
    std::atomic<uint64_t> slices_{0};
    std::atomic<long long> last_slice_us_{0};

    void loop() {
        for (;;) {
            std::unique_lock<std::mutex> lock(mutex_);
            event_.wait(lock, [this] { return stopping_ || pending_; });
            if (stopping_) return;
            pending_ = false;
            const uint64_t generation = generation_.load(std::memory_order_acquire);
            const uint64_t memory_epoch = memv2::engine().epoch();
            const int request_pid = pid_;
            const long long since = requested_since_ms_;
            lock.unlock();
            const auto slice_started = std::chrono::steady_clock::now();
            const bool found = step_();
            const auto slice_us = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - slice_started).count();
            last_slice_us_.store(slice_us, std::memory_order_relaxed);
            slices_.fetch_add(1, std::memory_order_relaxed);
            // Serialize result publication with invalidation: a completed old
            // generation must not clear a newer pending ticket or mark it ready.
            lock.lock();
            if (stopping_) return;
            if (found && generation == generation_.load(std::memory_order_acquire) &&
                memory_epoch == memv2::engine().epoch()) {
                const long long elapsed = since
                    ? std::max(0LL, diag::now_ms() - since) : 0;
                pending_ = false;
                requested_since_ms_ = 0;
                // Enter HOLD: a confirmed registry means zero further heap
                // scan slices until an explicit, confirmed invalidation.
                const uint64_t confirmed = g_registry.load(std::memory_order_acquire);
                lifecycle_.acquired(confirmed, diag::now_ms());
                if (step_ == scan_once) {
                    g_registry_scan_running.store(false, std::memory_order_release);
                    // Scan order can span thousands of fragments. Keep the
                    // learned region and address, not the one-shot work plan.
                    g_registry_scan_maps.clear();
                    g_registry_scan_maps.shrink_to_fit();
                    g_registry_map = 0;
                    g_registry_cursor = 0;
                    // Expire any unused high-rate recovery allowance: a new
                    // loss must independently qualify for its own window.
                    g_scan_round_boost_until_ms.store(0, std::memory_order_release);
                }
                lock.unlock();
                if (step_ == scan_once)
                    diag::log("SCANNER", "HOLD registry=0x%llx pid=%d elapsed_ms=%lld scanned_mib=%.1f heap_scan=stopped",
                              (unsigned long long)confirmed, request_pid, elapsed,
                              double(g_registry_scanned) / 1048576.0);
            } else if (!found && step_ == scan_once &&
                       generation == generation_.load(std::memory_order_acquire) &&
                       memory_epoch == memv2::engine().epoch()) {
                // Independent of ESP refresh frequency. Requeue the next
                // bounded slice after a cooperative sleep with no lock held.
                // Metadata and startup stabilization get a slower interval.
                pending_ = true;
                const auto delay = (g_scan_sweep_backoff_until_ms > diag::now_ms() ||
                    !g_registry_scan_running.load(std::memory_order_acquire))
                    ? kMetadataWaitSleepMs : kScanWorkerSleepMs;
                event_.wait_for(lock, std::chrono::milliseconds(delay),
                    [this, generation] {
                        return stopping_ || generation != generation_.load(std::memory_order_acquire);
                    });
            }
        }
    }
public:
    explicit Service(bool (*step)() = scan_once) : step_(step) {}
    Service(const Service&) = delete;
    Service& operator=(const Service&) = delete;
    ~Service() { shutdown(); }
    bool ready() const { return lifecycle_.holding(); }
    registry_scan_lifecycle::Phase phase() const { return lifecycle_.phase(); }
    uint64_t held_registry() const { return lifecycle_.held_registry(); }
    long long held_since_ms() const { return lifecycle_.held_since_ms(); }
    uint64_t slices() const { return slices_.load(std::memory_order_relaxed); }
    double last_slice_ms() const {
        return double(last_slice_us_.load(std::memory_order_relaxed)) / 1000.;
    }
    void invalidate() {
        std::lock_guard<std::mutex> lock(mutex_);
        const bool held = lifecycle_.holding();
        const uint64_t last_address = lifecycle_.held_registry();
        generation_.fetch_add(1, std::memory_order_acq_rel);
        lifecycle_.invalidate();
        requested_since_ms_ = pending_ ? diag::now_ms() : 0;
        if (held && step_ == scan_once)
            diag::log("SCANNER", "RECOVERY confirmed-invalid cached_registry=0x%llx; worker resuming",
                      (unsigned long long)last_address);
    }
    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
            generation_.fetch_add(1, std::memory_order_acq_rel);
            pending_ = false;
        }
        event_.notify_one();
        if (worker_.joinable()) worker_.join();
        lifecycle_.reset();
        stopping_ = false;
        pid_ = -1;
        lib_ = 0;
        requested_since_ms_ = 0;
        slices_.store(0, std::memory_order_relaxed);
        last_slice_us_.store(0, std::memory_order_relaxed);
    }
    // Must be called by the UI before requesting the first snapshot in a
    // new process. Joining the old scanner prevents cross-process reads.
    void bind(int pid, uint64_t lib) {
        if (pid == pid_ && lib == lib_) return;
        shutdown();
        memv2::engine().bind(pid, lib);
        pid_ = pid;
        lib_ = lib;
    }
    void request() {
        if (pid_ <= 0 || lib_ == 0 || ready()) return;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_ || lifecycle_.holding()) return;
            if (!worker_.joinable()) worker_ = std::thread([this] { loop(); });
            if (!requested_since_ms_) requested_since_ms_ = diag::now_ms();
            pending_ = true;
        }
        event_.notify_one();
    }
};
inline Service& service() { static Service instance; return instance; }
}  // namespace registry_async
inline bool registry_async_ready() { return registry_async::service().ready(); }
inline void registry_async_mark_invalid() { registry_async::service().invalidate(); }

// Bounded checkpoint on inferred local-identity changes and every 5 s.
// It does not scan memory if the current registry remains structurally valid.
inline void round_checkpoint(uint32_t local_id, uint64_t local_world, long long now) {
    if (!obj_ptr(local_world)) return;
    const auto event = g_round_epoch.observe(local_id, local_world, g_registry, now);
    if (event == round_recovery::EpochMonitor::Event::None) return;
    const uint64_t klass = class_at(v100::registry_typeinfo);
    const uint64_t store = class_at(v100::store_typeinfo);
    const bool ok = g_registry && klass && store && validate_registry(g_registry, klass, store);
    if (event == round_recovery::EpochMonitor::Event::Transition) {
        g_player_cache.clear(); // transient roster; next refresh supplies current objects
        diag::log("ROUND", "identity change generation=%u local_id=%u world=0x%llx registry_valid=%d",
                  g_round_epoch.generation, local_id, (unsigned long long)local_world, int(ok));
    } else if (!ok) {
        diag::log("ROUND", "checkpoint=%s registry read not confirmed; waiting for consecutive failures",
                  event == round_recovery::EpochMonitor::Event::Bootstrap ? "bootstrap" : "periodic");
    } else {
        static long long checkpoint_log = 0;
        if (diag::every(checkpoint_log, 30000))
            diag::log("ROUND", "checkpoint generation=%u healthy=1", g_round_epoch.generation);
    }
    // A single failed checkpoint may be an unreadable frame. The player
    // snapshot health monitor confirms repeated failures before rediscovery.
}

inline void cache_player(uint64_t object, uint32_t id, long long now) {
    if (!id) id = uint32_t((object >> 4) ^ object);
    // A reconnect/respawn may expose the same object through more than one
    // transient network id. Keep one cache record per actual managed object.
    auto same_object = std::find_if(g_player_cache.begin(), g_player_cache.end(),
        [object](const player_cache_entry& entry) { return entry.object == object; });
    if (same_object != g_player_cache.end()) {
        same_object->id = id;
        same_object->seen_ms = now;
        return;
    }
    auto found = std::find_if(g_player_cache.begin(), g_player_cache.end(),
                              [id](const player_cache_entry& entry) { return entry.id == id; });
    if (found == g_player_cache.end()) g_player_cache.push_back({id, object, now});
    else { found->object = object; found->seen_ms = now; }
}

inline size_t scan_player_heap(uint64_t player_class, uint64_t active_world, long long now,
                               size_t budget = 4 * 1024 * 1024) {
    if (!player_class || !active_world) return 0;
    if (g_scan_maps.empty()) refresh_scan_maps();
    std::vector<uint64_t> words;
    size_t consumed = 0, found = 0;
    while (consumed < budget && g_player_scan_map < g_scan_maps.size()) {
        const auto& map = g_scan_maps[g_player_scan_map];
        uint64_t cursor = g_player_scan_cursor ? g_player_scan_cursor : map.begin;
        size_t bytes = size_t(std::min<uint64_t>(budget - consumed,
            std::min<uint64_t>(map.end - cursor, 1024 * 1024)));
        bytes &= ~size_t(7);
        if (bytes < 16) { ++g_player_scan_map; g_player_scan_cursor = 0; continue; }
        words.resize(bytes / 8);
        if (mem_read(cursor, words.data(), bytes)) {
            registry_word_search::visit(cursor, words.data(), words.size(),
                player_class, nullptr, 0, 0,
                [&](uint64_t object) {
                    if (rpm<uint64_t>(object + v100::player_world) != active_world ||
                        !rpm<uint64_t>(object + v100::player_parts) ||
                        !rpm<uint64_t>(object + v100::player_stats)) return false;
                    const uint8_t team = rpm<uint8_t>(object + v100::player_team);
                    const uint8_t local = rpm<uint8_t>(object + v100::player_local);
                    if ((team != 1 && team != 2) || local > 1) return false;
                    const uint32_t id = rpm<uint32_t>(object + v100::net_object_id);
                    cache_player(object, id, now);
                    ++found;
                    return false;
                });
        }
        cursor += bytes; consumed += bytes; g_player_scan_bytes += bytes;
        if (cursor >= map.end) { ++g_player_scan_map; g_player_scan_cursor = 0; }
        else g_player_scan_cursor = cursor;
    }
    if (g_player_scan_map >= g_scan_maps.size()) {
        g_player_scan_map = 0; g_player_scan_cursor = 0;
        diag::log("SCAN", "player heap cycle complete scanned=%.1f MiB cached=%zu",
                  double(g_player_scan_bytes) / 1048576.0, g_player_cache.size());
    } else if (found) {
        diag::log("SCAN", "player heap step found=%zu cached=%zu range=%zu/%zu",
                  found, g_player_cache.size(), g_player_scan_map, g_scan_maps.size());
    }
    return found;
}

// Enumerating the registry costs two reads per object across up to 4096
// entries. At the overlay's frame rate that alone is millions of syscalls a
// second against the game. The result barely changes between frames, so it is
// refreshed on a fixed cadence and reused in between.
inline std::vector<uint64_t> players_uncached() {
    const long long started = diag::now_ms();
    struct RosterLatency {
        long long since;
        ~RosterLatency() {
            const long long elapsed = diag::now_ms() - since;
            if (elapsed >= 60) {
                static long long last = 0;
                if (diag::every(last, 1500))
                    diag::log("PERF", "roster snapshot slow elapsed_ms=%lld registry_ready=%d",
                              elapsed, int(registry_async_ready()));
            }
        }
    } latency{started};
    std::vector<uint64_t> out;
    if (!registry_async_ready()) {
        registry_async::service().request();
        return out;
    }
    const uint64_t registry_class = class_at(v100::registry_typeinfo);
    const uint64_t store_class = class_at(v100::store_typeinfo);
    if (!g_registry) {
        registry_async_mark_invalid();
        registry_async::service().request();
        return out;
    }
    if (!registry_class || !store_class ||
        !validate_registry(g_registry, registry_class, store_class)) {
        // An isolated failed remote read is not proof that the registry
        // moved. Do not launch another full-heap scan on a single EFAULT.
        if (g_registry_health.failure_sustained(proc::pid, proc::lib, diag::now_ms())) {
            diag::log("ROUNDRECOVER", "registry rejected after %u consecutive invalid snapshots",
                      registry_resilience::Health::kInvalidConfirmations);
            registry_async_mark_invalid();
            registry_async::service().request();
        }
        return out;
    }
    const uint64_t player_class = class_at(v100::player_typeinfo);
    uint64_t store = rpm<uint64_t>(g_registry + v100::registry_store);
    uint64_t list = rpm<uint64_t>(store + v100::store_objects);
    int count = rpm<int>(list + v100::list_count);
    uint64_t array = rpm<uint64_t>(list + v100::list_items);
    if (!player_class || count < 0 || count > 4096 || (count > 0 && !array)) {
        if (g_registry_health.failure_sustained(proc::pid, proc::lib, diag::now_ms())) {
            diag::log("ROUNDRECOVER", "registry list invalid for %u samples class=0x%llx count=%d array=0x%llx",
                      registry_resilience::Health::kInvalidConfirmations,
                      (unsigned long long)player_class, count, (unsigned long long)array);
            g_registry = 0;
            registry_async_mark_invalid();
        }
        return out;
    }
    g_registry_health.success(proc::pid, proc::lib);
    const long long now = diag::now_ms();
    size_t raw_exact = 0;
    uint64_t active_world = 0;
    std::vector<uint64_t> current_objects;
    current_objects.reserve(static_cast<size_t>(std::min(count, 10)));
    // Managed-array entries are contiguous: one remote read instead of
    // up to 4096 separate process_vm_readv requests on each refresh.
    // If a region changes during the read, fall back to individual entries.
    std::vector<uint64_t> slots(static_cast<size_t>(count), 0);
    const bool snapshot_ok = count == 0 ||
        memv2::engine().read(array + v100::array_data, slots.data(),
                              slots.size() * sizeof(uint64_t));
    // An unreadable array must not trigger 4096 synchronous reads on the
    // render thread. The next discovery cadence retries a single batch.
    if (!snapshot_ok) {
        const bool allow_small_fallback = count > 0 && count <= 64;
        static long long last_batch_fail_log = 0;
        if (diag::every(last_batch_fail_log, 3000))
            diag::log("MEMV2", allow_small_fallback
                ? "roster batch failed count=%d, retrying bounded per-slot fallback"
                : "roster batch failed count=%d, skipping costly per-slot fallback", count);
        if (!allow_small_fallback) return out;
        for (int i = 0; i < count; ++i)
            slots[static_cast<size_t>(i)] = rpm<uint64_t>(array + v100::array_data +
                                                          static_cast<uint64_t>(i) * sizeof(uint64_t));
    }
    for (int i = 0; i < count; ++i) {
        const uint64_t object = slots[static_cast<size_t>(i)];
        if (!exact_class(object, player_class)) continue;
        const uint64_t world = rpm<uint64_t>(object + v100::player_world);
        if (!world) continue;
        ++raw_exact;
        current_objects.push_back(object);
        if (!active_world || rpm<uint8_t>(object + v100::player_local)) active_world = world;
        uint32_t id = rpm<uint32_t>(object + v100::net_object_id);
        cache_player(object, id, now);
    }
    // A stale singleton can retain a valid class and list layout while the
    // active round moves to a new one. Recover only after a sustained empty
    // interval; a normal short freeze-time or loading screen is unaffected.
    if (g_round_watchdog.observe_bootstrap(g_registry != 0, raw_exact > 0, now)) {
        request_round_registry_recovery("startup_registry_empty_20s");
        return {};
    }
    if (g_round_watchdog.observe_population(raw_exact > 0, now)) {
        request_round_registry_recovery("players_missing_12s");
        return {};
    }
    // A registry may already exist in the menu (count=0). Only switch to
    // NORMAL after real player objects are verified in the active world.
    if (raw_exact > 0 && active_world) scan_mark_players_seen(now);
    else scan_mark_players_missing(now);
    // The authoritative NetObject registry is complete enough for rendering.
    // Never walk multi-gigabyte anonymous heaps from the UI/render thread: on
    // slower devices that stalls both ESP and menu input for several seconds.
    g_player_cache.erase(std::remove_if(g_player_cache.begin(), g_player_cache.end(),
        [now, player_class, active_world, &current_objects](const player_cache_entry& entry) {
            if (now - entry.seen_ms > 900) return true;
            // Objects already verified above do not need 2-3 more reads.
            if (std::find(current_objects.begin(), current_objects.end(), entry.object)
                != current_objects.end()) return false;
            if (!exact_class(entry.object, player_class)) return true;
            const uint64_t world = rpm<uint64_t>(entry.object + v100::player_world);
            return !world || (active_world && world != active_world);
        }), g_player_cache.end());
    auto append_unique = [&out](uint64_t object) {
        if (object && std::find(out.begin(), out.end(), object) == out.end()) out.push_back(object);
    };
    // Prefer the authoritative registry snapshot. Heap/cache entries only fill
    // holes, and a 5v5 match can never require more than ten live players.
    for (uint64_t object : current_objects) {
        if (out.size() >= 10) break;
        append_unique(object);
    }
    for (const auto& entry : g_player_cache) {
        if (out.size() >= 10) break;
        append_unique(entry.object);
    }
    static long long player_log = 0;
    if (diag::every(player_log, 5000))
        diag::log("INFO", "NetObjects=%d exactNow=%zu cachedPlayers=%zu registry=0x%llx",
                  count, raw_exact, out.size(), (unsigned long long)g_registry);
    return out;
}

// V2 authoritative roster: full registry enumeration executes on a worker.
// It touches NO global game caches or ImGui objects. Only immutable
// process/class addresses cross the boundary. A new request replaces stale
// pending work and results from a previous epoch are never published.
namespace roster_async {
// UI thread adds completed results; the worker never mutates this window.
inline frame_metrics::Counter metrics;
struct Request {
    int pid{-1};
    uint64_t base{}, epoch{}, registry{};
    uint64_t registry_class{}, store_class{}, player_class{};
};
struct Actor { uint64_t object{}, world{}; uint32_t id{}; bool local{}; };
struct Result {
    Request request{};
    bool valid{}, stale{}, unstable{};
    int count{};
    uint64_t active_world{};
    double worker_ms{};
    std::vector<Actor> actors;
};
inline Result sample(const Request& req) {
    const auto start = std::chrono::steady_clock::now();
    Result result;
    result.request = req;
    auto& engine = memv2::engine();
    auto live_session = [&] {
        return req.pid > 0 && req.epoch == engine.epoch() &&
            req.pid == engine.pid() && req.base == engine.base();
    };
    if (!live_session()) {
        result.stale = true;
        return result;
    }
    const registry_snapshot_guard::Layout layout{
        v100::registry_store, v100::store_objects, v100::list_count, v100::list_items,
        v100::array_length, v100::array_data, v100::player_world,
        v100::player_local, v100::net_object_id
    };
    registry_snapshot_guard::Snapshot snapshot;
    const auto status = registry_snapshot_guard::capture(
        [&](uint64_t addr, void* dst, size_t size) { return bool(engine.read(addr, dst, size)); },
        [](uint64_t address) { return obj_ptr(address); },
        req.registry, req.registry_class, req.store_class, req.player_class,
        layout, snapshot);
    result.worker_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
    if (!live_session()) {
        result.stale = true;
        return result;
    }
    result.unstable = status == registry_snapshot_guard::Status::Unstable;
    result.valid = status == registry_snapshot_guard::Status::Valid ||
                   status == registry_snapshot_guard::Status::Empty;
    if (!result.valid) return result;
    result.count = snapshot.count;
    result.active_world = snapshot.active_world;
    // Preserve the established AL roster cap/local-priority contract.
    for (const auto& actor : snapshot.actors)
        roster_priority::append_bounded(result.actors,
            Actor{actor.object, actor.world, actor.id, actor.local}, 16);
    return result;
}
inline memv2::LatestPipeline<Request,Result>& service() {
    static memv2::LatestPipeline<Request,Result> instance(sample);
    return instance;
}
} // namespace roster_async

inline std::vector<uint64_t> players() {
    static bool was_registry_ready = false;
    const bool registry_ready = registry_async_ready();
    // The scanner never mutates this health monitor from its worker thread.
    if (registry_ready && !was_registry_ready) g_registry_health.reset();
    was_registry_ready = registry_ready;
    static std::vector<uint64_t> cached;
    static int last_pid = -1;
    static uint64_t last_lib = 0, last_epoch = 0;
    static long long last_submit = 0, last_success = 0;
    const long long now = diag::now_ms();
    const uint64_t epoch = memv2::engine().epoch();
    if (last_pid != proc::pid || last_lib != proc::lib || last_epoch != epoch) {
        cached.clear();
        last_pid = proc::pid;
        last_lib = proc::lib;
        last_epoch = epoch;
        last_submit = last_success = 0;
        roster_async::metrics.reset();
    }
    if (!registry_ready) {
        registry_async::service().request();
        cached.clear();
        return cached;
    }
    roster_async::Result result;
    if (roster_async::service().poll(result) && !result.stale &&
        result.request.pid == proc::pid && result.request.base == proc::lib &&
        result.request.epoch == memv2::engine().epoch() &&
        result.request.registry == g_registry.load(std::memory_order_acquire)) {
        roster_async::metrics.add(result.worker_ms);
        if (result.unstable) {
            // S-style double-sampling observed a concurrent roster mutation.
            // This is not evidence of a dead registry or a reason to rescan heaps.
            static long long unstable_log_ms = 0;
            if (diag::every(unstable_log_ms, 5000))
                diag::log("ROSTER", "unstable snapshot during spawn/respawn; retrying without heap reset");
        } else if (!result.valid) {
            if (g_registry_health.failure_sustained(proc::pid, proc::lib, now)) {
                registry_async_mark_invalid();
                registry_async::service().request();
                cached.clear();
            }
        } else {
            g_registry_health.success(proc::pid, proc::lib);
            last_success = now;
            cached.clear();
            const bool populated = !result.actors.empty();
            if (g_round_watchdog.observe_bootstrap(g_registry != 0, populated, now) ||
                g_round_watchdog.observe_population(populated, now)) {
                request_round_registry_recovery("async_roster_missing");
                return {};
            }
            if (populated && result.active_world) scan_mark_players_seen(now);
            else scan_mark_players_missing(now);
            // Retain all valid entries for participant bookkeeping, but
            // prefer confirmed local ownership in the bounded draw roster.
            for (const auto& actor : result.actors)
                if (!result.active_world || actor.world == result.active_world)
                    cache_player(actor.object, actor.id, now);
            cached = roster_priority::select_objects(result.actors, result.active_world, 10);
            // Cache entries are UI-owned only; worker never touches them.
            g_player_cache.erase(std::remove_if(g_player_cache.begin(),g_player_cache.end(),
                [now](const player_cache_entry& actor) { return now - actor.seen_ms > 900; }),
                g_player_cache.end());
        }
    }
    // Do not render indefinitely using an old registry snapshot.
    if (!last_success || now - last_success > 450) cached.clear();
    if (!last_submit || now - last_submit >= 100) {
        last_submit = now;
        const uint64_t registry = g_registry.load(std::memory_order_acquire);
        roster_async::Request req{proc::pid, proc::lib, memv2::engine().epoch(), registry,
            class_at(v100::registry_typeinfo), class_at(v100::store_typeinfo),
            class_at(v100::player_typeinfo)};
        if (registry && req.registry_class && req.store_class && req.player_class)
            roster_async::service().submit(req);
    }
    return cached;
}

// Validate the runtime object's actual IL2CPP type. The old literal-based
// string class address is marked unverified in this build and caused every
// nickname to fail the class-equality check.
inline std::string read_managed_string(uint64_t string_object, uint64_t /*unused_string_class*/ = 0,
                                       bool require_class_identity = true) {
    if (!plausible(string_object)) return {};
    if (require_class_identity) {
        const uint64_t klass = rpm<uint64_t>(string_object);
        if (!plausible(klass)) return {};
        std::string class_name, class_ns;
        if (!il2cpp::klass_identity(klass, class_name, class_ns) || class_name != "String") return {};
    }
    const int32_t length = rpm<int32_t>(string_object + 0x10);
    if (length <= 0 || length > 48) return {};
    std::vector<uint16_t> chars(static_cast<size_t>(length), uint16_t{});
    if (!mem_read(string_object + 0x14, chars.data(), chars.size() * sizeof(uint16_t))) return {};
    std::string out;
    for (size_t i = 0; i < chars.size(); ++i) {
        uint32_t ch = chars[i];
        if (ch < 0x20 || ch == 0x7f) return {};
        if (ch >= 0xD800 && ch <= 0xDBFF) {
            if (i+1 >= chars.size() || chars[i+1] < 0xDC00 || chars[i+1] > 0xDFFF) return {};
            ch = 0x10000 + ((ch - 0xD800) << 10) + (chars[++i] - 0xDC00);
        } else if (ch >= 0xDC00 && ch <= 0xDFFF) return {};
        if (ch < 0x80) out.push_back(char(ch));
        else if (ch < 0x800) {
            out.push_back(char(0xC0 | (ch >> 6)));
            out.push_back(char(0x80 | (ch & 0x3F)));
        } else if (ch < 0x10000) {
            out.push_back(char(0xE0 | (ch >> 12)));
            out.push_back(char(0x80 | ((ch >> 6) & 0x3F)));
            out.push_back(char(0x80 | (ch & 0x3F)));
        } else {
            out.push_back(char(0xF0 | (ch >> 18)));
            out.push_back(char(0x80 | ((ch >> 12) & 0x3F)));
            out.push_back(char(0x80 | ((ch >> 6) & 0x3F)));
            out.push_back(char(0x80 | (ch & 0x3F)));
        }
    }
    return out;
}

// The supplied working esp.cpp decodes managed UTF-16 directly instead of
// requiring the IL2CPP String class name (which can fail with alternate klass
// layouts). This relaxed reader is used ONLY on nickname candidates.
inline std::string read_nickname_utf16(uint64_t ref) {
    return read_managed_string(ref, 0, false);
}

inline bool noisy_player_name(const std::string& value) {
    if (nickname_quality::looks_like_internal_token(value)) return true;
    if (value.empty() || value == "Player" || value == "Enemy" ||
        value.rfind("ID ", 0) == 0 ||
        value.find('/') != std::string::npos || value.find('<') != std::string::npos ||
        value.find('>') != std::string::npos || value.find("http") != std::string::npos ||
        value.find(" SDF") != std::string::npos ||
        value.find('"') != std::string::npos) return true;
    bool has_letter_or_digit = false;
    for (unsigned char ch : value)
        if (std::isalnum(ch) || ch >= 0x80) has_letter_or_digit = true;
    if (!has_letter_or_digit) return true;
    bool hex = value.size() >= 16;
    bool repeated = value.size() >= 8;
    for (size_t i = 0; i < value.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(value[i]);
        if (!std::isxdigit(ch)) hex = false;
        if (i && value[i] != value[0]) repeated = false;
    }
    static const char* ui_words[] = {"Normal", "Highlighted", "Pressed", "Selected",
        "Crashlytics", "Diffuse"};
    for (const char* word : ui_words) if (value == word) return true;
    return hex || repeated;
}

// AL 1.0.86: experimental, READ-ONLY in-game profile/cache discovery.
// bfy (match roster): actor byte +0x3C, user reference +0x18,
// loaded UID +0x20 and avatar ID +0x30 (from supplied dump.cs).
// BoltAvatar: image ID +0x10, byte[] +0x18. These types exist in the
// supplied game build; the byte[] is NOT guaranteed to be populated.
// Only reads existing game cache; no private requests, injections or writes.
namespace avatar_live_scan {
    inline constexpr uint64_t kPlayerTypeInfo = 0xCD2DD78;
    inline constexpr uint64_t kAvatarTypeInfo = 0xCD1EB68;
    // BoltMatchPlayer has an explicit Avatar reference at +0x30, but no actor
    // index. Observe it for diagnostics; never guess its actor from a name.
    inline constexpr uint64_t kMatchPlayerTypeInfo = 0xCD1EFE0;
    struct Profile {
        uint64_t ptr = 0;
        std::string account;
        std::string avatar;
        bool ambiguous = false;
    };
    inline std::array<Profile, 65> profiles{};
    inline std::unordered_map<std::string, uint64_t> avatars;
    inline unsigned player_hits = 0, avatar_hits = 0;
    inline avatar_probe_diagnostics::Counters stats{};
    inline uint64_t player_class = 0, avatar_class = 0, match_class = 0;
    inline int bind_pid = -1;
    inline uint64_t bind_lib = 0, bind_world = 0;
    inline long long last_report = 0;

    inline void reset() {
        profiles = {};
        avatars.clear();
        player_hits = avatar_hits = 0;
        stats = {};
        player_class = avatar_class = match_class = 0;
        last_report = 0;
    }
    inline void bind(uint64_t world) {
        if (bind_pid != proc::pid || bind_lib != proc::lib ||
            (world && bind_world && bind_world != world)) {
            reset();
        }
        bind_pid = proc::pid;
        bind_lib = proc::lib;
        if (world) bind_world = world;
    }
    inline std::string id_at(uint64_t pointer) {
        // The relaxed managed UTF-16 reader is bounded to 48 code units.
        // Reject invalid identifiers and non-ASCII bytes, not arbitrary data.
        auto name = read_nickname_utf16(pointer);
        return avatar_live_probe::safe_id(name) ? name : std::string{};
    }
    inline void observe_player(uint64_t ptr, uint64_t klass) {
        if (!klass || !plausible(ptr) || rpm<uint64_t>(ptr) != klass) return;
        // +0x3c is an obfuscated class field, not yet proven to match actor.
        // Diagnose each rejected stage rather than reporting only 'roster=0'.
        const unsigned actor = rpm<uint8_t>(ptr + 0x3c);
        if (actor < 1 || actor > 64) {
            stats.profile(avatar_probe_diagnostics::ProfileResult::InvalidActor); return;
        }
        const auto account = id_at(rpm<uint64_t>(ptr + 0x18));
        if (account.empty()) {
            stats.profile(avatar_probe_diagnostics::ProfileResult::InvalidAccount); return;
        }
        const auto avatar = id_at(rpm<uint64_t>(ptr + 0x30));
        if (avatar.empty()) {
            stats.profile(avatar_probe_diagnostics::ProfileResult::InvalidAvatar); return;
        }
        Profile& previous = profiles[actor];
        if (previous.ambiguous) {
            stats.profile(avatar_probe_diagnostics::ProfileResult::Suppressed); return;
        }
        if (previous.ptr && previous.account != account) {
            // Multiple differing accounts claimed the same actor. The match is
            // ambiguous; do not show an unverified photo for this actor.
            previous = {};
            previous.ambiguous = true;
            stats.profile(avatar_probe_diagnostics::ProfileResult::Conflict);
            return;
        }
        stats.profile(avatar_probe_diagnostics::ProfileResult::Accepted);
        ++player_hits;
        previous = {ptr, account, avatar, false};
    }
    inline void observe_avatar(uint64_t ptr, uint64_t klass) {
        if (!klass || !plausible(ptr) || rpm<uint64_t>(ptr) != klass) return;
        const auto id = id_at(rpm<uint64_t>(ptr + 0x10));
        if (id.empty()) {
            stats.image(avatar_probe_diagnostics::ImageResult::InvalidId); return;
        }
        const uint64_t data = rpm<uint64_t>(ptr + 0x18);
        if (!plausible(data)) {
            stats.image(avatar_probe_diagnostics::ImageResult::MissingData); return;
        }
        const int64_t length = rpm<int64_t>(data + 0x18);
        if (length < 16 || length > 1024 * 1024) {
            stats.image(avatar_probe_diagnostics::ImageResult::InvalidLength); return;
        }
        // Data >16 bytes is not proof of a PNG/JPEG. Read only the first 16
        // bytes before admitting an object to the cache candidate map.
        unsigned char head[16] = {};
        if (!mem_read(data + 0x20, head, sizeof(head))) {
            stats.image(avatar_probe_diagnostics::ImageResult::ReadFailure); return;
        }
        if (avatar_live_probe::inspect(std::vector<unsigned char>(head, head + sizeof(head))) ==
            avatar_live_probe::Format::None) {
            stats.image(avatar_probe_diagnostics::ImageResult::InvalidHeader); return;
        }
        if (avatars.size() >= 512 && !avatars.count(id)) {
            stats.image(avatar_probe_diagnostics::ImageResult::Full); return;
        }
        stats.image(avatar_probe_diagnostics::ImageResult::Accepted);
        avatars[id] = ptr;
        ++avatar_hits;
    }
    inline void observe_match_player(uint64_t ptr, uint64_t klass) {
        if (!klass || !plausible(ptr) || rpm<uint64_t>(ptr) != klass) return;
        ++stats.match_candidates;
        // These fields are explicitly named in BoltMatchPlayer's supplied dump.
        // There is no verified actor key on this type; log aggregate counts only.
        if (!id_at(rpm<uint64_t>(ptr + 0x18)).empty()) ++stats.match_uid;
        const uint64_t avatar = rpm<uint64_t>(ptr + 0x30);
        if (!avatar_class || !plausible(avatar) || rpm<uint64_t>(avatar) != avatar_class) return;
        ++stats.match_avatar_pointer;
        if (!id_at(rpm<uint64_t>(avatar + 0x10)).empty()) ++stats.match_avatar_id;
        // A BoltMatchPlayer's direct reference can reveal a cache image even
        // when the heap sweep has not yet traversed the avatar object's page.
        observe_avatar(avatar, avatar_class);
    }
    inline const Profile* profile(uint32_t net_id) {
        const unsigned actor = net_id >> 24;
        if (actor < 1 || actor > 64) return nullptr;
        const Profile& p = profiles[actor];
        if (!p.ptr || p.ambiguous ||
            !player_class || rpm<uint64_t>(p.ptr) != player_class ||
            rpm<uint8_t>(p.ptr + 0x3c) != actor ||
            id_at(rpm<uint64_t>(p.ptr + 0x18)) != p.account ||
            id_at(rpm<uint64_t>(p.ptr + 0x30)) != p.avatar)
            return nullptr;
        return &p;
    }
    inline std::vector<unsigned char> bytes(const std::string& id) {
        const auto it = avatars.find(id);
        if (it == avatars.end() || !avatar_class) return {};
        const uint64_t obj = it->second;
        if (rpm<uint64_t>(obj) != avatar_class ||
            id_at(rpm<uint64_t>(obj + 0x10)) != id) return {};
        const uint64_t array = rpm<uint64_t>(obj + 0x18);
        if (!plausible(array)) return {};
        const int64_t length = rpm<int64_t>(array + 0x18);
        if (length < 16 || length > 1024 * 1024) return {};
        std::vector<unsigned char> data(static_cast<size_t>(length));
        if (!mem_read(array + 0x20, data.data(), data.size()) ||
            avatar_live_probe::inspect(data) == avatar_live_probe::Format::None) return {};
        return data;
    }
    inline unsigned profiles_ready() {
        unsigned count = 0;
        for (const auto& p : profiles) if (p.ptr && !p.ambiguous) ++count;
        return count;
    }
    inline void report() {
        if (!diag::every(last_report, 15000)) return;
        diag::log("AVATARPROBE", "types bfy=%d match=%d image=%d ready=%u header_images=%zu",
                  player_class != 0, match_class != 0, avatar_class != 0,
                  profiles_ready(), avatars.size());
        diag::log("AVATARPLAYER", "seen=%llu accepted=%llu bad_actor=%llu bad_account=%llu "
                  "bad_avatar=%llu conflict=%llu suppressed=%llu",
                  (unsigned long long)stats.profile_candidates,
                  (unsigned long long)stats.profile_accepted,
                  (unsigned long long)stats.bad_actor,
                  (unsigned long long)stats.bad_account,
                  (unsigned long long)stats.bad_avatar,
                  (unsigned long long)stats.conflicts,
                  (unsigned long long)stats.suppressed);
        diag::log("AVATARMATCH", "seen=%llu uid_valid=%llu avatar_ptr=%llu avatar_id=%llu",
                  (unsigned long long)stats.match_candidates,
                  (unsigned long long)stats.match_uid,
                  (unsigned long long)stats.match_avatar_pointer,
                  (unsigned long long)stats.match_avatar_id);
        diag::log("AVATARIMAGE", "seen=%llu header_ok=%llu bad_id=%llu no_data=%llu "
                  "bad_len=%llu unreadable=%llu bad_header=%llu cap=%llu",
                  (unsigned long long)stats.image_candidates,
                  (unsigned long long)stats.image_accepted,
                  (unsigned long long)stats.bad_id,
                  (unsigned long long)stats.no_data,
                  (unsigned long long)stats.bad_length,
                  (unsigned long long)stats.read_failure,
                  (unsigned long long)stats.bad_header,
                  (unsigned long long)stats.capacity);
    }
} // namespace avatar_live_scan

// AL 1.0.71: bounded, read-only discovery of nickname-bearing objects.
// The dump shows that jjw is referenced by SpectateTeamPlayerInfo::ActorProps
// and that qgo owns two List<SpectateTeamPlayerInfo> fields. Neither type is
// a Unity Component, so inspecting only Player/GameObject components misses it.
namespace nickname_scan {
    inline constexpr uint64_t qgo_typeinfo = 0xCD332C8;
    inline constexpr uint64_t qgo_list_a = 0x78;
    inline constexpr uint64_t qgo_list_b = 0x80;

    using candidate = nickname_source_evidence::Candidate;
    inline nickname_source_evidence::Registry names;
    inline std::mutex names_mutex;
    struct Verified { std::string name; long long observed_ms=0; };
    inline std::unordered_map<int, Verified> verified_names;
    inline std::atomic<uint64_t> reset_generation{0};
    inline std::atomic<uint64_t> last_reset_generation{0};
    inline int verified_cursor = 1;
    inline std::string cached(int actor, long long now) {
        if (actor<1 || actor>64 ||
            reset_generation.load(std::memory_order_acquire)!=last_reset_generation) return {};
        std::lock_guard<std::mutex> lock(names_mutex);
        auto it=verified_names.find(actor);
        if (it==verified_names.end() || now<it->second.observed_ms ||
            now-it->second.observed_ms>12000) return {};
        const candidate* evidence=nickname_source_evidence::resolved(names,actor);
        if (!evidence || evidence->name!=it->second.name) return {};
        return it->second.name;
    }
    inline void request_reset() { reset_generation.fetch_add(1,std::memory_order_release); }
    inline std::vector<remote_map> ranges;
    inline size_t range_index = 0;
    inline uint64_t cursor = 0;
    inline uint32_t session_id = 0;
    inline int pid = -1;
    inline uint64_t lib = 0;
    inline long long last_step = 0;
    inline long long last_report = 0;
    inline long long last_type_report = 0;
    inline uint64_t bytes_checked = 0;
    inline uint32_t props_seen = 0, qgo_seen = 0, decoded = 0;
    inline uint32_t list_valid = 0, read_failures = 0;

    inline void reset(uint32_t local_id, bool names_only=false) {
        {
            std::lock_guard<std::mutex> lock(names_mutex);
            names.clear(); verified_names.clear();
        }
        ranges.clear(); range_index = 0; cursor = 0; verified_cursor = 1;
        if (!names_only) avatar_live_scan::reset();
        bytes_checked = 0;
        props_seen = qgo_seen = decoded = list_valid = read_failures = 0;
        session_id = local_id >> 24; pid = proc::pid; lib = proc::lib;
        last_step = last_report = last_type_report = 0;
    }

    inline void accept_props(uint64_t props, uint64_t expected_klass,
                             bool roster_linked = false) {
        if (!plausible(props) || rpm<uint64_t>(props) != expected_klass) return;
        const uint8_t actor = rpm<uint8_t>(props + nickname_profile::actor_id);
        if (actor == 0 || actor > 64) return;
        const uint64_t refs[] = {
            rpm<uint64_t>(props + nickname_profile::primary_name),
            rpm<uint64_t>(props + nickname_profile::secondary_name)
        };
        for (uint64_t ref : refs) {
            const std::string value = read_nickname_utf16(ref);
            if (value.empty() || noisy_player_name(value)) continue;
            bool accepted=false;
            {
                std::lock_guard<std::mutex> lock(names_mutex);
                accepted = nickname_source_evidence::observe(names, actor, props, value,
                                                             roster_linked);
            }
            if (accepted) {
                ++decoded;
                static long long accepted_log = 0;
                if (diag::every(accepted_log, 5000))
                    diag::log("NAMELOOKUP", "actor=%u source=%s chars=%zu",
                              unsigned(actor), roster_linked ? "spectator-roster" : "heap",
                              value.size());
            }
            return;
        }
    }

    inline void scan_spectate_list(uint64_t list, uint64_t props_class) {
        if (!plausible(list) || !props_class) return;
        auto ptr = [](uint64_t address) { return rpm<uint64_t>(address); };
        auto integer = [](uint64_t address) { return rpm<int32_t>(address); };
        const unsigned found = nickname_roster::inspect(list, ptr, integer,
            [props_class](int /*row_id*/, uint64_t props) {
                accept_props(props, props_class, true);
            });
        if (found) ++list_valid;
    }

    inline std::string for_player(int actor);
    inline void tick(uint32_t current_local_id, bool names_only=false) {
        const auto requested=reset_generation.load(std::memory_order_acquire);
        if (last_reset_generation.load(std::memory_order_acquire)!=requested) {
            reset(current_local_id,names_only);
            last_reset_generation.store(requested,std::memory_order_release);
        }
        if (!current_local_id || proc::pid <= 0 || !proc::lib) return;
        if (pid != proc::pid || lib != proc::lib || session_id != (current_local_id >> 24))
            reset(current_local_id,names_only);
        const long long now = diag::now_ms();
        if (now - last_step < (names_only ? 85 : 40)) return;
        last_step = now;
        const uint64_t props_class = class_at(v100::actor_props_typeinfo);
        const uint64_t qgo_class = class_at(qgo_typeinfo);
        // The UI consumes avatar_live_scan directly. Do not touch its mutable
        // state from the nickname worker (this was previously a data race).
        if (!names_only) {
            avatar_live_scan::bind(0);
            avatar_live_scan::player_class = class_at(avatar_live_scan::kPlayerTypeInfo);
            avatar_live_scan::avatar_class = class_at(avatar_live_scan::kAvatarTypeInfo);
            avatar_live_scan::match_class = class_at(avatar_live_scan::kMatchPlayerTypeInfo);
            avatar_live_scan::report();
        }
        if (!props_class && !qgo_class &&
            (names_only || (!avatar_live_scan::player_class &&
                !avatar_live_scan::avatar_class && !avatar_live_scan::match_class))) return;
        if (now - last_type_report >= 10000) {
            last_type_report = now;
            std::string props_name, props_ns, roster_name, roster_ns;
            if (props_class) il2cpp::klass_identity(props_class, props_name, props_ns);
            if (qgo_class) il2cpp::klass_identity(qgo_class, roster_name, roster_ns);
            diag::log("NAMELOOKUP", "types jjw_ptr=%d jjw_class=%s qgo_ptr=%d qgo_class=%s",
                      props_class != 0, props_name.c_str(),
                      qgo_class != 0, roster_name.c_str());
        }
        if (ranges.empty() && !g_scan_maps.empty()) {
            ranges = g_scan_maps;
            // A likely GC heap is searched before larger allocations.
            // Scan all ranges eventually rather than assuming the owner type.
            cursor = ranges.front().begin;
        }
        if (ranges.empty()) return;
        const long long started = now;
        // A maximum 256 KiB per update and a 3 ms wall-clock budget keeps
        // this work from monopolizing the overlay render/input thread.
        size_t budget = 256 * 1024;
        while (budget >= 8 && range_index < ranges.size()) {
            const auto& region = ranges[range_index];
            if (cursor < region.begin) cursor = region.begin;
            if (cursor + 8 > region.end) {
                ++range_index;
                if (range_index < ranges.size()) cursor = ranges[range_index].begin;
                continue;
            }
            constexpr size_t kChunk = 16 * 1024;
            const size_t bytes = static_cast<size_t>(std::min<uint64_t>(
                std::min<uint64_t>(kChunk, budget), region.end - cursor)) & ~size_t(7);
            if (bytes < 8) break;
            uint64_t data[kChunk / sizeof(uint64_t)]{};
            const bool ok = mem_read(cursor, data, bytes);
            if (ok) {
                for (size_t i = 0; i < bytes / sizeof(uint64_t); ++i) {
                    const uint64_t value = data[i];
                    if (props_class && value == props_class) {
                        ++props_seen;
                        accept_props(cursor + 8 * i, props_class);
                    }
                    if (!names_only && avatar_live_scan::player_class && value == avatar_live_scan::player_class)
                        avatar_live_scan::observe_player(cursor + 8 * i, avatar_live_scan::player_class);
                    if (!names_only && avatar_live_scan::match_class && value == avatar_live_scan::match_class)
                        avatar_live_scan::observe_match_player(cursor + 8 * i, avatar_live_scan::match_class);
                    if (!names_only && avatar_live_scan::avatar_class && value == avatar_live_scan::avatar_class)
                        avatar_live_scan::observe_avatar(cursor + 8 * i, avatar_live_scan::avatar_class);
                    if (qgo_class && value == qgo_class) {
                        ++qgo_seen;
                        const uint64_t obj = cursor + 8 * i;
                        scan_spectate_list(rpm<uint64_t>(obj + qgo_list_a), props_class);
                        scan_spectate_list(rpm<uint64_t>(obj + qgo_list_b), props_class);
                    }
                }
            } else ++read_failures;
            cursor += bytes;
            bytes_checked += bytes;
            budget -= bytes;
            if (diag::now_ms() - started >= 3) break;
        }
        if (range_index >= ranges.size()) {
            // Roster and GC heaps may change each round: retry with an
            // updated map snapshot after the current incremental pass.
            ranges.clear(); range_index = 0; cursor = 0;
        }
        // Confirm one typed actor per worker pass; no remote validation is
        // allowed to block the foreground render thread.
        for (int attempt=0;attempt<64;++attempt) {
            const int actor=verified_cursor;
            verified_cursor=verified_cursor%64+1;
            bool present=false;
            {
                std::lock_guard<std::mutex> lock(names_mutex);
                present=nickname_source_evidence::resolved(names,actor)!=nullptr;
            }
            if (present) { for_player(actor); break; }
        }
        if (now - last_report > 10000) {
            last_report = now;
            diag::log("NAMELOOKUP", "scan_mib=%.1f props=%u qgo=%u lists=%u "
                      "resolved=%zu unreadable=%u ranges=%zu cursor=%zu",
                      double(bytes_checked)/1048576.0, props_seen, qgo_seen,
                      list_valid, [&] { std::lock_guard<std::mutex> guard(names_mutex); return names.size(); }(), read_failures,
                      ranges.size(), range_index);
        }
    }

    inline std::string for_player(int actor) {
        candidate evidence{};
        {
            std::lock_guard<std::mutex> lock(names_mutex);
            const candidate* found=nickname_source_evidence::resolved(names, actor);
            if (!found) { verified_names.erase(actor); return {}; }
            evidence=*found;
        }
        const uint64_t cls=class_at(v100::actor_props_typeinfo);
        bool valid=cls && plausible(evidence.props) &&
            rpm<uint64_t>(evidence.props)==cls &&
            rpm<uint8_t>(evidence.props+nickname_profile::actor_id)==actor;
        if (valid) {
            const auto primary=read_nickname_utf16(
                rpm<uint64_t>(evidence.props+nickname_profile::primary_name));
            const auto secondary=primary==evidence.name ? std::string{} :
                read_nickname_utf16(rpm<uint64_t>(evidence.props+nickname_profile::secondary_name));
            valid=(primary==evidence.name || secondary==evidence.name) &&
                  !noisy_player_name(evidence.name);
        }
        std::lock_guard<std::mutex> lock(names_mutex);
        const auto it=names.find(actor);
        if (it==names.end() || it->second.props!=evidence.props ||
            it->second.name!=evidence.name || it->second.disputed) return {};
        if (!valid) {
            names.erase(it); verified_names.erase(actor); return {};
        }
        verified_names[actor]=Verified{evidence.name, diag::now_ms()};
        return evidence.name;
    }

    // Curtis-style visible-player prioritization, using VISION's typed and
    // independently validated ActorProps. Only one actor is probed per pass.
    // Unknown identity never becomes an invented on-screen label.
    inline void refresh_visible(const std::vector<uint32_t>& net_ids, long long now) {
        static size_t next = 0;
        static long long last = 0;
        static int last_pid = -1;
        static uint64_t last_lib = 0;
        if (last_pid != proc::pid || last_lib != proc::lib) {
            next = 0; last = 0; last_pid = proc::pid; last_lib = proc::lib;
        }
        if (net_ids.empty() || now < last || now - last < 100) return;
        last = now;
        const int actor = nickname_priority::next(net_ids, next, [&](int id) {
            if (!cached(id, now).empty()) return false;
            std::lock_guard<std::mutex> lock(names_mutex);
            return nickname_source_evidence::resolved(names, id) != nullptr;
        });
        if (actor) (void)for_player(actor);
    }
}

// Fast, verified-name lookup for the render thread. Do not traverse remote
// component arrays here: that work caused multi-second render stalls.
inline std::string player_name_fast(uint64_t player, bool* verified_source = nullptr) {
    if (verified_source) *verified_source = false;
    const uint32_t id = rpm<uint32_t>(player + v100::net_object_id);
    const int actor = static_cast<int>(id >> 24);
    if (actor < 1 || actor > 64) return {};
    const std::string verified = nickname_scan::cached(actor, diag::now_ms());
    if (verified.empty() || noisy_player_name(verified)) return {};
    if (verified_source) *verified_source = true;
    return verified;
}

inline std::string player_name(uint64_t player, bool* verified_source = nullptr,
                               bool allow_scan = true) {
    if (verified_source) *verified_source = false;
    // The v1.0.69 fallback never inspected +0x18 on jjw (ActorProps),
    // although dump.cs explicitly marks +0x10 as byte and +0x18/+0x20
    // as managed strings. Use this typed path before guessing field ranges.
    // This is still conditional: no verified jjw for this player => no label.
    const uint32_t net_id = rpm<uint32_t>(player + v100::net_object_id);
    const int owner_actor = static_cast<int>(net_id >> 24);
    if (owner_actor < 1 || owner_actor > 64) return {};
    nickname_reference_guard::claims.bind(proc::pid, proc::lib);
    // The independent roster/props discovery may have located a validated
    // nickname even when the local character has no link to its metadata.
    if (allow_scan) {
        if (const std::string discovered = nickname_scan::for_player(owner_actor);
            !discovered.empty() && !noisy_player_name(discovered)) {
            if (verified_source) *verified_source = true;
            return discovered;
        }
    }

    // 1.0.72: use the supplied ESP's player component name route before the
    // older guesswork. The source's direct owner path is accepted only for
    // the current actor; its generic path requires a unique candidate.
    // Progressively visit all component windows when the name was not found.
    // The actor index is stable across round-local NetObject ID changes; a
    // different process, library or actor resets the cursor.
    struct SourceCursor {
        int actor = 0;
        uint32_t net = 0;
        uint64_t pass = 0;
        uint64_t string_ref = 0;
        std::string pending;
        unsigned same_reads = 0;
        bool actor_matched = false;
        bool direct_owner_link = false;
    };
    static std::unordered_map<uint64_t, SourceCursor> source_cursors;
    static int source_pid = -1;
    static uint64_t source_lib = 0;
    if (source_pid != proc::pid || source_lib != proc::lib) {
        source_cursors.clear();
        source_pid = proc::pid;
        source_lib = proc::lib;
    }
    if (source_cursors.size() > 64) source_cursors.clear();
    SourceCursor& source_cursor = source_cursors[player];
    if (source_cursor.actor != owner_actor || source_cursor.net != net_id) {
        source_cursor = SourceCursor{};
        source_cursor.actor = owner_actor;
        source_cursor.net = net_id;
    }
    // The older rotating search almost never returned the same string twice.
    // Check a previously discovered String directly (same net object and
    // reference), then feed that stable observation into the nickname cache.
    if (source_cursor.string_ref) {
        const std::string live = read_nickname_utf16(source_cursor.string_ref);
        if (!live.empty() && live == source_cursor.pending && !noisy_player_name(live) &&
            nickname_reference_guard::claims.claim(source_cursor.string_ref, owner_actor)) {
            if (source_cursor.same_reads < 4) ++source_cursor.same_reads;
            if (source_cursor.same_reads >= 2) {
                // The sample ESP retrieves the nickname through a component's
                // +0x40 owner link. If the owner uses a non-network actor ID,
                // accept it only after three matching reads of the same string
                // reference, with exclusive ownership of that reference.
                // Free-floating strings in arbitrary fields are never promoted.
                const bool trusted_source = nickname_link_policy::trusted(
                    source_cursor.actor_matched, source_cursor.direct_owner_link,
                    source_cursor.same_reads);
                if (verified_source) *verified_source = trusted_source;
                static long long source_confirmed_log = 0;
                if (diag::every(source_confirmed_log, 10000))
                    diag::log("NAMELOOKUP", "source_port=confirmed actor=%d chars=%zu linked=%d verified=%d",
                              owner_actor, live.size(), source_cursor.direct_owner_link ? 1 : 0,
                              trusted_source ? 1 : 0);
                return live;
            }
        } else {
            source_cursor.string_ref = 0;
            source_cursor.pending.clear();
            source_cursor.same_reads = 0;
            source_cursor.actor_matched = false;
            source_cursor.direct_owner_link = false;
        }
    }
    const auto source_name = nickname_component_port::find(
        player, owner_actor,
        [](uint64_t address) { return rpm<uint64_t>(address); },
        [](uint64_t address) { return rpm<int32_t>(address); },
        [](uint64_t ref) { return read_nickname_utf16(ref); },
        [](uint64_t address) { return plausible(address); },
        [](const std::string& name) { return !noisy_player_name(name); },
        source_cursor.pass++);
    if (!source_name.name.empty() && source_name.string_ref &&
        !nickname_reference_guard::claims.claim(source_name.string_ref, owner_actor)) {
        static long long name_conflict_log = 0;
        if (diag::every(name_conflict_log, 5000))
            diag::log("NAMEGUARD", "rejected shared string ref actor=%d claimed_by=%u",
                owner_actor, nickname_reference_guard::claims.owner(source_name.string_ref));
        source_cursor.string_ref = 0;
        source_cursor.pending.clear();
        source_cursor.same_reads = 0;
        return {};
    }
    if (!source_name.name.empty() && source_name.string_ref) {
        // A lone candidate from a 120-field window is only provisional.
        // Remember its original String and confirm it on the next read.
        source_cursor.string_ref = source_name.string_ref;
        source_cursor.pending = source_name.name;
        source_cursor.actor_matched = source_name.actor_matched;
        source_cursor.direct_owner_link = source_name.direct;
        source_cursor.same_reads = 1;
        static long long source_candidate_log = 0;
        if (diag::every(source_candidate_log, 8000))
            diag::log("NAMELOOKUP", "source_port=candidate actor=%d chars=%zu linked=%d matched=%d ref=0x%llx",
                owner_actor, source_name.name.size(), source_name.direct ? 1 : 0,
                source_name.actor_matched ? 1 : 0,
                (unsigned long long)source_name.string_ref);
        return {};
    }
    if (!source_name.name.empty()) {
        // A direct player->owner path checks the actor id. Generic candidates
        // can be stable but are not identity-proof: keep two-hit confirmation.
        if (verified_source && source_name.actor_matched) *verified_source = true;
        static long long source_success_log = 0;
        if (diag::every(source_success_log, 10000))
            diag::log("NAMELOOKUP", "source_port=success actor=%d via=%s arrays=%u components=%u/%u window=%u",
                      owner_actor, source_name.actor_matched ? "actor-linked" :
                      (source_name.direct ? "component-owner" : "unique-component"),
                      source_name.arrays, source_name.components,
                      source_name.total_components, source_name.window_start);
        return source_name.name;
    }
    static long long source_fail_log = 0;
    if (diag::every(source_fail_log, 10000))
        diag::log("NAMELOOKUP", "source_port=unresolved actor=%d arrays=%u components=%u/%u window=%u owner_links=%u strings=%u candidates=%u",
                  owner_actor, source_name.arrays, source_name.components,
                  source_name.total_components, source_name.window_start,
                  source_name.owner_links, source_name.strings, source_name.candidates);

    // The old generic fallback can perform thousands of individual remote
    // reads. Run it every fourth miss; the direct, source-linked lookup above
    // stays available on every probe. Less synchronous load on rendering.
    if ((source_cursor.pass % 4) != 1) return {};
    const uint64_t props_class = class_at(v100::actor_props_typeinfo);
    unsigned props_class_matches = 0, props_owner_matches = 0;
    unsigned props_valid_names = 0;
    std::vector<uint64_t> visited_props;
    std::vector<std::string> typed_candidates;

    // Only follow links originating at the verified player or a component
    // that independently confirms this actor id. No global string scan.
    auto try_props = [&](uint64_t candidate) {
        if (!props_class || !plausible(candidate)) return;
        if (rpm<uint64_t>(candidate) != props_class) return;
        if (std::find(visited_props.begin(), visited_props.end(), candidate) != visited_props.end()) return;
        if (visited_props.size() >= 8) return;
        visited_props.push_back(candidate);
        ++props_class_matches;
        if (rpm<uint8_t>(candidate + nickname_profile::actor_id) != owner_actor) return;
        ++props_owner_matches;
        auto read_ptr = [](uint64_t address) { return rpm<uint64_t>(address); };
        auto read_actor = [](uint64_t address) { return rpm<uint8_t>(address); };
        auto read_string = [](uint64_t string_ptr) {
            const std::string value = read_nickname_utf16(string_ptr);
            return noisy_player_name(value) ? std::string{} : value;
        };
        const std::string name = nickname_profile::read_props_name(
            candidate, props_class, static_cast<uint8_t>(owner_actor),
            read_ptr, read_actor, read_string);
        if (name.empty()) return;
        ++props_valid_names;
        if (std::find(typed_candidates.begin(), typed_candidates.end(), name) == typed_candidates.end())
            typed_candidates.push_back(name);
    };
    auto probe_props_fields = [&](uint64_t parent, uint64_t begin, uint64_t end) {
        if (!plausible(parent)) return;
        try_props(parent);
        for (uint64_t off = begin; off <= end; off += 8) {
            const uint64_t ref = rpm<uint64_t>(parent + off);
            if (plausible(ref)) try_props(ref);
        }
    };

    // Direct actor fields first, before traversing its Unity components.
    probe_props_fields(player, 0x20, 0xA0);
    if (typed_candidates.size() == 1) {
        if (verified_source) *verified_source = true;
        return typed_candidates.front();
    }

    const uint64_t go_container = rpm<uint64_t>(player + 0x20);
    if (!plausible(go_container)) {
        static long long no_container_log = 0;
        if (diag::every(no_container_log, 10000))
            diag::log("NAMELOOKUP", "container unavailable; actor props klass=%d matches=%u",
                      props_class != 0, props_class_matches);
        return {};
    }
    unsigned arrays_checked = 0, components_checked = 0, owners_matched = 0;
    unsigned string_fields = 0, valid_strings = 0;
    std::vector<std::string> fallback_candidates;
    std::vector<uint64_t> inspected_actors, inspected_components;
    const uint64_t relation_offsets[] = {0x40, 0x30, 0x38, 0x48, 0x50, 0x58, 0x60};
    for (uint64_t field = 0x10; field <= 0x38; field += 8) {
        const uint64_t array = rpm<uint64_t>(go_container + field);
        if (!plausible(array)) continue;
        const uint64_t count = rpm<uint64_t>(array + v100::array_length);
        if (count == 0 || count > 128) continue;
        ++arrays_checked;
        const uint64_t inspect = std::min<uint64_t>(count, 32);
        for (uint64_t i = 0; i < inspect; ++i) {
            const uint64_t component = rpm<uint64_t>(array + v100::array_data + i * 8);
            if (!plausible(component)) continue;
            ++components_checked;
            for (uint64_t off : relation_offsets) {
                const uint64_t actor_obj = rpm<uint64_t>(component + off);
                if (!plausible(actor_obj)) continue;
                if (rpm<int>(actor_obj + 0x18) != owner_actor) continue;
                ++owners_matched;
                // The parent component has been associated with this player;
                // inspect its reference fields only a few times (bounded).
                if (std::find(inspected_components.begin(), inspected_components.end(), component) == inspected_components.end() &&
                    inspected_components.size() < 6) {
                    inspected_components.push_back(component);
                    probe_props_fields(component, 0x10, 0x80);
                }
                if (std::find(inspected_actors.begin(), inspected_actors.end(), actor_obj) != inspected_actors.end())
                    continue;
                if (inspected_actors.size() >= 8) continue;
                inspected_actors.push_back(actor_obj);
                probe_props_fields(actor_obj, 0x10, 0xA0);
                // Old generic fallback is maintained only for owner-matched
                // objects; it never supplies an invented ID or placeholder.
                for (uint64_t str_off = 0x20; str_off <= 0x60; str_off += 8) {
                    const uint64_t name_ref = rpm<uint64_t>(actor_obj + str_off);
                    if (!plausible(name_ref)) continue;
                    ++string_fields;
                    std::string name = read_nickname_utf16(name_ref);
                    if (name.empty() || noisy_player_name(name)) continue;
                    ++valid_strings;
                    if (std::find(fallback_candidates.begin(), fallback_candidates.end(), name) == fallback_candidates.end())
                        fallback_candidates.push_back(std::move(name));
                }
            }
        }
    }
    // A typed, actor-id-verified name outranks the old guessed-field path.
    if (typed_candidates.size() == 1) return typed_candidates.front();
    if (typed_candidates.empty() && fallback_candidates.size() == 1) return fallback_candidates.front();
    static long long missing_name_log = 0;
    if (diag::every(missing_name_log, 10000))
        diag::log("NAMELOOKUP", "unresolved actor=%d props_class=%d props_objects=%u props_owner=%u "
                  "props_strings=%u props_candidates=%zu arrays=%u components=%u owners=%u actor_objects=%zu "
                  "string_fields=%u valid_strings=%u fallback_candidates=%zu",
                  owner_actor, props_class != 0, props_class_matches, props_owner_matches,
                  props_valid_names, typed_candidates.size(), arrays_checked, components_checked,
                  owners_matched, inspected_actors.size(), string_fields, valid_strings,
                  fallback_candidates.size());
    return {};
}

inline bool finite_matrix(const matrix& m) {
    const float* p = reinterpret_cast<const float*>(&m);
    float sum = 0.f;
    for (int i = 0; i < 16; ++i) { if (!std::isfinite(p[i]) || std::fabs(p[i]) > 1000000.f) return false; sum += std::fabs(p[i]); }
    return sum > .01f;
}

inline bool valid_native_vtable(uint64_t vtable) {
    if (vtable < proc::lib + v100::data_relro_begin || vtable >= proc::lib + v100::data_end) return false;
    auto cached = std::find_if(g_vtable_checks.begin(), g_vtable_checks.end(),
        [vtable](const vtable_check& entry) { return entry.address == vtable; });
    if (cached != g_vtable_checks.end()) return cached->valid;
    const uint64_t active_method = rpm<uint64_t>(vtable + 0xD0);
    const bool valid = active_method >= proc::lib + v100::text_begin &&
                       active_method < proc::lib + v100::text_end;
    g_vtable_checks.push_back({vtable, valid});
    return valid;
}

inline bool validate_camera(uint64_t camera, matrix& view, matrix& projection, bool strict_vtable = false) {
    uint64_t vtable = rpm<uint64_t>(camera);
    uint64_t game_object = rpm<uint64_t>(camera + 0x20);
    if (vtable < proc::lib + v100::data_relro_begin || vtable >= proc::lib + v100::data_end ||
        !plausible(game_object) || (strict_vtable && !valid_native_vtable(vtable))) return false;
    if (!mem_read(camera + v100::camera_view, &view, sizeof(view)) || !mem_read(camera + v100::camera_projection, &projection, sizeof(projection))) return false;
    const float* v = reinterpret_cast<const float*>(&view);
    const float* p = reinterpret_cast<const float*>(&projection);
    return finite_matrix(view) && finite_matrix(projection) && std::fabs(v[3]) < .001f && std::fabs(v[7]) < .001f &&
           std::fabs(v[11]) < .001f && std::fabs(v[15] - 1.f) < .01f && std::fabs(p[0]) > .001f && std::fabs(p[5]) > .001f;
}

inline int64_t sign_extend(uint64_t value, unsigned bits) {
    const uint64_t sign = 1ULL << (bits - 1);
    return int64_t((value ^ sign) - sign);
}

inline bool matrix_window_sane(const float* m, bool want_view) {
    for (int i = 0; i < 16; ++i)
        if (!std::isfinite(m[i]) || std::fabs(m[i]) > 1000000.f) return false;
    if (want_view) {
        // View last row ~= (0,0,0,1).
        return std::fabs(m[12]) < 1000.f && std::fabs(m[3]) < .001f &&
               std::fabs(m[7]) < .001f && std::fabs(m[11]) < .001f &&
               std::fabs(m[15] - 1.f) < .01f;
    }
    // Projection: perspective markers + sane focal lengths.
    const bool persp = std::fabs(m[11]) > .5f && std::fabs(m[15]) < .1f;
    if (!persp) return false;
    if (std::fabs(m[0]) < .05f || std::fabs(m[0]) > 20.f) return false;
    if (std::fabs(m[5]) < .05f || std::fabs(m[5]) > 20.f) return false;
    return true;
}

// Generic pattern scan: find (view,proj) matrix pair inside a native object
// by float patterns. No hardcoded offsets.
inline bool detect_pair(uint64_t obj, matrix& view, matrix& projection,
                        int& view_off, int& proj_off, const char* tag) {
    uint8_t buf[0x180]{};
    if (!mem_read(obj, buf, sizeof(buf))) return false;
    auto at = [&](int off) -> const float* {
        return reinterpret_cast<const float*>(buf + off);
    };
    for (int vo = 0x40; vo <= 0x120; vo += 0x10) {
        if (!matrix_window_sane(at(vo), true)) continue;
        for (int po = 0x40; po <= 0x120; po += 0x10) {
            if (po == vo) continue;
            if (!matrix_window_sane(at(po), false)) continue;
            view_off = vo; proj_off = po;
            std::memcpy(&view, at(vo), sizeof(view));
            std::memcpy(&projection, at(po), sizeof(projection));
            const float* p = at(po);
            diag::log("CAMERA", "%s pair obj=0x%llx view=+0x%x proj=+0x%x fov=%.1f proj=(%.3f %.3f)",
                      tag, (unsigned long long)obj, vo, po,
                      2.f * std::atan(1.f / p[5]) * 57.29578f, p[0], p[5]);
            return true;
        }
    }
    return false;
}

inline void remember_camera(uint64_t address, const matrix& view, const matrix& projection,
                            int view_off = -1, int proj_off = -1);

inline bool writable_scan_address(uint64_t address) {
    return std::any_of(g_scan_maps.begin(), g_scan_maps.end(),
        [address](const remote_map& map) { return address >= map.begin && address < map.end; });
}

inline void probe_camera_pointer(uint64_t pointer) {
    if (!plausible(pointer) || !writable_scan_address(pointer)) return;
    matrix view{}, projection{};
    int vo = -1, po = -1;
    if (detect_pair(pointer, view, projection, vo, po, "probe")) {
        remember_camera(pointer, view, projection, vo, po);
        return;
    }
    // Camera::GetMain may reference a manager, vector, handle, or singleton
    // rather than the Camera directly. Walk only small, bounded pointer tables.
    uint64_t children[65]{};
    if (!mem_read(pointer, children, sizeof(children))) return;
    for (size_t index = 0; index < 65; ++index) {
        const uint64_t child = children[index];
        if (!plausible(child)) continue;
        if (detect_pair(child, view, projection, vo, po, "probe-child")) {
            remember_camera(child, view, projection, vo, po);
            continue;
        }
        uint64_t grandchildren[17]{};
        if (!mem_read(child, grandchildren, sizeof(grandchildren))) continue;
        for (uint64_t grandchild : grandchildren) {
            if (!plausible(grandchild)) continue;
            if (detect_pair(grandchild, view, projection, vo, po, "probe-grand")) {
                remember_camera(grandchild, view, projection, vo, po);
            }
        }
    }
}

inline bool is_scoping(uint64_t local_player) noexcept {
    // PlayerController+0x80 -> AimController, which has scoping state
    const uint64_t container = rpm<uint64_t>(local_player + 0x20);
    if (!plausible(container)) return false;
    for (uint64_t field = 0x10; field <= 0x38; field += 8) {
        const uint64_t array = rpm<uint64_t>(container + field);
        const uint64_t count = rpm<uint64_t>(array + v100::array_length);
        if (!plausible(array) || count > 64) continue;
        for (uint64_t i = 0; i < count; ++i) {
            const uint64_t comp = rpm<uint64_t>(array + v100::array_data + i * 8);
            if (!plausible(comp)) continue;
            const uint64_t klass = rpm<uint64_t>(comp);
            // AimController class (from dump: typeinfo at v100::ios_typeinfo related, or direct)
            // AimController is at PlayerController+0x80
            const uint64_t aim_ctrl = rpm<uint64_t>(comp + 0x80);
            if (!plausible(aim_ctrl)) continue;
            // AimController has scoping state - check for typical boolean at known offsets
            // In dump, AimController has various fields. Check for active scope.
            // Simpler: check if weapon has scope active via AimController fields
            // At +0x58/+0x5C sensitivity, +0x68 FPSP_go, +0x70 spineDirector
            // We'll check if aim state is active by checking if camera FOV is narrow
            // Alternative: check PlayerFPSCamera state
        }
    }
    // Fallback: no direct detection, return false
    return false;
}

inline void discover_camera_get_main() {
    uint64_t start = proc::lib + v100::native_camera_get_main;
    // Resolve small ELF/Unity tail-call veneers before decoding global loads.
    for (int hop = 0; hop < 4; ++hop) {
        const uint32_t first = rpm<uint32_t>(start);
        if ((first & 0x7C000000U) != 0x14000000U) break;
        const int64_t displacement = sign_extend(first & 0x03FFFFFFU, 26) * 4;
        const uint64_t target = start + uint64_t(displacement);
        if (target < proc::lib + v100::text_begin || target >= proc::lib + v100::text_end) break;
        start = target;
    }
    uint32_t code[64]{};
    if (!mem_read(start, code, sizeof(code))) return;
    uint64_t registers[32]{};
    bool known[32]{};
    for (size_t i = 0; i < 64; ++i) {
        const uint32_t insn = code[i];
        const uint64_t pc = start + i * 4;
        if ((insn & 0x9F000000U) == 0x90000000U) { // ADRP
            const unsigned rd = insn & 31U;
            const uint64_t imm21 = (uint64_t((insn >> 5) & 0x7FFFFU) << 2) |
                                   uint64_t((insn >> 29) & 3U);
            registers[rd] = (pc & ~0xFFFULL) + uint64_t(sign_extend(imm21, 21) * 4096LL);
            known[rd] = true;
        } else if ((insn & 0xFF000000U) == 0x91000000U) { // ADD Xd, Xn, #imm
            const unsigned rd = insn & 31U, rn = (insn >> 5) & 31U;
            if (known[rn]) {
                uint64_t imm = (insn >> 10) & 0xFFFU;
                if ((insn >> 22) & 1U) imm <<= 12;
                registers[rd] = registers[rn] + imm;
                known[rd] = true;
            }
        } else if ((insn & 0xFFC00000U) == 0xF9400000U) { // LDR Xt, [Xn,#imm]
            const unsigned rt = insn & 31U, rn = (insn >> 5) & 31U;
            if (known[rn]) {
                const uint64_t slot = registers[rn] + uint64_t((insn >> 10) & 0xFFFU) * 8;
                const uint64_t value = rpm<uint64_t>(slot);
                registers[rt] = value;
                known[rt] = plausible(value);
                probe_camera_pointer(value);
                if (!g_get_main_dumped)
                    diag::log("CAMERA", "GetMain global slot=0x%llx value=0x%llx insn=%08x",
                              (unsigned long long)slot, (unsigned long long)value, insn);
            }
        }
    }
    if (!g_get_main_dumped) {
        diag::log("CAMERA", "GetMain RVA=0x%llx words=%08x %08x %08x %08x %08x %08x %08x %08x",
                  (unsigned long long)v100::native_camera_get_main,
                  code[0], code[1], code[2], code[3], code[4], code[5], code[6], code[7]);
        g_get_main_dumped = true;
    }
}

inline uint64_t find_player_component(uint64_t player, uint64_t component_class) {
    if (!obj_ptr(player) || !obj_ptr(component_class)) return 0;
    const uint64_t container = rpm<uint64_t>(player + 0x20);
    if (!plausible(container)) return 0;
    const component_array_lookup::Layout layout{
        0x10, 0x38, v100::array_length, v100::array_data};
    return component_array_lookup::find(container, layout,
        [](uint64_t address, void* data, size_t size) {
            return mem_read(address, data, size);
        },
        [](uint64_t address) { return obj_ptr(address); },
        [component_class](uint64_t component) {
            return exact_class(component, component_class);
        });
}

inline void discover_camera_from_local_player(uint64_t local_player) {
    const uint64_t camera_class = class_at(v100::camera_typeinfo);
    const uint64_t ios_class = class_at(v100::aim_component_typeinfo);
    const uint64_t ios = find_player_component(local_player, ios_class);
    uint64_t managed_transform_a = ios ? rpm<uint64_t>(ios + aim_dump110::kAimPivotFirst) : 0;
    uint64_t managed_transform_b = ios ? rpm<uint64_t>(ios + aim_dump110::kAimPivotSecond) : 0;
    uint64_t native_transform_a = managed_transform_a ? rpm<uint64_t>(managed_transform_a + v100::unity_cached_ptr) : 0;
    uint64_t native_transform_b = managed_transform_b ? rpm<uint64_t>(managed_transform_b + v100::unity_cached_ptr) : 0;
    uint64_t game_object_a = native_transform_a ? rpm<uint64_t>(native_transform_a + 0x20) : 0;
    uint64_t game_object_b = native_transform_b ? rpm<uint64_t>(native_transform_b + 0x20) : 0;
    probe_camera_pointer(game_object_a);
    if (game_object_b != game_object_a) probe_camera_pointer(game_object_b);
    // Some Unity native layouts keep the component array one pointer away from
    // the GameObject. The bounded graph walker handles both representations.
    if (native_transform_a) probe_camera_pointer(native_transform_a);
    if (native_transform_b && native_transform_b != native_transform_a) probe_camera_pointer(native_transform_b);
    static long long targeted_log = 0;
    if (diag::every(targeted_log, 5000))
        diag::log("CAMERA", "targeted TypeInfo camera=0x%llx yjp=0x%llx controller=0x%llx transforms=(0x%llx,0x%llx) gameObjects=(0x%llx,0x%llx) candidates=%zu",
                  (unsigned long long)camera_class, (unsigned long long)ios_class,
                  (unsigned long long)ios, (unsigned long long)native_transform_a,
                  (unsigned long long)native_transform_b, (unsigned long long)game_object_a,
                  (unsigned long long)game_object_b, g_camera_candidates.size());
}

inline void remember_camera(uint64_t address, const matrix& view, const matrix& projection,
                            int view_off, int proj_off) {
    auto found = std::find_if(g_camera_candidates.begin(), g_camera_candidates.end(),
        [address](const camera_candidate& candidate) { return candidate.address == address; });
    if (found == g_camera_candidates.end()) {
        g_camera_candidates.push_back({address, view, projection, view_off, proj_off});
        diag::log("CAMERA", "candidate found address=0x%llx total=%zu",
                  (unsigned long long)address, g_camera_candidates.size());
    } else {
        found->view = view;
        found->projection = projection;
        found->view_off = view_off;
        found->proj_off = proj_off;
    }
}

// ---------------------------------------------------------------------------
// Native Camera located by signature
// ---------------------------------------------------------------------------
// The GetMain disassembly path yields nothing on this build (candidates=0),
// so the view had to be rebuilt from the local controller's transforms. That
// reconstruction cannot follow the recoil kick, because the kick is applied to
// the rendered camera and not to the aim input it was derived from.
//
// The fingerprint below comes from a known-good internal build that reads the
// camera cache directly and does not detach. It identifies the same native
// Camera object without calling anything:
//   *cam              -> vtable, inside .data.rel.ro
//   *(vtable + 0xD0)  -> a method, inside .text
//   *(cam + 0x20)     -> GameObject, a plausible pointer
//   cam + 0x70        -> worldToCamera (64B) then projection (64B)
//   worldToCamera last row == (0,0,0,1); projection [0] and [5] non-zero
inline bool camera_matrix_sane(const float* m) {
    float magnitude = 0.f;
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i]) || std::fabs(m[i]) > 1000000.f) return false;
        magnitude += std::fabs(m[i]);
    }
    return magnitude > 0.01f;
}

// Pure arithmetic on bytes already read: no syscall, so it can be applied to
// every candidate word in a scanned chunk.
inline bool camera_cache_sane(const float* view, const float* projection) {
    if (!camera_matrix_sane(view) || !camera_matrix_sane(projection)) return false;
    if (std::fabs(view[3]) > 0.001f || std::fabs(view[7]) > 0.001f ||
        std::fabs(view[11]) > 0.001f || std::fabs(view[15] - 1.0f) > 0.01f) return false;
    return std::fabs(projection[0]) >= 0.001f && std::fabs(projection[5]) >= 0.001f;
}

// Confirms a candidate with the reads the in-chunk test could not do.
inline bool native_camera_header_ok(uint64_t camera) {
    if (!plausible(camera)) return false;
    const uint64_t vtable = rpm<uint64_t>(camera);
    if (vtable < proc::lib + v100::data_relro_begin || vtable >= proc::lib + v100::data_end)
        return false;
    const uint64_t method = rpm<uint64_t>(vtable + 0xD0);
    if (method < proc::lib + v100::text_begin || method >= proc::lib + v100::text_end)
        return false;
    return plausible(rpm<uint64_t>(camera + 0x20));
}

// Unity keeps several cameras alive at once - gameplay, view model, UI - and
// they all match the fingerprint. Taking the first one found in memory order
// picked a camera 25 m from the player. Every match is collected and the
// existing scoring, which rewards proximity to the local player and bodies
// landing on screen, chooses between them.
inline std::vector<uint64_t> g_native_cameras;
inline uint64_t g_native_camera = 0;        // the one currently projecting
inline unsigned g_camera_scan_cycles = 0;

// Re-checks the cached camera and copies its matrices in one read, the way the
// reference does: vtable and GameObject are compared again afterwards, so a
// freed or recycled object cannot be mistaken for a live one.
inline bool native_camera_read(uint64_t camera, matrix& view, matrix& projection) {
    if (!native_camera_header_ok(camera)) return false;
    const uint64_t vtable = rpm<uint64_t>(camera);
    const uint64_t game_object = rpm<uint64_t>(camera + 0x20);
    struct { matrix view, projection; } cache{};
    static_assert(sizeof(cache) == 0x80, "camera matrix cache must be 128 bytes");
    if (!mem_read(camera + v100::camera_view, &cache, sizeof(cache))) return false;
    if (rpm<uint64_t>(camera) != vtable || rpm<uint64_t>(camera + 0x20) != game_object)
        return false;                     // changed while being copied
    if (!camera_cache_sane(reinterpret_cast<const float*>(&cache.view),
                           reinterpret_cast<const float*>(&cache.projection))) return false;
    view = cache.view;
    projection = cache.projection;
    return true;
}

// Sweeps the same writable maps the registry search uses, on the same token
// bucket, so it cannot add pressure on the game.
inline bool scan_native_camera() {
    // Drop any cached camera that no longer validates.
    for (size_t i = 0; i < g_native_cameras.size(); ) {
        matrix v{}, p{};
        if (native_camera_read(g_native_cameras[i], v, p)) { ++i; continue; }
        diag::log("CAMERA", "native camera 0x%llx went stale",
                  (unsigned long long)g_native_cameras[i]);
        g_native_cameras.erase(g_native_cameras.begin() + long(i));
    }
    if (g_scan_maps.empty()) refresh_scan_maps();

    // Camera scan has its own token bucket so the registry sweep cannot starve
    // it.  When no camera is known yet the budget is larger (8 MiB/tick) so the
    // first full sweep completes in ~3-4 s instead of ~13+ s.
    static size_t cam_tokens = kCameraScanBurst;
    static long long cam_tokens_ms = 0;
    {
        const long long now = diag::now_ms();
        if (!cam_tokens_ms) cam_tokens_ms = now;
        const long long elapsed = now - cam_tokens_ms;
        const size_t rate  = kScanRateNormal;
        const size_t burst = kCameraScanBurst;
        if (elapsed > 0) {
            cam_tokens_ms = now;
            const size_t refill = size_t((double(rate) * double(elapsed)) / 1000.0);
            cam_tokens = std::min(burst, cam_tokens + refill);
        }
    }
    const size_t want = g_native_cameras.empty() ? 8 * 1024 * 1024 : 2 * 1024 * 1024;
    size_t budget = std::min(want, cam_tokens);
    cam_tokens -= budget;
    if (budget < 0x1000) return !g_native_cameras.empty();

    const uint64_t relro_begin = proc::lib + v100::data_relro_begin;
    const uint64_t relro_end = proc::lib + v100::data_end;

    std::vector<uint64_t> words;
    size_t consumed = 0;
    while (g_camera_map < g_scan_maps.size()) {
        if (consumed >= budget) break;
        const auto& map = g_scan_maps[g_camera_map];
        uint64_t cursor = g_camera_cursor ? g_camera_cursor : map.begin;
        const uint64_t left = cursor < map.end ? map.end - cursor : 0;
        if (left < 0x100) { ++g_camera_map; g_camera_cursor = 0; continue; }
        size_t bytes = size_t(std::min<uint64_t>(budget - consumed,
                                                 std::min<uint64_t>(left, 1024 * 1024)));
        bytes &= ~size_t(7);
        if (bytes < 0x100) break;
        words.resize(bytes / 8);
        if (mem_read(cursor, words.data(), bytes)) {
            const size_t need = 0xF0 / 8;
            for (size_t i = 0; i + need < words.size(); ++i) {
                if (words[i] < relro_begin || words[i] >= relro_end) continue;
                const float* view = reinterpret_cast<const float*>(&words[i + v100::camera_view / 8]);
                const float* proj = reinterpret_cast<const float*>(&words[i + v100::camera_projection / 8]);
                if (!camera_cache_sane(view, proj)) continue;
                const uint64_t candidate = cursor + i * 8;
                if (std::find(g_native_cameras.begin(), g_native_cameras.end(), candidate) !=
                    g_native_cameras.end()) continue;
                matrix v{}, p{};
                if (!native_camera_read(candidate, v, p)) continue;
                if (g_native_cameras.size() >= 16) continue;
                g_native_cameras.push_back(candidate);
                // Camera position recovered from the view matrix, so the log
                // shows which of them is the first-person one.
                const float* m = reinterpret_cast<const float*>(&v);
                diag::log("CAMERA",
                          "native camera #%zu at 0x%llx vtable=0x%llx origin=(%.2f %.2f %.2f)",
                          g_native_cameras.size(), (unsigned long long)candidate,
                          (unsigned long long)words[i],
                          -(m[0]*m[12] + m[1]*m[13] + m[2]*m[14]),
                          -(m[4]*m[12] + m[5]*m[13] + m[6]*m[14]),
                          -(m[8]*m[12] + m[9]*m[13] + m[10]*m[14]));
            }
        }
        cursor += bytes; consumed += bytes;
        if (cursor >= map.end) { ++g_camera_map; g_camera_cursor = 0; }
        else g_camera_cursor = cursor;
    }
    if (g_camera_map >= g_scan_maps.size()) {
        g_camera_map = 0; g_camera_cursor = 0; ++g_camera_scan_cycles;
        static long long sweep_log = 0;
        // Always log the first completed sweep so timing can be measured.
        if (g_camera_scan_cycles == 1 || diag::every(sweep_log, 15000))
            diag::log(g_native_cameras.empty() ? "WARN" : "INFO",
                      "camera sweep %u done; %zu native cameras known",
                      g_camera_scan_cycles, g_native_cameras.size());
    }
    return !g_native_cameras.empty();
}

inline std::vector<camera_candidate> camera_candidates(uint64_t local_player,
    bool allow_native_sweep = true) {
    ensure_scan_context();
    if (g_scan_maps.empty()) refresh_scan_maps();
    discover_camera_from_local_player(local_player);
    if (g_camera_candidates.empty()) discover_camera_get_main();

    // Signature search for the real native Camera. Its matrices are the ones
    // the game renders with, so they already contain the recoil kick that the
    // transform reconstruction can never reproduce. Offered as a candidate
    // with view_off set, which makes the draw path re-read it straight from
    // the object instead of rebuilding anything.
    // Skip the expensive memory sweep when the il2cpp cam chain already
    // provides native matrices — the sweep reads GiBs and pressures the game.
    // Check if any candidate already has native offsets (view_off >= 0).
    const bool chain_provides_native = std::any_of(
        g_camera_candidates.begin(), g_camera_candidates.end(),
        [](const camera_candidate& c) { return c.view_off >= 0; });
    if (allow_native_sweep && !chain_provides_native && scan_native_camera()) {
        for (uint64_t camera : g_native_cameras) {
            matrix v{}, p{};
            if (!native_camera_read(camera, v, p)) continue;
            auto existing = std::find_if(g_camera_candidates.begin(), g_camera_candidates.end(),
                [camera](const camera_candidate& e) { return e.address == camera; });
            if (existing == g_camera_candidates.end())
                g_camera_candidates.push_back({camera, v, p,
                                               int(v100::camera_view), int(v100::camera_projection)});
            else { existing->view = v; existing->projection = p; }
        }
    }
    for (auto& candidate : g_camera_candidates) {
        if (candidate.view_off >= 0) {
            // Refresh pattern-found matrices from their own offsets.
            matrix v{}, p{};
            if (mem_read(candidate.address + uint64_t(candidate.view_off), &v, sizeof(v)) &&
                mem_read(candidate.address + uint64_t(candidate.proj_off), &p, sizeof(p))) {
                const float* vf = reinterpret_cast<const float*>(&v);
                const float* pf = reinterpret_cast<const float*>(&p);
                if (matrix_window_sane(vf, true) && matrix_window_sane(pf, false)) {
                    candidate.view = v;
                    candidate.projection = p;
                    continue;
                }
            }
            candidate.address = 0; // mark dead
        }
    }
    g_camera_candidates.erase(std::remove_if(g_camera_candidates.begin(), g_camera_candidates.end(),
        [](camera_candidate& candidate) {
            if (!candidate.address) return true;
            if (candidate.view_off >= 0) return false; // already refreshed above
            return !validate_camera(candidate.address, candidate.view, candidate.projection);
        }), g_camera_candidates.end());
    return g_camera_candidates;
}

// ---- Main-camera chain (il2cpp-resolved, direct offsets) ----
// Local player / components -> field holding a managed UnityEngine.Camera
// (identified by its klass name read live from Il2CppClass) -> m_CachedPtr
// (+0x10) -> native Camera -> REAL view/proj matrices via detect_pair.
// The resolved chain (root object + field offsets) is cached and revalidated
// every frame; rediscovery only runs when validation fails (throttled).
struct main_cam_state {
    int view_off{-1};
    int proj_off{-1};
    int confirm{0};
    uint64_t native{0};
};
inline main_cam_state g_main_cam;

struct cam_chain_state {
    int pid{-1};
    uint64_t root{0};   // player object or component holding the chain
    int hop1{-1};       // root -> camera (1-hop) or root -> intermediate (2-hop)
    int hop2{-1};       // intermediate -> camera; -1 when one hop
};
inline cam_chain_state g_cam_chain;
inline long long g_cam_rescan_ms = 0;

inline bool is_camera_managed(uint64_t obj) {
    if (!obj_ptr(obj)) return false;
    return il2cpp::is_camera_class(rpm<uint64_t>(obj));
}

// 1-hop: field inside [base+begin, base+end] is the managed Camera itself.
inline bool scan_camera_1hop(uint64_t base, int begin, int end, int& out_off) {
    for (int off = begin; off <= end; off += 8) {
        if (is_camera_managed(rpm<uint64_t>(base + uint64_t(off)))) {
            out_off = off;
            return true;
        }
    }
    return false;
}

// 2-hop: base field -> intermediate object [mid+0x10, mid+0x80] -> Camera.
inline bool scan_camera_2hop(uint64_t base, int begin, int end,
                             int& out_hop1, int& out_hop2) {
    for (int off = begin; off <= end; off += 8) {
        const uint64_t mid = rpm<uint64_t>(base + uint64_t(off));
        if (!obj_ptr(mid)) continue;
        for (int moff = 0x10; moff <= 0x80; moff += 8) {
            if (is_camera_managed(rpm<uint64_t>(mid + uint64_t(moff)))) {
                out_hop1 = off;
                out_hop2 = moff;
                return true;
            }
        }
    }
    return false;
}

// Throttled intel dump: klass names of the local player, its components and
// every component field pointing at an object whose class mentions Camera or
// Aim. Used to map obfuscated dump classes to their runtime roles.
inline void klib_log_components(uint64_t local_player) {
    static long long last = 0;
    if (!diag::every(last, 10000)) return;
    diag::log("KLIB", "local=0x%llx class=%s", (unsigned long long)local_player,
              il2cpp::klass_label(rpm<uint64_t>(local_player)).c_str());
    const uint64_t container = rpm<uint64_t>(local_player + 0x20);
    if (!plausible(container)) {
        diag::log("KLIB", "container invalid=0x%llx", (unsigned long long)container);
        return;
    }
    for (uint64_t field = 0x10; field <= 0x38; field += 8) {
        const uint64_t array = rpm<uint64_t>(container + field);
        const uint64_t count = rpm<uint64_t>(array + v100::array_length);
        if (!plausible(array) || count > 64) continue;
        for (uint64_t i = 0; i < count; ++i) {
            const uint64_t comp = rpm<uint64_t>(array + v100::array_data + i * 8);
            if (!obj_ptr(comp)) continue;
            diag::log("KLIB", "comp[%llu]=0x%llx class=%s", (unsigned long long)i,
                      (unsigned long long)comp,
                      il2cpp::klass_label(rpm<uint64_t>(comp)).c_str());
            for (int off = 0x10; off <= 0x130; off += 8) {
                const uint64_t value = rpm<uint64_t>(comp + uint64_t(off));
                if (!obj_ptr(value)) continue;
                const std::string label = il2cpp::klass_label(rpm<uint64_t>(value));
                if (label.find("Camera") != std::string::npos ||
                    label.find("Aim") != std::string::npos ||
                    label.find("View") != std::string::npos)
                    diag::log("KLIB", "  comp[%llu]+0x%x -> %s",
                              (unsigned long long)i, off, label.c_str());
            }
        }
    }
}

inline bool discover_cam_chain(uint64_t local_player) {
    int off = -1, h1 = -1, h2 = -1;
    const uint64_t container = rpm<uint64_t>(local_player + 0x20);
    if (plausible(container)) {
        for (uint64_t field = 0x10; field <= 0x38; field += 8) {
            const uint64_t array = rpm<uint64_t>(container + field);
            const uint64_t count = rpm<uint64_t>(array + v100::array_length);
            if (!plausible(array) || count > 64) continue;
            for (uint64_t i = 0; i < count; ++i) {
                const uint64_t comp = rpm<uint64_t>(array + v100::array_data + i * 8);
                if (!obj_ptr(comp)) continue;
                if (scan_camera_1hop(comp, 0x10, 0x130, off)) {
                    g_cam_chain = {proc::pid, comp, off, -1};
                    diag::log("KLIB", "cam chain comp[%llu]=0x%llx +0x%x (1-hop)",
                              (unsigned long long)i, (unsigned long long)comp, off);
                    return true;
                }
            }
        }
        for (uint64_t field = 0x10; field <= 0x38; field += 8) {
            const uint64_t array = rpm<uint64_t>(container + field);
            const uint64_t count = rpm<uint64_t>(array + v100::array_length);
            if (!plausible(array) || count > 64) continue;
            for (uint64_t i = 0; i < count; ++i) {
                const uint64_t comp = rpm<uint64_t>(array + v100::array_data + i * 8);
                if (!obj_ptr(comp)) continue;
                if (scan_camera_2hop(comp, 0x10, 0x130, h1, h2)) {
                    g_cam_chain = {proc::pid, comp, h1, h2};
                    diag::log("KLIB", "cam chain comp[%llu]=0x%llx +0x%x -> +0x%x (2-hop)",
                              (unsigned long long)i, (unsigned long long)comp, h1, h2);
                    return true;
                }
            }
        }
    }
    if (scan_camera_1hop(local_player, 0x10, 0x130, off)) {
        g_cam_chain = {proc::pid, local_player, off, -1};
        diag::log("KLIB", "cam chain local=0x%llx +0x%x (1-hop)",
                  (unsigned long long)local_player, off);
        return true;
    }
    if (scan_camera_2hop(local_player, 0x10, 0x130, h1, h2)) {
        g_cam_chain = {proc::pid, local_player, h1, h2};
        diag::log("KLIB", "cam chain local=0x%llx +0x%x -> +0x%x (2-hop)",
                  (unsigned long long)local_player, h1, h2);
        return true;
    }
    return false;
}

inline uint64_t main_camera_native(uint64_t local_player) {
    // Diagnostic: when il2cpp layout is still unresolved, dump the typeinfo
    // probe target once so we can tell whether the RVA is stale.
    {
        static bool klib_diag = false;
        if (!klib_diag && il2cpp::g_layout == 0) {
            klib_diag = true;
            const uint64_t typeinfo_rva = v100::registry_typeinfo;
            const uint64_t typeinfo_ptr = rpm<uint64_t>(proc::lib + typeinfo_rva);
            // Read the first 16 bytes at the supposed klass to see if it looks valid
            uint64_t klass_head[2]{};
            if (plausible(typeinfo_ptr))
                mem_read(typeinfo_ptr, klass_head, sizeof(klass_head));
            // Try reading name at klass+0x198
            char name_probe[32]{};
            uint64_t name_ptr = 0;
            if (plausible(typeinfo_ptr))
                name_ptr = rpm<uint64_t>(typeinfo_ptr + 0x198);
            if (plausible(name_ptr))
                mem_read(name_ptr, name_probe, 31);
            diag::log("KLIB", "layout probe: lib=0x%llx typeinfo_rva=0x%llx "
                      "typeinfo_ptr=0x%llx klass[0]=0x%llx klass[8]=0x%llx "
                      "name_ptr=0x%llx name='%.31s'",
                      (unsigned long long)proc::lib,
                      (unsigned long long)typeinfo_rva,
                      (unsigned long long)typeinfo_ptr,
                      (unsigned long long)klass_head[0],
                      (unsigned long long)klass_head[1],
                      (unsigned long long)name_ptr, name_probe);
        }
    }
    const long long now = diag::now_ms();
    if (g_cam_chain.pid != proc::pid) g_cam_chain = {};
    if (g_cam_chain.root) {
        uint64_t next = rpm<uint64_t>(g_cam_chain.root + uint64_t(g_cam_chain.hop1));
        if (g_cam_chain.hop2 >= 0) next = obj_ptr(next) ? rpm<uint64_t>(next + uint64_t(g_cam_chain.hop2)) : 0;
        if (is_camera_managed(next)) {
            const uint64_t native = rpm<uint64_t>(next + v100::unity_cached_ptr);
            if (native && obj_ptr(native)) return native;
        } else {
            // diag::log("KLIB", "cam chain stale, rediscovering");
            g_cam_chain = {};
        }
    }
    // Throttled rediscovery: the scan touches thousands of remote reads.
    if (now - g_cam_rescan_ms < 5000) return 0;
    g_cam_rescan_ms = now;
    if (!discover_cam_chain(local_player)) {
        static long long chain_log = 0;
        if (diag::every(chain_log, 10000)) {
            const uint64_t container = rpm<uint64_t>(local_player + 0x20);
            diag::log("KLIB", "cam chain NOT found local=0x%llx container=0x%llx layout=%d",
                      (unsigned long long)local_player, (unsigned long long)container, il2cpp::g_layout);
        }
        return 0;
    }
    uint64_t managed = rpm<uint64_t>(g_cam_chain.root + uint64_t(g_cam_chain.hop1));
    if (g_cam_chain.hop2 >= 0) managed = obj_ptr(managed) ? rpm<uint64_t>(managed + uint64_t(g_cam_chain.hop2)) : 0;
    const uint64_t native = managed ? rpm<uint64_t>(managed + v100::unity_cached_ptr) : 0;
    if (!native || !obj_ptr(native)) {
        // diag::log("KLIB", "cam chain managed=0x%llx has no native (m_CachedPtr)",
        //           (unsigned long long)managed);
        g_cam_chain = {};
        return 0;
    }
    // diag::log("KLIB", "cam chain OK managed=0x%llx native=0x%llx",
    //           (unsigned long long)managed, (unsigned long long)native);
    return native;
}

// Auto-detect view/proj offsets inside the native Camera by float patterns.
// No hardcoded 0x70/0xB0: first stable pair wins and is cached.
inline bool detect_main_cam_offsets(uint64_t native, matrix& view, matrix& projection) {
    if (g_main_cam.native == native && g_main_cam.view_off >= 0 && g_main_cam.confirm >= 3) {
        if (!mem_read(uint64_t(native + g_main_cam.view_off), &view, sizeof(view))) return false;
        if (!mem_read(uint64_t(native + g_main_cam.proj_off), &projection, sizeof(projection))) return false;
        const float* v = reinterpret_cast<const float*>(&view);
        const float* p = reinterpret_cast<const float*>(&projection);
        if (matrix_window_sane(v, true) && matrix_window_sane(p, false)) return true;
        g_main_cam = {};
        g_main_cam.native = native;
    }
    int vo = -1, po = -1;
    if (!detect_pair(native, view, projection, vo, po, "main")) return false;
    if (g_main_cam.native != native || g_main_cam.view_off != vo || g_main_cam.proj_off != po) {
        g_main_cam.native = native;
        g_main_cam.view_off = vo;
        g_main_cam.proj_off = po;
        g_main_cam.confirm = 1;
    } else if (++g_main_cam.confirm == 3) {
        diag::log("CAMERA", "main offsets LOCKED view=+0x%x proj=+0x%x", vo, po);
    }
    return true;
}

inline bool main_camera_matrices(uint64_t local_player, uint64_t& native_out,
                                 matrix& view, matrix& projection) {
    const uint64_t native = main_camera_native(local_player);
    static long long diag_log = 0;
    if (!native && diag::every(diag_log, 5000)) {
        const uint64_t container = rpm<uint64_t>(local_player + 0x20);
        diag::log("CAMDIAG", "local=0x%llx (%s) container=0x%llx",
                  (unsigned long long)local_player,
                  il2cpp::klass_label(rpm<uint64_t>(local_player)).c_str(),
                  (unsigned long long)container);
    }
    if (!native) return false;
    native_out = native;
    return detect_main_cam_offsets(native, view, projection);
}

// Register the full-state-reset callback so memory.hpp (compiled earlier)
// can trigger a reset of game-state globals it cannot see at include time.
namespace {
    struct _register_full_reset {
        _register_full_reset() {
            game_reset::pre_change = []() {
                roster_async::service().shutdown();
                registry_async::service().shutdown();
            };
            game_reset::fn = []() {
                reset();
                g_native_cameras.clear();
                g_native_camera = 0;
                g_camera_scan_cycles = 0;
                g_main_cam = {};
                g_cam_chain = {};
                il2cpp::g_names.clear();
                il2cpp::g_layout = 0;
                g_metadata_typeinfo_cache.clear();
            };
        }
    };
    inline _register_full_reset _reg_full_reset;
}
