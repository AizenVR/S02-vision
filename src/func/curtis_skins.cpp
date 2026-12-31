// Curtis weapon/knife skin material-swap core adapted for VISION 1.1.0.
// The feature does not add items to a server-authoritative inventory.
#include "curtis_skins.hpp"
#include "../other/diag.hpp"
#include "../other/memory.hpp"
#include "../other/elf_build_id_probe.hpp"
#include "../game/game.hpp"
#include "../game/curtis_skin_ids.hpp"
#include "../game/skin_selection_store.hpp"
#include "../func/visuals.hpp"
#include "../ui/cfg.hpp"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace curtis_skins {
constexpr uint64_t kPresentationTypeInfo = 0xCD2E320u;
constexpr uint64_t kAnimationDataTypeInfo = 0xCD28488u;
constexpr uint64_t kPresentationAnimationData = 0xA0u;
constexpr uint64_t kPlayerComponents = 0x20u;

// Every write must belong to the current PID, mapped module and memory epoch.
inline bool session_current() {
    const auto& engine = memv2::engine();
    return proc::pid > 0 && proc::lib && engine.pid() == proc::pid &&
           engine.base() == proc::lib && engine.epoch() != 0;
}
inline bool write_build_verified() {
    if (!session_current()) return false;
    static int verified_pid = -1;
    static uint64_t verified_lib = 0, verified_epoch = 0;
    if (verified_pid == proc::pid && verified_lib == proc::lib &&
        verified_epoch == memv2::engine().epoch()) return true;
    if (!elf_build_id_probe::matches(proc::lib, astra::offsets::kLibUnityBuildId,
        [](uint64_t address, void* output, size_t bytes) {
            return mem_read(address, output, bytes);
        })) return false;
    verified_pid = proc::pid;
    verified_lib = proc::lib;
    verified_epoch = memv2::engine().epoch();
    return true;
}
inline bool write_memory_if_current(uint64_t address, const void* bytes, size_t size,
                                    int pid, uint64_t lib, uint64_t epoch) {
    if (!write_build_verified() || !address || !bytes || !size || size > 128 ||
        pid != proc::pid || lib != proc::lib || epoch != memv2::engine().epoch()) return false;
    return mem_write(address, bytes, size) && epoch == memv2::engine().epoch();
}
inline std::string class_name(uint64_t object) {
    if (!obj_ptr(object)) return {};
    const uint64_t klass = rpm<uint64_t>(object);
    if (!obj_ptr(klass)) return {};
    std::string name, ns;
    return il2cpp::klass_identity(klass, name, ns) ? name : std::string{};
}
inline bool class_is(uint64_t object, const char* expected) {
    return expected && class_name(object) == expected;
}

// the one-line status for the UI window
inline std::mutex g_status_mutex;
inline std::string g_status = "off";
inline void set_status(const char* t) {
    std::lock_guard<std::mutex> lock(g_status_mutex);
    g_status = t ? t : "";
}
std::string status() {
    std::lock_guard<std::mutex> lock(g_status_mutex);
    return g_status;
}

namespace sc = skin_catalog;

// ---- il2cpp dictionary reader (the 1.1.0 managed Dictionary layout) ----
struct DictHeader {
    uint64_t array{};
    int32_t count{}, freeList{}, freeCount{}, version{};
};
struct IntEntry { int32_t hash, next, key, pad; uint64_t value; };
struct StrEntry { int32_t hash, next; uint64_t key, value; };
struct ContentEntry { int32_t hash, next; uint8_t weapon, pad[3]; int32_t skin; uint64_t value; };
static_assert(sizeof(IntEntry) == 24 && sizeof(StrEntry) == 24 && sizeof(ContentEntry) == 24,
              "dictionary entry layout");

inline bool pl(uint64_t p) { return p > 0x10000 && p < 0x0001000000000000ULL; }

inline bool rd64(uint64_t a, uint64_t& v) { return mem_read(a, &v, 8); }
inline uint64_t rp(uint64_t a) { uint64_t v = 0; return rd64(a, v) ? v : 0; }
inline int32_t ri(uint64_t a) { int32_t v = 0; return mem_read(a, &v, 4) ? v : 0; }
inline uint8_t rb(uint64_t a) { uint8_t v = 0; return mem_read(a, &v, 1) ? v : 0; }
inline bool wr(uint64_t a, const void* s, size_t n) {
    return write_memory_if_current(a, s, n, proc::pid, proc::lib,
        memv2::engine().epoch());
}

inline bool typeIs(uint64_t object, const char* name) {
    return class_is(object, name);
}

