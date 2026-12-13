// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Platinum Finder (README.md): a marker over a platinum bolt's own reward moby, through anything
// between it and the camera, while Ratchet is near it. Going Commando's 40 platinum bolts are not
// one placed, walk-up-and-grab object this mod could find by its class the way a gold bolt is:
// nine of them are each the reward of a planet's own story controller (a rescue, a wrench puzzle,
// a trader, a prison mechanism, a thief chase, a cutscene, a part pickup), named as its own hook
// point (docs/port/MODS.md, section 4); this mod takes each of those nine, purely to read the
// position of the moby it is handed, never changing what it does. The other platinum bolts (plain
// pickups with no story around them) have no hook point of their own to be found by, so this mod
// does not mark them; README.md names which nine planets it covers.
//
// The marker is OpenRAC's own overlay (on_overlay, interface 1.14): drawn over the finished
// picture after the level, as multiplayer's name tags are (multiplayer/src/nametags.cpp), so a
// wall between the camera and the moby does not hide it, the way a wall would in the game's own
// render. Ratchet's own position, to tell "nearby" from far, is his hero record's (discs.h's
// kHeroPosition); a story controller's moby position is read the same way the port itself fills
// it for openrac_api.moby_list (discs.h's kMobyPosition).
#include "discs.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "openrac/games/rac2.hpp"
#include "openrac/mod.hpp"

namespace {

using openrac::gaddr;
using namespace platinum_finder;

// The radius steps (the level's units, metres, as multiplayer's name tags are): how close counts
// as "nearby". No step as generous as the other mods' x100-style multipliers: a radius that reaches
// across a whole room stops being a hint and starts being a map marker.
constexpr std::array<float, 4> kRadiusSteps = {10.0f, 20.0f, 40.0f, 80.0f};

// The marker's own look: a small bright square (platinum: "a cool white metal", moby_material's
// own words for OPENRAC_MOBY_MATERIAL_PLATINUM) with a label above it, faded by distance the way
// a name tag is.
constexpr std::uint32_t kMarkColour = 0xF0F0FFFFu;
constexpr std::uint32_t kTextColour = 0xF8F8FFFFu;
constexpr std::uint32_t kBackColour = 0x000000A0u;
constexpr float kMarkSize = 7.0f;
constexpr float kTextHeight = 9.0f;
constexpr float kMargin = 2.0f;
constexpr float kPictureWidth = 512.0f;
const char* const kLabel = "Platinum Bolt";

openrac::Mod* s_mod;
const Disc* s_disc;
bool s_trace;
float s_radius = kRadiusSteps[1];  // x20, the default
std::uint32_t s_shown_loads;

void trace(const std::string& text) {
    if (s_trace) {
        s_mod->info(text);
    }
}

// One platinum bolt's story controller: its planet (for the log), and the moby position the last
// call to its hook left, once any call has come (seen).
struct Spot {
    const char* planet;
    float position[3];
    bool seen;
};

enum SpotIndex : std::size_t {
    SPOT_ENDAKO = 0,
    SPOT_TABORA,
    SPOT_ARANOS_WRENCH,
    SPOT_TODANO,
    SPOT_ARANOS_PLUMBER,
    SPOT_ARANOS_CONTROLLER,
    SPOT_SIBERIUS,
    SPOT_BOLDAN,
    SPOT_DAMOSEL,
    SPOT_COUNT,
};

std::array<Spot, SPOT_COUNT> s_spots = {{
    {"Endako", {0, 0, 0}, false},
    {"Tabora", {0, 0, 0}, false},
    {"Aranos Prison (the wrench)", {0, 0, 0}, false},
    {"Todano", {0, 0, 0}, false},
    {"Aranos Prison (the plumber)", {0, 0, 0}, false},
    {"Aranos Prison (the controller)", {0, 0, 0}, false},
    {"Siberius", {0, 0, 0}, false},
    {"Boldan", {0, 0, 0}, false},
    {"Damosel", {0, 0, 0}, false},
}};

// Reads `moby`'s own position (discs.h's kMobyPosition) into spot `index`.
void note(std::size_t index, std::uint32_t moby) {
    if (moby == 0) {
        return;
    }

    const openrac::Memory memory = s_mod->memory();
    Spot& spot = s_spots[index];

    for (int i = 0; i < 3; ++i) {
        spot.position[i] =
            memory.read<float>(static_cast<gaddr>(moby) + kMobyPosition + 4u * static_cast<std::uint32_t>(i));
    }

    if (!spot.seen) {
        spot.seen = true;
        trace(std::string("found: ") + spot.planet);
    }
}

// Every spot forgotten when the level changes (a new one, or the same made again): a planet's
// controller, found on a disc we left, is not still "nearby" on whatever planet we load next.
void forget_on_new_level() {
    const std::uint32_t loads = s_mod->has_play() ? s_mod->play_status().loads : 0u;

    if (loads == s_shown_loads) {
        return;
    }

    for (Spot& spot : s_spots) {
        spot.seen = false;
    }

    s_shown_loads = loads;
}

// Returns `colour` (0xRRGGBBAA) with its alpha scaled by `a` (0 to 1), as multiplayer's name tags
// fade theirs.
std::uint32_t faded(std::uint32_t colour, float a) {
    const float alpha = static_cast<float>(colour & 0xFFu) * (a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a);
    return (colour & 0xFFFFFF00u) | static_cast<std::uint32_t>(alpha);
}

// Draws one spot's marker and label, centred on its projected place, if it is near enough and on
// the picture; `overlay`'s own project does not know about the level's walls, so neither does
// this.
void draw_spot(const openrac_overlay& overlay, const Spot& spot, const float hero[3]) {
    if (!spot.seen) {
        return;
    }

    const float dx = spot.position[0] - hero[0];
    const float dy = spot.position[1] - hero[1];
    const float dz = spot.position[2] - hero[2];
    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);

