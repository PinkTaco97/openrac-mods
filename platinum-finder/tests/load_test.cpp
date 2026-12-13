// SPDX-License-Identifier: GPL-3.0-or-later
// platinum-finder's library as the port loads it: it takes the nine story-controller hooks,
// reads a moby's position from the raw address each hands it, draws a marker over it (through
// the overlay, not the level's own render) only while Ratchet is near and it has been seen, fades
// it out over the second half of the radius, and forgets every spot when the level changes.
//
// Run with the library's path: platinum_finder_load_test <platinum_finder.dylib|.so|.dll>.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "discs.h"
#include "openrac/openrac_mod.h"

#if defined(_WIN32)
#include <windows.h>

static void* open_library(const char* path) {
    return (void*)LoadLibraryA(path);
}

static void* symbol(void* lib, const char* name) {
    return (void*)GetProcAddress((HMODULE)lib, name);
}
#else
#include <dlfcn.h>

static void* open_library(const char* path) {
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static void* symbol(void* lib, const char* name) {
    return dlsym(lib, name);
}
#endif

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (0)

namespace {

constexpr std::uint32_t kMemory = 0x00400000u;
std::uint8_t* g_mem;
std::string g_failed;
std::vector<std::string> g_warnings;
std::map<std::string, int> g_bools;
std::map<std::string, std::string> g_strings;

template <class T>
T get(std::uint32_t at) {
    T v;
    std::memcpy(&v, g_mem + at, sizeof v);
    return v;
}

template <class T>
void put(std::uint32_t at, T v) {
    std::memcpy(g_mem + at, &v, sizeof v);
}

void put_position(std::uint32_t at, float x, float y, float z) {
    put<float>(at, x);
    put<float>(at + 4u, y);
    put<float>(at + 8u, z);
}

// ---- The game's side: each hook point's original, recording its calls ----

std::vector<std::uint32_t> g_calls_u32;
std::vector<std::int32_t> g_calls_i32;

void game_update_u32(std::uint32_t moby) {
    g_calls_u32.push_back(moby);
}

void game_update_i32(std::int32_t moby) {
    g_calls_i32.push_back(moby);
}

// ---- The host ----

struct Taken {
    std::string name;
    void* replacement;
};

std::vector<Taken> g_hooks;
std::vector<std::string> g_refuse_hooks;
openrac_frame_fn g_frame;
void* g_frame_user;
openrac_overlay_fn g_overlay_fn;
void* g_overlay_user;

void host_log(openrac_mod*, int level, const char* text) {
    std::printf("[%d] platinum-finder: %s\n", level, text);

    if (level == OPENRAC_LOG_WARN) {
        g_warnings.push_back(text);
    }
}

void host_fail(openrac_mod*, const char* reason) {
    g_failed = reason;
}

int setting_bool(openrac_mod*, const char* key) {
    const auto it = g_bools.find(key);
    return it == g_bools.end() ? 0 : it->second;
}

int64_t setting_int(openrac_mod*, const char*) {
    return 0;
}

double setting_float(openrac_mod*, const char*) {
    return 0.0;
}

const char* setting_string(openrac_mod*, const char* key) {
    const auto it = g_strings.find(key);
    return it == g_strings.end() ? "" : it->second.c_str();
}

int host_hook(
    openrac_mod*, const char* name, const char*, void* replacement, void** original
) {
    const std::string n = name;

    // A port missing this hook point: as rac2.h says of hooks added since it was last written by
    // hand, openrac_api.hook returns OPENRAC_HOOK_UNKNOWN (mod.hook turns that into a throw the
    // mod must catch, not a crash here).
    for (const std::string& refused : g_refuse_hooks) {
        if (n == refused) {
            return OPENRAC_HOOK_UNKNOWN;
        }
    }

    g_hooks.push_back({name, replacement});

    // Every hook point here but one takes a u32; Moby_PrisonPlumber_Update takes an i32 (the
    // same address, read the same way: both game-side functions just record it).
    if (n == "rac2.moby.prison_plumber.update") {
        *original = reinterpret_cast<void*>(&game_update_i32);
    } else if (
        n == "rac2.moby.endako_rescue.update" || n == "rac2.moby.tabora_wrench.update"
        || n == "rac2.moby.prison_wrench.init" || n == "rac2.moby.todano_trader.update"
        || n == "rac2.moby.prison_controller.update" || n == "rac2.moby.siberius_thief.update"
        || n == "rac2.moby.boldan_cutscene.update" || n == "rac2.moby.hypnomatic_part.update"
    ) {
        *original = reinterpret_cast<void*>(&game_update_u32);
    } else {
        return OPENRAC_HOOK_UNKNOWN;
    }

    return OPENRAC_HOOK_OK;
}

int host_on_frame(openrac_mod*, openrac_frame_fn fn, void* user) {
    g_frame = fn;
    g_frame_user = user;
    return OPENRAC_HOOK_OK;
}

int host_on_overlay(openrac_mod*, openrac_overlay_fn fn, void* user) {
    g_overlay_fn = fn;
    g_overlay_user = user;
    return OPENRAC_HOOK_OK;
}

openrac_gaddr identity(openrac_gaddr a) {
    return a;
}

int g_level = 3;

int host_loaded_level() {
    return g_level;
}

openrac_play_status g_play;

int host_play_status(openrac_play_status* out) {
    const std::uint32_t size = out->size;
    *out = g_play;
    out->size = size;
    return OPENRAC_HOOK_OK;
}

void* hook(const std::string& name) {
    for (const Taken& t : g_hooks) {
        if (t.name == name) {
            return t.replacement;
        }
    }

    return nullptr;
}

openrac_mod_load_fn g_load;
openrac_mod* g_handle;

openrac_api make_api(const char* game, const char* version) {
    openrac_api api;
    std::memset(&api, 0, sizeof api);
    api.size = sizeof api;
    api.api_major = OPENRAC_MOD_API_MAJOR;
    api.api_minor = OPENRAC_MOD_API_MINOR;
    api.game = game;
    api.version = version;
    api.openrac_version = "test";
    api.platform = "test";
    api.memory = g_mem;
    api.log = host_log;
    api.fail = host_fail;
    api.setting_bool = setting_bool;
    api.setting_int = setting_int;
    api.setting_float = setting_float;
    api.setting_string = setting_string;
    api.hook = host_hook;
    api.on_frame = host_on_frame;
    api.on_overlay = host_on_overlay;
    api.relocate_data = identity;
    api.loaded_level = host_loaded_level;
    api.play_status = host_play_status;
    return api;
}

bool load_with(const char* game, const char* version) {
    g_hooks.clear();
    g_warnings.clear();
    g_failed.clear();
    g_frame = nullptr;
    g_overlay_fn = nullptr;
    static openrac_api kept;
    kept = make_api(game, version);
    return g_load(&kept, g_handle) == 0;
}

// ---- A fake overlay: project every point onto its own x, y (its first two coordinates, scaled),
// always in front of the camera and on the picture; records every rect and text drawn. ----

struct Drawn {
    std::string kind;  // "rect" or "text"
    float x, y, w_or_height;
    std::uint32_t colour;
    std::string text;
};

std::vector<Drawn> g_drawn;

int overlay_project(void*, const float world[3], float* sx, float* sy) {
    *sx = world[0];
    *sy = world[1];
    return 1;
}

void overlay_rect(void*, float x, float y, float w, float h, std::uint32_t colour) {
    (void)h;
    g_drawn.push_back({"rect", x, y, w, colour, ""});
}

void overlay_text(void*, float x, float y, float height, std::uint32_t colour, const char* text) {
    g_drawn.push_back({"text", x, y, height, colour, text});
}

float g_fade_result = 1.0f;

float overlay_fade(void*, float, float, float) {
    return g_fade_result;
}

float overlay_text_width(void*, float height, const char*) {
    return height * 7.0f;
}

// Runs the mod's overlay callback with a fake, fully-populated overlay.
void run_overlay() {
    CHECK(g_overlay_fn != nullptr);
    g_drawn.clear();
    openrac_overlay overlay;
    std::memset(&overlay, 0, sizeof overlay);
    overlay.size = sizeof overlay;
    overlay.project = overlay_project;
    overlay.rect = overlay_rect;
    overlay.text = overlay_text;
    overlay.fade = overlay_fade;
    overlay.text_width = overlay_text_width;
    g_overlay_fn(g_overlay_user, &overlay);
}

bool any_drawn() {
    return !g_drawn.empty();
}

}  // namespace

int main(int argc, char** argv) {
    CHECK(argc == 2);
    void* lib = open_library(argv[1]);
    CHECK(lib != nullptr);
    auto query = (openrac_mod_query_fn)symbol(lib, OPENRAC_MOD_QUERY);
    g_load = (openrac_mod_load_fn)symbol(lib, OPENRAC_MOD_LOAD);
    CHECK(query != nullptr && g_load != nullptr);
    openrac_mod_info info;
    std::memset(&info, 0, sizeof info);
    info.size = sizeof info;
    query(&info);
    CHECK(std::strcmp(info.id, "platinum-finder") == 0);
    g_mem = static_cast<std::uint8_t*>(std::calloc(1, kMemory));
    CHECK(g_mem != nullptr);
    g_handle = reinterpret_cast<openrac_mod*>(&info);
    g_play.size = sizeof g_play;
    g_play.phase = OPENRAC_PLAY_PLAYING;
    g_play.level = 3;
    g_play.loads = 1;

    // An unknown game, and an unknown Going Commando disc: refused, before any hook.
    CHECK(!load_with("rac1", "pal") && !g_failed.empty() && g_hooks.empty());
    CHECK(!load_with("rac2", "jp") && !g_failed.empty() && g_hooks.empty());

    for (const char* version : {"ntsc", "pal", "ntsc2"}) {
        std::printf("--- disc %s\n", version);
        g_bools.clear();
        g_strings.clear();
        std::memset(g_mem, 0, kMemory);
        CHECK(load_with("rac2", version) && g_failed.empty());
        CHECK(g_hooks.size() == 9);
        CHECK(
            hook("rac2.moby.endako_rescue.update") && hook("rac2.moby.tabora_wrench.update")
            && hook("rac2.moby.prison_wrench.init") && hook("rac2.moby.todano_trader.update")
            && hook("rac2.moby.prison_plumber.update")
            && hook("rac2.moby.prison_controller.update")
            && hook("rac2.moby.siberius_thief.update") && hook("rac2.moby.boldan_cutscene.update")
            && hook("rac2.moby.hypnomatic_part.update")
        );

        const platinum_finder::Disc& disc = [&]() -> const platinum_finder::Disc& {
            for (const auto& d : platinum_finder::kDiscs) {
                if (std::strcmp(version, d.version) == 0) {
                    return d;
                }
            }
            std::abort();
        }();

        // Ratchet at the world's origin.
        put_position(disc.hero + platinum_finder::kHeroPosition, 0.0f, 0.0f, 0.0f);

        // Nothing seen yet: a frame draws no marker at all.
        run_overlay();
        CHECK(!any_drawn());

        // Tabora's controller hands us a moby 5 units away (within the default 20m radius); the
        // original still runs, taking the same address.
        constexpr std::uint32_t kMobyAddr = 0x00300000u;
        put_position(kMobyAddr + platinum_finder::kMobyPosition, 5.0f, 0.0f, 0.0f);
        g_calls_u32.clear();
        reinterpret_cast<void (*)(std::uint32_t)>(hook("rac2.moby.tabora_wrench.update"))(
            kMobyAddr
        );
        CHECK(g_calls_u32.size() == 1 && g_calls_u32[0] == kMobyAddr);

        // Now a marker (the small square, by its own size, not the label's backing plate) and a
        // label are drawn, the marker centred on the moby's own place (x, y are a rect's top
        // left).
        run_overlay();
        CHECK(any_drawn());
        bool mark_at_moby = false, text_seen = false;

        for (const Drawn& d : g_drawn) {
            if (d.kind == "rect" && d.w_or_height < 7.5f) {
                const float centre = d.x + d.w_or_height / 2;
                mark_at_moby = centre > 4.5f && centre < 5.5f;
            }

            if (d.kind == "text" && d.text == "Platinum Bolt") {
                text_seen = true;
            }
        }

        CHECK(mark_at_moby && text_seen);

        // Moved far outside the radius: nothing drawn, though it is still "seen".
        put_position(disc.hero + platinum_finder::kHeroPosition, 500.0f, 0.0f, 0.0f);
        run_overlay();
        CHECK(!any_drawn());
        put_position(disc.hero + platinum_finder::kHeroPosition, 0.0f, 0.0f, 0.0f);

        // Moby_PrisonPlumber_Update takes an i32, the same address; also found and drawn.
        constexpr std::uint32_t kPlumberAddr = 0x00310000u;
        put_position(kPlumberAddr + platinum_finder::kMobyPosition, 2.0f, 0.0f, 0.0f);
        g_calls_i32.clear();
        reinterpret_cast<void (*)(std::int32_t)>(hook("rac2.moby.prison_plumber.update"))(
            static_cast<std::int32_t>(kPlumberAddr)
        );
        CHECK(g_calls_i32.size() == 1 && g_calls_i32[0] == static_cast<std::int32_t>(kPlumberAddr));
        run_overlay();
        CHECK(g_drawn.size() >= 4);  // Tabora's rect + text, and the plumber's

        // A level change forgets every spot: nothing more is drawn until a hook finds one again.
        g_play.loads = 2;
        g_frame(g_frame_user);
        run_overlay();
        CHECK(!any_drawn());
    }

    // The radius setting: Tabora's at 30 units shows at the 40m step, not at the default 20m.
    g_bools.clear();
    g_strings = {{"radius", "40"}};
    std::memset(g_mem, 0, kMemory);
    CHECK(load_with("rac2", "ntsc2"));
    const platinum_finder::Disc& ntsc2 = platinum_finder::kDiscs[2];
    put_position(ntsc2.hero + platinum_finder::kHeroPosition, 0.0f, 0.0f, 0.0f);
    constexpr std::uint32_t kFarAddr = 0x00320000u;
    put_position(kFarAddr + platinum_finder::kMobyPosition, 30.0f, 0.0f, 0.0f);
    reinterpret_cast<void (*)(std::uint32_t)>(hook("rac2.moby.todano_trader.update"))(kFarAddr);
    run_overlay();
    CHECK(any_drawn());

    // A port missing one story controller (OPENRAC_HOOK_UNKNOWN, as an older OpenRAC build, or
    // one where only this one was never bound, would return): the mod still loads, still takes
    // the other eight, warns once naming the missing planet, and still draws for a planet it did
    // keep.
    g_bools.clear();
    g_strings.clear();
    g_refuse_hooks = {"rac2.moby.siberius_thief.update"};
    std::memset(g_mem, 0, kMemory);
    CHECK(load_with("rac2", "ntsc2") && g_failed.empty());
    CHECK(g_hooks.size() == 8);
    CHECK(hook("rac2.moby.siberius_thief.update") == nullptr);
    CHECK(hook("rac2.moby.tabora_wrench.update") != nullptr);
    bool warned_siberius = false;
    for (const std::string& w : g_warnings) {
        if (w.find("Siberius") != std::string::npos) {
            warned_siberius = true;
        }
    }
    CHECK(warned_siberius);
    {
        const platinum_finder::Disc& disc = platinum_finder::kDiscs[2];
        put_position(disc.hero + platinum_finder::kHeroPosition, 0.0f, 0.0f, 0.0f);
        constexpr std::uint32_t kAddr = 0x00330000u;
        put_position(kAddr + platinum_finder::kMobyPosition, 3.0f, 0.0f, 0.0f);
        reinterpret_cast<void (*)(std::uint32_t)>(hook("rac2.moby.tabora_wrench.update"))(kAddr);
        run_overlay();
        CHECK(any_drawn());
    }

    // A port with none of the nine: the mod still loads (nothing to crash the launcher over),
    // warns that no marker can ever be drawn, and draws nothing.
    g_bools.clear();
    g_strings.clear();
    g_refuse_hooks = {
        "rac2.moby.endako_rescue.update", "rac2.moby.tabora_wrench.update",
        "rac2.moby.prison_wrench.init", "rac2.moby.todano_trader.update",
        "rac2.moby.prison_plumber.update", "rac2.moby.prison_controller.update",
        "rac2.moby.siberius_thief.update", "rac2.moby.boldan_cutscene.update",
        "rac2.moby.hypnomatic_part.update",
    };
    std::memset(g_mem, 0, kMemory);
    CHECK(load_with("rac2", "ntsc2") && g_failed.empty());
    CHECK(g_hooks.empty());
    bool warned_none = false;
    for (const std::string& w : g_warnings) {
        if (w.find("no story controller hook") != std::string::npos) {
            warned_none = true;
        }
    }
    CHECK(warned_none);
    run_overlay();
    CHECK(!any_drawn());
    g_refuse_hooks.clear();

    std::printf("platinum-finder load test: ok\n");
    return 0;
}