inline bool sampleDict(uint64_t object, DictHeader& out, int limit = 40000) {
    DictHeader a{}, b{};
    if (!pl(object) || !mem_read(object + 0x18, &a, sizeof(a))) return false;
    if (a.count < 0 || a.count > limit || !pl(a.array)) return false;
    uint64_t capacity = 0;
    if (!rd64(a.array + 0x18, capacity) || capacity < uint64_t(a.count) || capacity > 65536) return false;
    if (!mem_read(object + 0x18, &b, sizeof(b)) || std::memcmp(&a, &b, sizeof(a)) != 0) return false;
    out = a;
    return true;
}

inline bool sameDict(uint64_t object, const DictHeader& e) {
    DictHeader now{};
    return sampleDict(object, now) && now.array == e.array && now.count == e.count &&
           now.version == e.version;
}

template <typename E>
inline bool dictEntries(uint64_t object, DictHeader& snap, std::vector<E>& out, int limit = 40000) {
    if (!sampleDict(object, snap, limit)) return false;
    out.resize(size_t(snap.count < 0 ? 0 : snap.count));
    if (out.empty()) return true;
    const size_t bytes = out.size() * sizeof(E);
    if (!mem_read(snap.array + 0x20, out.data(), bytes)) return false;
    return sameDict(object, snap);
}

inline bool managedString(uint64_t object, std::string& out) {
    out.clear();
    if (!pl(object)) return false;
    int32_t count = 0;
    if (!mem_read(object + 0x10, &count, 4) || count < 1 || count > 160) return false;
    uint16_t data[160]{};
    if (!mem_read(object + 0x14, data, size_t(count) * 2)) return false;
    int32_t verify = 0;
    if (!mem_read(object + 0x10, &verify, 4) || verify != count) return false;
    out.reserve(size_t(count));
    for (int i = 0; i < count; ++i) {
        if (data[i] < 32 || data[i] > 126) return false;
        out.push_back(char(data[i]));
    }
    return true;
}

inline uint64_t named(uint64_t dict, const std::string& key) {
    DictHeader snap{};
    std::vector<StrEntry> entries;
    if (!dictEntries(dict, snap, entries)) return 0;
    std::string name;
    for (const auto& e : entries) {
        if (e.hash < 0) continue;
        if (managedString(e.key, name) && name == key)
            return sameDict(dict, snap) ? e.value : 0;
    }
    return 0;
}

// ---- weapon labels for the UI ----
inline const char* weapon_label(int id) {
    switch (id) {
        case 11: return "G22";      case 12: return "USP";     case 13: return "P350";
        case 15: return "Deagle";   case 16: return "Tec9";    case 17: return "FiveSeven";
        case 18: return "Berettas"; case 32: return "UMP45";   case 33: return "AkimboUzi";
        case 34: return "MP7";      case 35: return "P90";     case 36: return "MP5";
        case 37: return "MAC10";    case 42: return "VAL";     case 43: return "M4A1";
        case 44: return "AKR";      case 45: return "AKR12";   case 46: return "M4";
        case 47: return "M16";      case 48: return "FAMAS";   case 49: return "FnFal";
        case 51: return "AWM";      case 52: return "M40";     case 53: return "M110";
        case 54: return "Mallard";  case 62: return "SM1014";  case 63: return "FabM";
        case 64: return "M60";      case 65: return "SPAS";    case 70: return "Knife";
        case 71: return "Hands";
        default: return "?";
    }
}

inline bool weapon_is_knife(int id) { return id == 70; }

inline const sc::entry* definition(int id) {
    return curtis_skin_ids::find(id);
}

// A validated choice must match a weapon/knife ID from the combined catalogue.
inline int weapon_of(int id) {
    const auto* item = curtis_skin_ids::find(id);
    return item ? int(item->weapon) : 0;
}

// ---- the choices (per weapon id) ----
inline std::mutex g_choice_mutex;
inline std::unordered_map<int, int> g_choices;   // weapon id -> skin id (0 = default)

inline int choice(int weapon) {
    std::lock_guard<std::mutex> lock(g_choice_mutex);
    auto it = g_choices.find(weapon);
    return it == g_choices.end() ? 0 : it->second;
}

void choose(int weapon, int skin) {
    std::lock_guard<std::mutex> lock(g_choice_mutex);
    if (skin != 0 && curtis_skin_ids::compatible(weapon, skin)) g_choices[weapon] = skin;
    else g_choices.erase(weapon);
}

void reset_choices() {
    std::lock_guard<std::mutex> lock(g_choice_mutex);
    g_choices.clear();
}

inline std::unordered_map<int, int> all_choices() {
    std::lock_guard<std::mutex> lock(g_choice_mutex);
    return g_choices;
}

inline void load_choices(const std::unordered_map<int, int>& m) {
    std::lock_guard<std::mutex> lock(g_choice_mutex);
    g_choices = m;
}