    if (distance > s_radius) {
        return;
    }

    float x = 0.0f;
    float y = 0.0f;

    // Behind the camera, or off the picture: nothing to draw.
    if (!overlay.project(overlay.context, spot.position, &x, &y)) {
        return;
    }

    // Full strength up close, fading out over the second half of the radius.
    const float shown = overlay.fade(overlay.context, distance, s_radius * 0.5f, s_radius);

    if (shown <= 0.004f) {
        return;
    }

    overlay.rect(
        overlay.context, x - kMarkSize / 2, y - kMarkSize / 2, kMarkSize, kMarkSize,
        faded(kMarkColour, shown)
    );

    const float width = overlay.text_width(overlay.context, kTextHeight, kLabel);
    const float left = std::max(
        kMargin, std::min(x - width / 2, kPictureWidth - width - kMargin)
    );
    const float top = y - kMarkSize / 2 - kTextHeight - kMargin;

    overlay.rect(
        overlay.context, left - kMargin, top - kMargin, width + 2 * kMargin,
        kTextHeight + 2 * kMargin, faded(kBackColour, shown)
    );
    overlay.text(overlay.context, left, top, kTextHeight, faded(kTextColour, shown), kLabel);
}

void draw(void*, const openrac_overlay* overlay) {
    // project, rect, text, fade and text_width are all from interface 1.14, the same the mod's
    // on_overlay() call itself needs (mod.hpp's has_overlay); sized only that far, not the whole,
    // newer struct (phase, set_blend and the 1.41 image calls this mod never reads).
    if (overlay == nullptr
        || overlay->size < offsetof(openrac_overlay, text_width) + sizeof(overlay->text_width)
        || overlay->project == nullptr || overlay->rect == nullptr || overlay->text == nullptr
        || overlay->fade == nullptr || overlay->text_width == nullptr) {
        return;
    }

    const gaddr hero_addr = s_mod->relocate(s_disc->hero);

    if (hero_addr == 0) {
        return;
    }

    const openrac::Memory memory = s_mod->memory();
    float hero[3];

    for (int i = 0; i < 3; ++i) {
        hero[i] = memory.read<float>(hero_addr + kHeroPosition + 4u * static_cast<std::uint32_t>(i));
    }

    for (const Spot& spot : s_spots) {
        draw_spot(*overlay, spot, hero);
    }
}

void find_disc(openrac::Mod& mod) {
    s_disc = nullptr;

    for (const auto& disc : kDiscs) {
        if (mod.version() == disc.version) {
            s_disc = &disc;
        }
    }

    if (s_disc == nullptr) {
        throw openrac::Error(
            "platinum-finder knows Going Commando's USA v1.01, PAL and USA v2.00 discs, not "
            + std::string(mod.version())
        );
    }
}

