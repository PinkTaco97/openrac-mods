# Platinum Finder

Going Commando only. While you are near a platinum bolt's reward, a small marker and a label show
where it is, through anything between it and the camera: a wall, a crate, a hull.

With the mod off, the game is the PlayStation 2 game.

## Why only nine of the forty

Going Commando's forty platinum bolts, spent on Slim Cognito's weapon mods at the Ship Shack, are
not one object this mod could find the way a gold bolt is found: a single class placed in a level,
scanned for with `moby_list`. Nine of them are each the reward of a planet's own story controller
(a rescue, a wrench puzzle, a trader, a prison mechanism, a thief chase, a cutscene, a part
pickup), and OpenRAC names each of those nine its own hook point
([docs/port/MODS.md](https://github.com/OpenRAC/OpenRAC/blob/master/docs/port/MODS.md), section
4). This mod takes each of those nine, purely to read the position of the moby it is handed
(never changing what the hook does), and marks it while you are near:

| Planet | Controller |
|---|---|
| Endako | the rescue that returns Clank and the Swingshot |
| Tabora | the wrench controller |
| Aranos Prison | the wrench pickup, and separately the plumber and the controller (three) |
| Todano | the trader |
| Siberius | the thief sequence |
| Boldan | the cutscene trigger |
| Damosel | the Hypnomatic part pickup |

The other platinum bolts are plain pickups with no story around them, so Going Commando (and
OpenRAC) have no story-controller hook point for them to be found by. This mod does not guess a
moby class for them: without one, it leaves them unmarked rather than mark the wrong thing or
nothing at all. If you know theirs, that is the one thing missing to mark every one of the forty;
see "How it works" below for what a mark needs.

## Playing

Install it from the launcher's **Mods** tab (**Add from a link**:
`https://github.com/OpenRAC/openrac-mods`), switch it on and play Going Commando. Walk within the
marker radius (a setting, 10 to 80 metres, 20 by default) of one of the nine above and its marker
and a "Platinum Bolt" label appear over it; walk away and they fade out. Once you have taken that
platinum bolt its controller no longer hands this mod a moby, so nothing more is drawn there.

The settings:

| Setting | Default | |
|---|---|---|
| Marker radius | 20m | How close counts as "nearby" |
| Detailed log | off | For bug reports: a line in the game's log the first time each of the nine is found |

## How it works

Each of the nine story controllers is its own hook point; this mod's replacement reads the moby
it is handed and calls the original unchanged, so nothing about the controller, the puzzle or the
reward is touched:

| Planet | Hook point |
|---|---|
| Endako | `rac2.moby.endako_rescue.update` (`Moby_EndakoRescue_Update`) |
| Tabora | `rac2.moby.tabora_wrench.update` (`Moby_TaboraWrench_Update`) |
| Aranos Prison (the wrench) | `rac2.moby.prison_wrench.init` (`Moby_PrisonWrench_Init`) |
| Todano | `rac2.moby.todano_trader.update` (`Moby_TodanoTrader_Update`) |
| Aranos Prison (the plumber) | `rac2.moby.prison_plumber.update` (`Moby_PrisonPlumber_Update`) |
| Aranos Prison (the controller) | `rac2.moby.prison_controller.update` (`Moby_PrisonController_Update`) |
| Siberius | `rac2.moby.siberius_thief.update` (`Moby_SiberiusThief_Update`) |
| Boldan | `rac2.moby.boldan_cutscene.update` (`Moby_BoldanCutscene_Update`) |
| Damosel | `rac2.moby.hypnomatic_part.update` (`Moby_HypnomaticPart_Update`) |

A moby's own position (`discs.h`'s `kMobyPosition`, +0x10) is the same offset the port itself
reads to fill `openrac_api.moby_list`'s position
(OpenRAC's own `port/game/rac2/host/enemy_copies.c` and `play.c`); Ratchet's own position
(`kHeroPosition`, +0x80 from the same `hero` global every other rac2 mod here uses) is
ng-plus-plus's own `kHeroPosition`, which matches the same math OpenRAC's `play.c` gives for
`g_heroPos`. Nothing here is guessed.

The marker itself is OpenRAC's overlay (`on_overlay`, interface 1.14): called once a frame to
draw over the finished picture, after the level and the game's own 2D, the same way
[multiplayer](../multiplayer/README.md)'s name tags are drawn
(`multiplayer/src/nametags.cpp`). Unlike a name tag, this mod does not ask whether a wall stands
between the camera and the moby (a name tag goes dim there on purpose: a platinum bolt's reward
should not). The marker fades in over the second half of the radius, the same way a name tag
fades with distance, and keeps inside the picture's edges the way a name tag's label does.

Each of the nine is forgotten (and its marker stops, however near you still are) when the level
changes: a planet's controller found on the disc you left should not still show "nearby" wherever
you load next.

Each of the nine is taken on its own: all nine are hook points added to
[rac2.h](https://github.com/OpenRAC/OpenRAC/blob/master/sdk/bindings) since it was last written by
hand, so a port that does not bind one of them returns `OPENRAC_HOOK_UNKNOWN` for it, same as
`PlatinumBolts_CountTotal` in the [cheats](../cheats/README.md) mod. If your OpenRAC build is
missing one, the mod still loads and still marks the other eight; the log says which planet lost
its marker and why. If your build is missing all nine, the mod still loads, says so once in the
log, and marks nothing — that is the one case where the fix is a newer OpenRAC build, not this
mod.

## Building

As every native mod here (the repository's [README](../README.md#building)). `platinum_finder_load`
takes the nine hook points against a host and game memory of its own, checks a moby's position is
read correctly from each, that the marker is drawn only within the radius and fades near its
edge, that a level change forgets what it found, and that a port missing one hook point (or all
nine) still loads the mod, marking what it still can.