// ---- runtime state (the aim thread is the only writer) ----
struct Edit {
    uint64_t address{};
    uint64_t before{}, after{};
    size_t size{};
    int pid{-1};
    uint64_t lib{}, generation{};
};

inline uint64_t g_provider{};
inline uint64_t g_active_content{}, g_active_list{}, g_active_items{};
inline int g_source_skin{};
inline int g_selected_skin{};
inline std::vector<Edit> g_edits;

struct Parked {
    uint64_t content{}, list{}, items{};
    int selected{}, source{};
    std::vector<Edit> edits;
};
inline std::unordered_map<int, Parked> g_parked;

inline std::unordered_map<int, uint64_t> g_definitions;      // skin id -> definition
inline std::unordered_map<std::string, uint64_t> g_packs;    // "inventory/<id>" -> pack
inline DictHeader g_pack_snapshot{};
inline uint64_t g_pack_object{}, g_pack_array{};
inline int g_pack_count{}, g_pack_cursor{};
inline bool g_scanning{}, g_ready{}, g_refresh{true};
inline int g_current_weapon{};

// ---- view-model reload: queue the game's own callback ----
inline constexpr uint64_t k_reload_callback_rva = 0xaa3f940;
inline constexpr uint64_t k_sync_context_slot_rva = 0xc8c9898;

inline bool enqueue_reload(uint64_t behaviour) {
    // no name checks: the callback RVA + ownership validations inside ARE the
    // identity of the reload behaviour
    if (!obj_ptr(behaviour)) return false;
    if (rb(behaviour + 0x28)) return false;
    const uint64_t unity = proc::lib;
    const uint64_t callback = rp(behaviour + 0xb0);
    if (!unity || !callback) return false;
    if (rp(callback + 0x10) != unity + k_reload_callback_rva || rp(callback + 0x40) != behaviour)
        return false;
    const uint64_t klass = rp(rp(unity + k_sync_context_slot_rva));
    if (!klass) return false;
    const uint64_t context = rp(rp(klass + 0xf8) + 0x30);
    if (!typeIs(context, "UnitySynchronizationContext")) return false;
    const uint64_t queue = rp(context + 0x18);
    if (!pl(queue)) return false;

    struct header { uint64_t items; int32_t count, version; };
    struct work { uint64_t callback, state, wait; };
    header first{}, last{};
    work prior{}, desired{callback, 0, 0}, check{};
    if (!mem_read(queue + 0x10, &first, sizeof(first)) || first.count || !pl(first.items)) return false;
    const uint64_t capacity = rp(first.items + 0x18);
    const uint64_t slot = first.items + 0x20;
    if (!capacity || capacity > 4096 || !mem_read(slot, &prior, sizeof(prior)) || prior.callback ||
        prior.state || prior.wait)
        return false;
    if (!mem_read(queue + 0x10, &last, sizeof(last)) || std::memcmp(&first, &last, sizeof(first)) != 0)
        return false;
    if (!wr(slot, &desired, sizeof(desired))) return false;
    if (!mem_read(queue + 0x10, &last, sizeof(last)) || std::memcmp(&first, &last, sizeof(first)) != 0) {
        if (rp(queue + 0x10) == first.items && ri(queue + 0x18) == 0 && mem_read(slot, &check, sizeof(check)) &&
            std::memcmp(&check, &desired, sizeof(check)) == 0)
            wr(slot, &prior, sizeof(prior));
        return false;
    }
    const int32_t count = 1;
    return wr(queue + 0x18, &count, 4);
}

inline bool g_refresh_pending = false;
inline int g_refresh_attempts = 0;
inline uint64_t g_refresh_local = 0, g_refresh_behaviour = 0;
inline std::chrono::steady_clock::time_point g_refresh_start{}, g_refresh_next{};
inline constexpr auto k_weapon_refresh_interval = std::chrono::milliseconds(1500);
inline constexpr auto k_glove_refresh_interval = std::chrono::milliseconds(500);
inline auto g_refresh_interval = k_weapon_refresh_interval;

inline void request_refresh() {
    g_refresh_interval = k_weapon_refresh_interval;
    g_refresh_pending = true;
    g_refresh_attempts = 0;
    g_refresh_start = std::chrono::steady_clock::now();
    g_refresh_next = g_refresh_start;
}