// Returns the step of kRadiusSteps the manifest's choice `text` ("10" ... "80") names, the second
// step (x20) for any other text.
float parse_radius(const std::string& text) {
    for (float step : kRadiusSteps) {
        if (text == std::to_string(static_cast<int>(step))) {
            return step;
        }
    }

    return kRadiusSteps[1];
}

void load(openrac::Mod& mod) {
    if (mod.game() != "rac2") {
        throw openrac::Error("platinum-finder is for Going Commando (rac2), not " + std::string(mod.game()));
    }

    s_mod = &mod;
    find_disc(mod);
    s_radius = parse_radius(mod.setting<std::string>("radius"));
    s_trace = mod.setting<bool>("trace");
    s_shown_loads = 0;

    for (Spot& spot : s_spots) {
        spot.seen = false;
    }

    // Each of the nine is one of rac2.h's "hook points added since this header was last written
    // by hand": "on a port that lacks one, openrac_api.hook returns OPENRAC_HOOK_UNKNOWN", which
    // mod.hook throws on. Each is taken on its own, so a port missing one (an older OpenRAC, or
    // one where that particular story controller was never bound) still marks the other eight,
    // rather than this mod refusing to load at all. Each hook only reads the moby it is handed;
    // the original always runs, unchanged.
    int taken = 0;

    const auto take = [&](const char* planet, auto fn) {
        try {
            fn();
            ++taken;
        } catch (const openrac::Error& e) {
            mod.warn(
                std::string("no marker for ") + planet + "'s platinum bolt (" + e.what()
                + "): the other eight still work"
            );
        }
    };

    take("Endako", [&] {
        mod.hook<openrac::rac2::Moby_EndakoRescue_Update>([](auto original, std::uint32_t moby) {
            note(SPOT_ENDAKO, moby);
            original(moby);
        });
    });
    take("Tabora", [&] {
        mod.hook<openrac::rac2::Moby_TaboraWrench_Update>([](auto original, std::uint32_t moby) {
            note(SPOT_TABORA, moby);
            original(moby);
        });
    });
    take("Aranos Prison (the wrench)", [&] {
        mod.hook<openrac::rac2::Moby_PrisonWrench_Init>([](auto original, std::uint32_t moby) {
            note(SPOT_ARANOS_WRENCH, moby);
            original(moby);
        });
    });
    take("Todano", [&] {
        mod.hook<openrac::rac2::Moby_TodanoTrader_Update>([](auto original, std::uint32_t moby) {
            note(SPOT_TODANO, moby);
            original(moby);
        });
    });
    take("Aranos Prison (the plumber)", [&] {
        mod.hook<openrac::rac2::Moby_PrisonPlumber_Update>([](auto original, std::int32_t moby) {
            note(SPOT_ARANOS_PLUMBER, static_cast<std::uint32_t>(moby));
            original(moby);
        });
    });
    take("Aranos Prison (the controller)", [&] {
        mod.hook<openrac::rac2::Moby_PrisonController_Update>(
            [](auto original, std::uint32_t moby) {
                note(SPOT_ARANOS_CONTROLLER, moby);
                original(moby);
            }
        );
    });
    take("Siberius", [&] {
        mod.hook<openrac::rac2::Moby_SiberiusThief_Update>([](auto original, std::uint32_t moby) {
            note(SPOT_SIBERIUS, moby);
            original(moby);
        });
    });
    take("Boldan", [&] {
        mod.hook<openrac::rac2::Moby_BoldanCutscene_Update>([](auto original, std::uint32_t moby) {
            note(SPOT_BOLDAN, moby);
            original(moby);
        });
    });
    take("Damosel", [&] {
        mod.hook<openrac::rac2::Moby_HypnomaticPart_Update>([](auto original, std::uint32_t moby) {
            note(SPOT_DAMOSEL, moby);
            original(moby);
        });
    });

    if (taken == 0) {
        mod.warn("no story controller hook on this OpenRAC: no marker will ever be drawn");
    }

    mod.on_frame([] { forget_on_new_level(); });

    if (!mod.on_overlay(draw)) {
        mod.warn("this OpenRAC has no overlay (interface 1.14 or later needed): no marker is drawn");
    }

    mod.info(
        "platinum-finder ready (Going Commando, " + std::string(s_disc->version)
        + "): marking nine of the forty within " + std::to_string(static_cast<int>(s_radius))
        + "m"
    );
}

}  // namespace

OPENRAC_MOD_CPP("platinum-finder", "0.1.1", load)
