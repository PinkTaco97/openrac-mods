// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// What platinum-finder uses of Going Commando's memory on each disc OpenRAC plays
// (games/rac2/game.json "versions": ntsc = USA v1.01, pal = PAL, ntsc2 = USA v2.00 Greatest Hits).
// None of these are guessed: the hero address is the same global every other rac2 mod in this
// repository uses (cheats/src/rac2/discs.h, difficulty-mod/src/rac2/discs.h, ng-plus-plus's and
// item-randomizer's), and his position's offset from it (kHeroPosition) is ng-plus-plus's own
// kHeroPosition (its src/test_setup.cpp), which matches OpenRAC's own port source
// (port/game/rac2/host/play.c's comment: "the hero's fields are read from his record's base,
// which is g_heroPos less 0x80").
#pragma once

#include <cstdint>

namespace platinum_finder {

struct Disc {
    // openrac_api.version
    const char* version;

    // The hero record (D_00189E20 on NTSC-U): his fields are kHero*'s below it.
    std::uint32_t hero;
};

inline constexpr Disc kDiscs[] = {
    {"ntsc", 0x00189E20u},
    {"pal", 0x00189EA0u},
    {"ntsc2", 0x00189E20u},
};

// The hero record's own position, f32[3] (ng-plus-plus's kHeroPosition).
inline constexpr std::uint32_t kHeroPosition = 0x80u;

// Any moby's own position, f32[3] (OpenRAC's own MOBY_POS: port/game/rac2/host/enemy_copies.c).
// The nine story-controller hooks below hand us a moby's raw address directly; this is how its
// position is read from it, the same way the port itself fills openrac_moby.position for
// openrac_api.moby_list.
inline constexpr std::uint32_t kMobyPosition = 0x10u;

}  // namespace platinum_finder