// A glove change already resolved and validated the current player's reload
// component. Reuse it so a respawn cannot retain the previous component cache.
inline void refresh_tick(uint64_t local) {
    if (!g_refresh_pending) return;
    const auto now = std::chrono::steady_clock::now();
    if (g_refresh_attempts >= 3 || now - g_refresh_start >= std::chrono::seconds(8)) {
        g_refresh_pending = false;
        return;
    }
    if (now < g_refresh_next) return;
    if (!local) {
        g_refresh_pending = false;
        return;
    }
    if (local != g_refresh_local) {
        g_refresh_local = local;
        g_refresh_behaviour = 0;
    }
    // the reload behaviour ("xzl"): found STRUCTURALLY — it is the component
    // of this player whose +0xB0 callback points at the game's own reload
    // function (unity + k_reload_callback_rva). The callback RVA IS the
    // identity; no class names involved.
    const uint64_t unity = proc::lib;
    const bool behaviour_ok = obj_ptr(g_refresh_behaviour) &&
                              rp(g_refresh_behaviour + 0x18) == local &&
                              rp(rp(g_refresh_behaviour + 0xb0) + 0x10) == unity + k_reload_callback_rva;
    if (!behaviour_ok) {
        g_refresh_behaviour = 0;
        const uint64_t container = rp(local + kPlayerComponents);
        if (pl(container)) {
            for (uint64_t field = 0x10; field <= 0x38 && !g_refresh_behaviour; field += 8) {
                const uint64_t array = rp(container + field);
                const uint64_t count = rp(array + v100::array_length);
                if (!pl(array) || count > 256) continue;
                for (uint64_t i = 0; i < count; ++i) {
                    const uint64_t component = rp(array + v100::array_data + i * 8);
                    if (!obj_ptr(component)) continue;
                    if (rp(component + 0x18) != local) continue;
                    const uint64_t callback = rp(component + 0xb0);
                    if (!obj_ptr(callback)) continue;
                    if (rp(callback + 0x10) == unity + k_reload_callback_rva) {
                        g_refresh_behaviour = component;
                        break;
                    }
                }
            }
        }
    }
    if (!enqueue_reload(g_refresh_behaviour)) {
        g_refresh_next = now + std::chrono::milliseconds(8);
        return;
    }
    ++g_refresh_attempts;
    g_refresh_next = now + g_refresh_interval;
}

// ---- content lookup ----
inline bool read_packs(uint64_t list, std::vector<uint64_t>& out, uint64_t& items, uint64_t& capacity) {
    items = rp(list + 0x10);
    const int32_t count = ri(list + 0x18);
    capacity = rp(items + 0x18);
    if (!pl(items) || count < 1 || count > 8 || capacity < uint64_t(count) || capacity > 32) return false;
    out.resize(size_t(count));
    if (!mem_read(items + 0x20, out.data(), size_t(count) * 8)) return false;
    return rp(list + 0x10) == items && ri(list + 0x18) == count;
}

inline uint64_t content(uint8_t weapon, int skin) {
    // The provider's CLASS NAME may be unresolvable on this thread (the
    // il2cpp metadata probe is unreliable on the render path — the log shows
    // "provider name unresolved" while every structural read succeeds). The
    // dict walk below self-validates, so no name check here.
    if (!g_provider) return 0;
    DictHeader snap{};
    std::vector<ContentEntry> entries;
    if (!dictEntries(rp(g_provider + 0x40), snap, entries, 4096)) return 0;
    for (const auto& e : entries) {
        if (e.hash < 0 || e.weapon != weapon || e.skin != skin) continue;
        const std::string cname = class_name(e.value);
        if (cname.empty() || cname == "gxa")
            return sameDict(rp(g_provider + 0x40), snap) ? e.value : 0;
    }
    return 0;
}

inline bool owns_content() {
    return g_active_content &&
           content(uint8_t(g_current_weapon), g_source_skin) == g_active_content &&
           rp(g_active_content + 0x28) == g_active_list && rp(g_active_list + 0x10) == g_active_items;
}

inline bool append_edit(uint64_t address, uint64_t after, size_t size) {
    const int owner_pid = proc::pid;
    const uint64_t owner_lib = proc::lib;
    const uint64_t owner_generation = memv2::engine().epoch();
    if (!write_build_verified() || !session_current() ||
        owner_pid <= 0 || !owner_lib) return false;
    uint64_t before = 0;
    if (!rd64(address, before) && size == 8) return false;
    if (size == 8 && before == after) return true;
    if (size == 4) {
        uint32_t b32 = 0, a32 = uint32_t(after);
        if (!mem_read(address, &b32, 4)) return false;
        if (b32 == a32) return true;
        g_edits.push_back({address, b32, a32, 4, owner_pid, owner_lib, owner_generation});
        return true;
    }
    if (size == 1) {
        uint8_t b8 = 0;
        if (!mem_read(address, &b8, 1)) return false;
        if (b8 == uint8_t(after)) return true;
        g_edits.push_back({address, b8, uint8_t(after), 1, owner_pid, owner_lib, owner_generation});
        return true;
    }
    g_edits.push_back({address, before, after, size, owner_pid, owner_lib, owner_generation});
    return true;
}

inline bool edit_generation_current(const Edit& edit) {
    return edit.pid == proc::pid && edit.lib == proc::lib &&
           edit.generation == memv2::engine().epoch();
}

inline bool restore_edit_values() {
    if (!write_build_verified() || !session_current()) return false;
    std::vector<Edit> pending;
    pending.reserve(g_edits.size());
    int restored = 0;
    for (auto it = g_edits.rbegin(); it != g_edits.rend(); ++it) {
        if (!edit_generation_current(*it)) continue;
        uint64_t now = 0;
        if (!write_build_verified() || !session_current() ||
            !mem_read(it->address, &now, it->size)) {
            pending.push_back(*it);
            continue;
        }
        if (now == it->before) continue;  // already restored
        if (now != it->after) continue;    // another writer owns the new value
        uint64_t verify = 0;
        if (!write_memory_if_current(it->address, &it->before, it->size,
                it->pid, it->lib, it->generation) ||
            !mem_read(it->address, &verify, it->size) || verify != it->before) {
            pending.push_back(*it);
            continue;
        }
        ++restored;
    }
    if (restored) request_refresh();
    g_edits.assign(pending.rbegin(), pending.rend());
    return g_edits.empty();
}

inline bool restore() {
    if (g_edits.empty()) {
        g_active_content = g_active_list = g_active_items = 0;
        g_selected_skin = 0;
        return true;
    }

    // Expire records belonging to a retired process/context generation without
    // ever dereferencing or writing their old addresses. Keep current-generation
    // records on any transient read/write/ownership failure for a later retry.
    std::vector<Edit> current;
    current.reserve(g_edits.size());
    for (const Edit& edit : g_edits)
        if (edit_generation_current(edit)) current.push_back(edit);
    g_edits = std::move(current);
    if (g_edits.empty()) {
        g_active_content = g_active_list = g_active_items = 0;
        g_selected_skin = 0;
        return true;
    }
    if (!write_build_verified() || !session_current() || !owns_content() ||
        !restore_edit_values()) return false;

    g_active_content = g_active_list = g_active_items = 0;
    g_selected_skin = 0;
    return true;
}

inline void park() {
    if (g_active_content || !g_edits.empty())
        g_parked[g_current_weapon] = {g_active_content, g_active_list, g_active_items, g_selected_skin,
                                      g_source_skin, std::move(g_edits)};
    g_edits.clear();
    g_active_content = g_active_list = g_active_items = 0;
    g_selected_skin = 0;
}

inline void unpark(int id) {
    auto it = g_parked.find(id);
    if (it == g_parked.end()) return;
    Parked p = std::move(it->second);
    g_parked.erase(it);
    g_active_content = p.content;
    g_active_list = p.list;
    g_active_items = p.items;
    g_selected_skin = p.selected;
    g_source_skin = p.source;
    g_edits = std::move(p.edits);
}

inline bool restore_all() {
    const int original = g_current_weapon;
    park();
    std::vector<int> ids;
    ids.reserve(g_parked.size());
    for (const auto& item : g_parked) ids.push_back(item.first);
    bool complete = true;
    for (const int id : ids) {
        g_current_weapon = id;
        unpark(id);
        if (!restore()) {
            park();
            complete = false;
        }
    }
    g_current_weapon = original;
    return complete && g_parked.empty();
}

// ---- apply the target skin over the live content ----
inline bool apply(int selected, int actual_skin) {
    if (!write_build_verified() || !session_current()) return false;
    const int weapon = g_current_weapon;
    const sc::entry* target = selected == -1 ? nullptr : definition(selected);
    // grenades and other non-catalog cosmetics are resolved through
    // weapon_of(); the static catalog is just the fast path
    const int sel_weapon = target ? target->weapon : (selected > 0 ? weapon_of(selected) : 0);
    if (selected != -1 && (sel_weapon != weapon || !g_definitions.count(selected)))
        return false;
    if (selected == -1 && weapon != 70) return false;

    const uint64_t source = content(uint8_t(weapon), actual_skin);
    const uint64_t base = content(uint8_t(weapon), 0);
    if (!source || !base) return false;

    uint64_t params[3]{};
    std::vector<uint64_t> desired;
    bool stat_track = false;

    if (selected == -1) {
        const uint64_t hands = content(71, 0);
        uint64_t items = 0, capacity = 0;
        if (!hands || !read_packs(rp(hands + 0x28), desired, items, capacity)) return false;
        for (int i = 0; i < 3; ++i) params[i] = rp(hands + 0x10 + i * 8);
    } else {
        auto found = g_packs.find("inventory/" + std::to_string(selected));
        if (found == g_packs.end()) return false;
        const uint64_t skin = found->second;
        const uint64_t entry = rp(skin + 0x10);
        auto def = g_definitions.find(selected);
        if (def == g_definitions.end() || entry != def->second || ri(entry + 0x18) != selected) return false;
        stat_track = typeIs(entry, "StatTrackSkinDefinition");
        desired.push_back(skin);

        const int offsets[3] = {0x38, 0x28, 0x30};
        for (int i = 0; i < 3; ++i) params[i] = rp(base + 0x10 + i * 8);

        if (target && target->content_template && target->content_template[0]) {
            const std::string templ = target->content_template;
            auto pack = g_packs.find(templ);
            if (pack == g_packs.end()) return false;
            desired.push_back(pack->second);
            for (int i = 0; i < 3; ++i) {
                params[i] = named(rp(rp(g_provider + uint64_t(offsets[i])) + 0x40), templ);
                if (!params[i]) return false;
            }
        } else {
            std::vector<uint64_t> original;
            uint64_t items = 0, capacity = 0;
            if (!read_packs(rp(base + 0x28), original, items, capacity) || original.empty()) return false;
            desired.push_back(original.front());
        }

        const uint64_t fallback = rp(g_provider + 0x48);
        desired.push_back(fallback);
    }

    const char* types[3] = {"WeaponMeshParameters", "WeaponAnimationParameters", "WeaponSoundParameters"};
    for (int i = 0; i < 3; ++i) {
        if (!obj_ptr(params[i])) return false;
        const std::string pname = class_name(params[i]);
        // unresolved (empty) names pass: the structural checks below catch a
        // genuinely wrong provider far earlier
        if (pname.empty()) continue;
        if (pname != types[i] && !(i == 2 && pname == "GunSoundParameters")) return false;
    }

    std::vector<uint64_t> original;
    uint64_t items = 0, capacity = 0;
    const uint64_t list = rp(source + 0x28);
    if (!read_packs(list, original, items, capacity) || desired.empty() || desired.size() > capacity) return false;
    if (!g_edits.empty()) return false;

    g_active_content = source;
    g_active_list = list;
    g_active_items = items;
    g_source_skin = actual_skin;
    g_selected_skin = selected;

    bool prepared = true;
    for (size_t i = 0; i < desired.size() && prepared; ++i)
        prepared = append_edit(items + 0x20 + i * 8, desired[i], 8);
    for (int i = 0; i < 3 && prepared; ++i) prepared = append_edit(source + 0x10 + uint64_t(i) * 8, params[i], 8);
    prepared = prepared && append_edit(source + 0x30, stat_track ? 1 : 0, 1) &&
               append_edit(source + 0x34, 0, 4) &&
               append_edit(list + 0x18, uint64_t(desired.size()), 4);
    if (!prepared || !owns_content()) {
        g_edits.clear();
        g_active_content = g_active_list = g_active_items = 0;
        return false;
    }

    for (const auto& e : g_edits) {
        uint64_t now = 0;
        if (!edit_generation_current(e) || !write_build_verified() ||
            !session_current() || !mem_read(e.address, &now, e.size) || now != e.before) {
            g_edits.clear();
            g_active_content = g_active_list = g_active_items = 0;
            return false;
        }
    }

    size_t written = 0;
    for (const auto& e : g_edits) {
        uint64_t verify = 0;
        if (!write_memory_if_current(e.address, &e.after, e.size,
                e.pid, e.lib, e.generation) ||
            !mem_read(e.address, &verify, e.size) || verify != e.after) {
            g_edits.resize(written + 1);
            restore();
            return false;
        }
        ++written;
    }
    return true;
}

// ---- catalog scan (incremental so a frame never stalls) ----
inline void reset_catalog() {
    g_definitions.clear();
    g_packs.clear();
    g_pack_snapshot = {};
    g_pack_object = g_pack_array = 0;
    g_pack_count = g_pack_cursor = 0;
    g_scanning = g_ready = false;
    g_refresh = true;
}

inline void scan_step() {
    if (!g_provider) return;
    if (!g_scanning) {
        if (!g_refresh) return;
        g_refresh = false;
        g_ready = false;
        g_definitions.clear();
        g_packs.clear();

        DictHeader snap{};
        std::vector<IntEntry> skins;
        const uint64_t source = rp(g_provider + 0x10);
        if (!source || !dictEntries(rp(source + 0x18), snap, skins)) {
            g_refresh = true;
            return;
        }
        for (const auto& e : skins)
            if (e.hash >= 0 && e.key > 0 && pl(e.value)) g_definitions[e.key] = e.value;

        g_pack_object = rp(rp(g_provider + 0x20) + 0x30);
        if (!sampleDict(g_pack_object, g_pack_snapshot, 40000)) {
            g_refresh = true;
            return;
        }
        g_pack_array = g_pack_snapshot.array;
        g_pack_count = g_pack_snapshot.count;
        g_pack_cursor = 0;
        g_scanning = true;
    }

    if (!sameDict(g_pack_object, g_pack_snapshot)) {
        reset_catalog();
        return;
    }

    const int end = g_pack_cursor + 256 < g_pack_count ? g_pack_cursor + 256 : g_pack_count;
    if (end > g_pack_cursor) {
        std::vector<StrEntry> entries(size_t(end - g_pack_cursor));
        const size_t bytes = entries.size() * sizeof(StrEntry);
        if (!mem_read(g_pack_array + 0x20 + size_t(g_pack_cursor) * sizeof(StrEntry), entries.data(), bytes)) {
            reset_catalog();
            return;
        }
        std::string key;
        for (const auto& e : entries) {
            if (e.hash < 0 || !pl(e.value)) continue;
            if (managedString(e.key, key) && !key.empty()) g_packs.emplace(key, e.value);
        }
        g_pack_cursor = end;
    }

    if (g_pack_cursor >= g_pack_count) {
        g_scanning = false;
        g_ready = true;
        diag::log("SKINS", "catalog ready: %zu packs, %zu definitions", g_packs.size(), g_definitions.size());
    }
}

// ---- the per-tick driver (called from the aim loop) ----
inline uint64_t g_chc = 0;    // cached presentation component
inline uint64_t g_data = 0;   // cached PlayerAnimationData
inline uint64_t g_chc_owner = 0;

inline void tick(uint64_t local) {
    static long long last_trace = 0;
    const bool trace = diag::every(last_trace, 2000);
    if (trace)
        diag::log("SKINS", "t: local=0x%llx en=%d", (unsigned long long)local, cfg::skins::enabled ? 1 : 0);
    if (!local) {
    
        set_status("waiting for a MATCH (no local player)");
        return;
    }
    refresh_tick(local);
    const bool enabled = cfg::skins::enabled;
    if (trace)
        diag::log("SKINS", "t: local=0x%llx en=%d chc=0x%llx data=0x%llx prov=0x%llx edits=%zu parked=%zu",
                  (unsigned long long)local, enabled ? 1 : 0, (unsigned long long)g_chc,
                  (unsigned long long)g_data, (unsigned long long)g_provider, g_edits.size(), g_parked.size());
    if (!enabled && g_edits.empty() && g_parked.empty()) {
        // nothing to do and nothing to undo
        if (g_provider || g_data) {
            g_provider = 0;
            g_data = 0;
            g_chc = 0;
            reset_catalog();
        }
        return;
    }

    // resolve chc -> PlayerAnimationData directly (cam::resolve_chain shares a
    // cross-thread cache with the render thread which races on the aim thread —
    // do the same resolution here, locally, and log what breaks).
    // The component walk is cached by local player: walking every component at
    // the display rate was a measurable per-frame cost in a live match.
    static uint64_t s_cache_local = 0, s_cache_chc = 0, s_cache_data = 0;
    static uint64_t s_cache_epoch = 0;
    if (s_cache_epoch == memv2::engine().epoch() && local == s_cache_local && obj_ptr(s_cache_chc) && obj_ptr(s_cache_data) &&
        rpm<uint64_t>(s_cache_chc + kPresentationAnimationData) == s_cache_data) {
        g_chc = s_cache_chc;
        g_data = s_cache_data;
    } else {
    g_data = 0;
    g_chc = 0;
    {
        const uint64_t chc_class = class_at(kPresentationTypeInfo);
        const uint64_t anim_class = class_at(kAnimationDataTypeInfo);
        uint64_t chc = 0;
        if (chc_class && anim_class)
            chc = find_player_component(local, chc_class);
        if (chc) {
            g_chc = chc;
            g_data = rpm<uint64_t>(chc + kPresentationAnimationData);
        }
        static long long lt = 0;
        if (trace && diag::every(lt, 2000))
            diag::log("SKINS", "RESOLVE: lib=0x%llx class_chc=0x%llx class_anim=0x%llx "
                              "slot_chc=0x%llx slot_anim=0x%llx chc=0x%llx data=0x%llx",
                      (unsigned long long)proc::lib, (unsigned long long)chc_class,
                      (unsigned long long)anim_class,
                      (unsigned long long)rpm<uint64_t>(proc::lib + kPresentationTypeInfo),
                      (unsigned long long)rpm<uint64_t>(proc::lib + kAnimationDataTypeInfo),
                      (unsigned long long)chc, (unsigned long long)g_data);
    }
    s_cache_epoch = memv2::engine().epoch();
    s_cache_local = local;
    s_cache_chc = g_chc;
    s_cache_data = g_data;
    }
    if (!obj_ptr(g_data)) return;

    const uint64_t provider = rp(g_data + 0xd8);
    if (!typeIs(provider, "shk")) {
        // The name needs the il2cpp layout probe, which is not always
        // available on the aim thread. An UNRESOLVED name (empty) must not
        // reject a valid provider: every later step (content/packs/params)
        // is structural and aborts on its own. Only a concrete WRONG name
        // rejects. The match log showed exactly this: provider 0x72ccd31660
        // rejected with class='' while the weapon was in hands.
        const std::string prov_name = class_name(provider);
        if (!prov_name.empty()) {
            set_status("weapon loader mismatch");
            if (trace)
                diag::log("SKINS", "t: provider NOT shk (class='%s')", prov_name.c_str());
            restore_all();
            g_data = 0;
            g_chc = 0;
            return;
        }
        if (trace)
            diag::log("SKINS", "t: provider name unresolved, proceeding structurally (0x%llx)",
                      (unsigned long long)provider);
    }
    if (provider != g_provider) {
        restore_all();
        g_provider = provider;
        reset_catalog();
    }

    const uint8_t weapon_id = rb(g_data + 0xd0);
    const int actual_skin = ri(g_data + 0xd4);
    {
        static int s_prev_wid = -1;
        if (int(weapon_id) != s_prev_wid) {
            s_prev_wid = int(weapon_id);
            diag::log("SKINS", "WEAPON CHANGE: id=%d skin=%d (g_data=0x%llx)",
                      int(weapon_id), actual_skin, (unsigned long long)g_data);
        }
    }
    if (trace)
        diag::log("SKINS", "t: weapon=%d skin=%d requested=%d ready=%d scanning=%d defs=%zu packs=%zu",
                  int(weapon_id), actual_skin, choice(int(weapon_id)), g_ready ? 1 : 0, g_scanning ? 1 : 0,
                  g_definitions.size(), g_packs.size());
    if (weapon_id < 1 || weapon_id > 127 || actual_skin < 0) return;

    if (int(weapon_id) != g_current_weapon) {
        park();
        g_current_weapon = int(weapon_id);
        unpark(int(weapon_id));
    }
    if (!g_edits.empty() && actual_skin != g_source_skin) restore();

    const int requested = choice(int(weapon_id));
    cfg::skins::active_skin_id = requested;
    if (!enabled) {
        restore_all();
        set_status("disabled");
        return;
    }
    if (!requested) {
        restore();
        set_status("no skin chosen for this weapon");
        return;
    }

    if (g_refresh || g_scanning) scan_step();
    if (!g_ready) {
        set_status("loading catalog");
        const sc::entry* target = definition(requested);
        if (!target || !g_definitions.count(requested) ||
            !g_packs.count("inventory/" + std::to_string(requested)) ||
            (target->content_template && target->content_template[0] &&
             !g_packs.count(target->content_template)))
            return;   // still loading
    }

    if (g_active_content) {
        if (requested != g_selected_skin || !owns_content())
            restore();
        else
            return;
    }
    if (requested == actual_skin) {
        set_status("skin already equipped");
        return;
    }

    if (apply(requested, actual_skin)) {
        request_refresh();
        set_status("skin applied");
        diag::log("SKINS", "skin %d applied on weapon %d", requested, int(weapon_id));
    } else {
        set_status("skin unavailable (retrying)");
    }
}

} // namespace curtis_skins

namespace curtis_skins {
void disable() { cfg::skins::enabled = false; tick(visuals::local_player_address()); }
void load_profile_choices(const skin_selection_store::Selection& choices) {
    reset_choices();
    for (const auto& row : choices.weapons) choose(row.first, row.second);
}
void on_tick(bool game_focused) {
    static int previous_pid = -1;
    static uint64_t previous_base = 0, previous_epoch = 0;
    static long long previous_tick = 0;
    const uint64_t epoch = memv2::engine().epoch();
    const bool changed = previous_pid != proc::pid || previous_base != proc::lib ||
                         previous_epoch != epoch;
    if (changed) {
        // Never write to old addresses after a process or module transition.
        previous_pid = proc::pid; previous_base = proc::lib; previous_epoch = epoch;
        g_edits.clear(); g_parked.clear(); g_current_weapon = 0;
        g_provider = g_chc = g_data = 0;
        g_active_content = g_active_list = g_active_items = 0;
        reset_catalog();
        g_refresh_pending = false; g_refresh_behaviour = g_refresh_local = 0;
        previous_tick = 0;
    }
    if (!game_focused) return; // No remote mutations while Android has lost game focus.
    const long long now = diag::now_ms();
    if (now - previous_tick < 40) return;
    previous_tick = now;
    const uint64_t local = visuals::local_player_address();
    if (!session_current() || !write_build_verified() || !obj_ptr(local)) {
        if (changed || cfg::skins::enabled) set_status("aguardando sessao/build validada");
        return;
    }
    tick(local);
}
} // namespace curtis_skins
