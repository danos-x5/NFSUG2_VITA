# Need for Speed Underground 2 for the PS Vita

A fan project that enables you to play your own PC copy of Need For Speed Underground 2 (Version 1.2) on your PS VITA. This is not the game files for Need For Speed Underground 2. You must provide your own legally obtained copy of the game. This project provides a compatibility layer along with performance optimisations to allow the PC version of the game to run on a PS VITA system.

[Install](#install) · [Controls](#controls) · [Settings](#settings) · [Report Bug](../../issues)

> **Playtest.** The game is playable in all aspects. The entire career mode is working, and the framerate is good in most scenes.
> Expect rough edges.

## Requirements

- Need for Speed Underground 2 for PC, installed (your own copy). The whole game folder is needed, about 1.7 GB.
- The port is only tested with the US Version 1.2 `SPEED2.EXE`, the one with SHA-256
  `f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`, and carries what it needs from it. The Vita
  does not need your `SPEED2.EXE`: a copy in the game folder is not used, whatever its version. See [Mods](#mods).
- PS Vita with HENkaku / Ensō and [VitaShell](https://github.com/TheOfficialFloW/VitaShell)
- About 2.5 GB free on the memory card
- Only if you build the VPK yourself instead of downloading it: a Mac with Apple silicon or an x86-64 Windows PC
  (see [Build](#build)). These are the two kinds of computer the build is tested on.
- [PSVshell](https://github.com/Electry/PSVshell) is optional but recommended in this playtest state: overclocking
  the CPU to 500 MHz with it increases performance.
- [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker) is optional but recommended: it lets the port use the Vita's fourth
  CPU core.

The port sets the Vita's CPU and GPU clocks itself, so the game runs without an overclocking plugin.

## Install

1. Download `NFSU2VITA.vpk` from the [Releases](../../releases) page. You can also build it yourself from your game
   folder (see [Build](#build)).
2. Copy `NFSU2VITA.vpk` to the Vita and install it with VitaShell.
3. On your computer, open the game folder (the one with `GLOBAL`, `CARS` and `TRACKS`) and copy **everything inside
   it**, every file and folder including `MOVIES`, to `ux0:data/NeedForSpeedUnderground2/` (VitaShell's FTP or USB
   mode works). `GLOBAL` must end up at `ux0:data/NeedForSpeedUnderground2/GLOBAL`, not in a subfolder.
   `SPEED2.EXE` is not needed on the Vita; copying it does no harm.
   The shorter `ux0:data/NFSU2/` works too; it is used only when `ux0:data/NeedForSpeedUnderground2/` does not exist.
   The paths below are for the long name.
4. Start the game from the home screen.

If the game closes right away, `ux0:data/NeedForSpeedUnderground2/NeedForSpeedUnderground2.log` says what is missing.

Your career is saved in `ux0:data/NeedForSpeedUnderground2/save/`. Copy that folder to back it up.
`online_identity.txt` in the game folder holds the key made from your nfsu2.xyz passphrase, and the passphrase is
`revived_passphrase` in `NeedForSpeedUnderground2.cfg`: don't share either.

### Icon and LiveArea images

The downloadable VPK has the game's logo on its icon and LiveArea start button. The images in this repository are
plain ones with the game's name as text; a script makes the logo ones from your own game files. It needs only
[Python 3](https://www.python.org/downloads/) and a copy of this repository.

If you build the VPK yourself, `tools/build.py` makes the logo images from your game folder as part of the build.
To put them on a VPK that has plain ones, without building again:

```sh
python3 -I tools/vita/livearea_art.py "<game folder>" --vpk NFSU2VITA.vpk
```

```sh
python3 -I tools/vita/livearea_art.py --images "<your folder>" --vpk NFSU2VITA.vpk
```

### PC save files

Save files from the PC game work. On the PC each profile is a folder named after the profile, in
`%LocalAppData%\NFS Underground 2\`. Copy that folder, with the file inside it, to

```
ux0:data/NeedForSpeedUnderground2/save/NFS Underground 2/<profile name>/
```

so a profile called `Player` ends up as `ux0:data/NeedForSpeedUnderground2/save/NFS Underground 2/Player/Player`. 

### Movies

The game's movies are the `.vp6` files in its `MOVIES` folder, and the port needs them there. On their own they
are decoded in software. Converted `.mp4` files beside them are optional and faster; `movies=vp6preferred` (the default) uses them when present, `movies=vp6only` always decodes the `.vp6`.

## Controls

The Vita appears to the game as a PlayStation 2 controller. Control Type 1, the default, is shown below; change the
controls in the game's Options > Controls (Joypad Configuration). Text fields, such as a profile name, open the Vita
keyboard, the touch screen taps menu items like a mouse click.

The touch screen is also used in Career free roam to handle Enter Race / Shop, and opening the World map, SMS and Career statistics menus.

![Control Type 1 on the Joypad Configuration screen](images/controls/readme_controls_type1.png)

The rear touch pad is split into four quadrants: L2 and R2 at the top, L3 and R3 at the bottom. 

![Rear touch pad quadrants](images/controls/readme_rear_pad.png)

## Settings

### LiveArea: Mods, Settings, Check for updates

Start on the game's LiveArea starts the game; before it, the launcher checks for updates for a few seconds at most
(**Run startup update check**, see [Online tab](#online-tab)). When online play is not available it says why once,
with Start for the Online tab and Circle to play offline and never see it again. The LiveArea also has **Mods** (Settings opened on
its Mods tab), **Settings** (opened on its Config tab) and **Check for updates** (opened on its Update tab); these are the only ways to change the settings or to
update. Leaving one with Cancel returns to the LiveArea; Save starts the game. Close the game first: while it runs, the system brings the game to the front instead.
The updater is dormant for now: builds without `NFSU_UPDATER` (the default) have no **Check for updates**, no start-up
check and no Update tab, so the LiveArea has **Mods** and **Settings** alone.

The VPK holds two programs: `eboot.bin`, a small tools app with Settings and the updater, and `game.bin`, the game.

Settings has four tabs, switched with L and R: **Mods** for PC mod features (see [Mods tab](#mods-tab)),
**Config** for the port's own settings, every key of the settings file by group, **Online** and **Update** (see
[Updates](#updates)). Triangle shows or hides the dev settings (`dev_` keys and the Developer group) on Config, and the mod settings the port does not support yet on Mods; both start hidden.
Cancel (Circle) and Save and play (START) each ask first; then Cancel returns to the LiveArea and Save and play
saves and starts the game. While Save writes, the PS button is off.

### Online tab

A green tick or a red cross before the tab's name says whether online play is ready, from the unsaved changes on
the Mods and Config tabs too. The tab lists the changes online play needs (an update, mod values, mod downloads,
configuration values; the right stick scrolls a long list) or says **Ready for online play** with the US server's ping.

**Activate online capabilities** (Cross) makes the listed changes: it saves your unsaved changes, then downloads mod
files and sets the mod and configuration values. When an update is needed the list has only the update; after it
restarts the app, Settings carries on with whatever the new version needs. A failure says why and can be tried again.
It holds **Run startup update check** and **Online features** (off: every online feature is off, the game plays
offline). What online play needs comes with each build (`src/ug2/online_set.txt`); each update check saves the
oldest online version and set the latest release publishes. See [docs/online-capable.md](docs/online-capable.md).

### Mods tab

The manager's Mods tab switches PC mod features the port has rebuilt itself, grouped by the mod they come
from. Each feature keeps its setting in the mod's own settings file, shared with the PC game, so a PC mod
user's file works as it is. The game is vanilla by default: with no settings file a mod is off, and a key (or section)
missing from the file leaves the game as it is for that key, unlike the PC mod, which then uses its own default. Each
row's default is the value that leaves the game unchanged; six Extra Options keys have none (`[LapControllers]
Minimum`, `[OpponentControllers] Minimum`, `Maximum`, `MaximumLANPlayers`, `[Drift] MaximumMultiplier`, `[Gameplay]
StartingCash`), so their first choice is Vanilla, which leaves the key out of the file. Without the file, Save creates it with every key at that vanilla value except the ones you
changed; with an existing file only the changed keys are changed in place (Vanilla removes the key's line), every other
line left as it was. Numbers step with Left and Right within the mod's range, Square sets a row back to vanilla, and
holding Select does that for the whole tab.

A switch shows On only when the game will run it: the settings file has it on and the files it needs are there. With
files missing it shows Off, whatever the settings file says, and the file is left as it is.

The settings files are under the game folder, `ux0:data/NeedForSpeedUnderground2/`, and can be edited by hand.

| Entry | Settings file | Needs |
|-------|---------------|-------|
| ExtraOptions 5.1.0.1340 by ExOpts Team: EU Car Content | `scripts/NFSU2ExtraOptionsSettings.ini`, `UnlockRegionalCars = 1` in `[Gameplay]` | `CARS/CORSA` and `CARS/PEUGOT106`, each with `GEOMETRY.BIN`, `TEXTURES.BIN`, `VINYLS.BIN` and `PARTS_ANIMATIONS.bin`, copied from a European PC copy of the game; switching it on offers to download them from MediaFire, via nfsmods.xyz (119 MB free space), or unpacks your own `Regional US and EU Cars.zip` (below) |
| ExtraOptions 5.1.0.1340 by ExOpts Team: the options below | the same file, `[LapControllers]` `Minimum`, `Maximum`; `[OpponentControllers]` `Minimum`, `Maximum`, `KOEnabled`, `MaximumLANPlayers`; `[Drift]` `MaximumMultiplier`, `PlusSign`, `ShowWithoutMultiplying`, `HideNiftyDriftMessages`; `[Menu]` `ShowOutrun`, `ShowSubs`, `ShowSpecialVinyls`, `AnyTrackInAnyRaceMode`, `FreeRunTrackSelect`, `OutrunTrackSelect`; `[Gameplay]` `EnableHiddenCameraModes`, `RemoveRaceBarriers`, `RemoveLockedAreaBarriers`, `ShowPercentOn1LapRaces`, `StartingCash`, `UnlockAllThings`, `NeonBrightness` | nothing more |
| NFSU/NFSU2 Visual Reputation Remover 1.1 by thelink2012: Visual Rating Removal | `scripts/NFSU2VitaNoVisualRep.ini`, `RemoveVisualRep = 1` in `[NFSU2]`; the mod has no settings file, so the port's own | nothing more |
| Bayview Forever 0.2.9 by Broski280: one switch for the mod (off by default), then Virtual Garage, Endless Career (not used during an online session), Stage 6 Covers, Stage 6 Unique Parts, Racer AI Fixes with Disable Catch-Up, Respawn at Garage and every setting of those six | `scripts/BayviewForever.ini`, the PC mod's own file, plus the port's `Enabled = 1` in `[Vita]`, which the PC ignores. Unlike the other mods, a key the file leaves out takes the mod's shipped value, and Save's new file has the shipped values; nothing runs while `[Vita] Enabled` is off. Its drag steering, wheel, H-shifter, surround and particle fix keys are ignored, and so are its debug, log and test keys | nothing more; it keeps its own data in `BayviewForever/` in the game folder, as on the PC |
| Bayview's Best Car Pack 2.0.1 by moses: Lexus GS300, Honda Civic Si (EG6), Infiniti FX45, Chevrolet Corvette (C5), a switch each, and Initially Unlocked for all four (off: each unlocks with its career race, the Civic from the start) | `mods/bayview.ini` (the chosen cars, Initially Unlocked); the launcher installs every car pack's chosen cars together into `mods/carpacks` on Save | switching the first car on offers to download the pack from MediaFire, via nfsmods.xyz, or unpacks your own `Bayview's_Best_Car_Pack_v2.0.1.zip` (below); NFSU2 Unlimiter's Body Shop icons download in their own step first |
| Acura Integra Type-R (DC2) [Add-On] 1.1.5 by NFS2019: the car, and its own Initially Unlocked (off: it unlocks in Stage 4, with the Mitsubishi 3000GT) | `mods/integra_dc2.ini`; installed into `mods/carpacks` with the other car packs | switching the car on offers to download the pack from nfsmods.xyz, or unpacks your own `76164f-Integra_Type-R.rar` (below); Unlimiter's icons first, as above |
| Honda S2000 (AP1) [Add-On] 2.0.1 by NFS2019: the car, and its own Initially Unlocked (off: it unlocks in Stage 4, with the Mazda RX-8) | `mods/s2000_ap1.ini`; installed into `mods/carpacks` with the other car packs | switching the car on offers to download the pack from nfsmods.xyz, or unpacks your own `a7d7e3-S2K_ap1_v2.0.1.rar` (below); Unlimiter's icons first, as above |
| Nissan Silvia (S15) [Add-On] 1.0 by Darknes & MatiTheMudkip: the car, and its own Initially Unlocked (off: it unlocks in Stage 3, with the Toyota Supra) | `mods/silvia_s15.ini`; installed into `mods/carpacks` with the other car packs | switching the car on offers to download the pack from nfsmods.xyz, or unpacks your own `420489-Nissan_Silvia_Addon.rar` (below); Unlimiter's icons first, as above |

To install without the launcher's download, put the zip (or rar) in `mods/downloads/` in the game folder
(`ux0:data/NeedForSpeedUnderground2/mods/downloads/`, or `ux0:data/NFSU2/mods/downloads/`) and switch the mod on. Make the
folder yourself; the launcher only reads it and never changes or deletes anything there. The zip must be the MediaFire
one (nfsmods.xyz's own zips hold only a link), under its exact name, upper or lower case:

- EU Car Content: `Regional US and EU Cars.zip` or `Regional_US_and_EU_Cars.zip` (73 MB; the pack has no version).
- Bayview's Best Car Pack 2.0.1 by moses: `Bayview's_Best_Car_Pack_v2.0.1.zip` (72 MB).
- Acura Integra Type-R (DC2) [Add-On] 1.1.5 by NFS2019: `76164f-Integra_Type-R.rar` (40 MB), the file of its nfsmods.xyz page.
- Honda S2000 (AP1) [Add-On] 2.0.1 by NFS2019: `a7d7e3-S2K_ap1_v2.0.1.rar` (46 MB), the file of its nfsmods.xyz page.
- Nissan Silvia (S15) [Add-On] 1.0 by Darknes & MatiTheMudkip: `420489-Nissan_Silvia_Addon.rar` (24 MB), the file of its
  nfsmods.xyz page.
- NFSU2 Unlimiter 3.1.1.1337 by nlgxzef (its Body Shop icons, for mods that use it): `NFSU2.Unlimiter.v3.3.1.1337.zip`, the GitHub release (1.3 MB).

NFSU2 Unlimiter 3.1.1.1337 by nlgxzef has nothing on the Mods tab: its switches come only from a mod package's
settings file or one placed by hand as `scripts/NFSU2UnlimiterSettings.ini`. The game reads that file as the PC does,
and a key missing from it leaves the game as it is:

- `EnableExtraCustomization` in `[Main]` needs `scripts/UnlimiterData/_General.ini` and the cars' `<car>.ini`
  (`[BodyShop]`, `[Specialties]`), `_RimBrands.ini` for the rim brands, and car parts named as `_General.ini`
  describes. Its Body Shop icons come from its release zip (NFSU2 Unlimiter 3.1.1.1337 by nlgxzef, from
  GitHub), downloaded in their own step before any mod that brings `UnlimiterData`, or from
  `scripts/UnlimiterData/FrontEndTextures/*.dds` placed by hand. With it on, Extra Options' `NeonBrightness` has no effect (Unlimiter draws all neon at the game's
  brightness).
- `DisappearingWheelsFix` in `[Fixes]` draws every part cull zone of every car, so open-wheel add-on cars keep their
  wheels (more draws).
- `CabinNeonFix` in `[Fixes]` draws cabin neon parts from the mod's neon menu (Extra Customization with `CabinNeon` in
  `[Specialties]`, default 1); a missing cabin neon part counts as none, where the PC mod reads a null pointer.
- `FNGFix` in `[Fixes]` needs `scripts/UnlimiterData/_FNGFixes.ini` naming the menus and objects to clone.
- `ExpandMemoryPools` in `[Misc]` is not available on the Vita and is ignored. Its doubled pools need about 123 MB more
  than the game's 196 MB memory area.

underground2.net has the first four at 1 in its own file; the car packs' install (Bayview's Best and the three add-on
cars) has `DisappearingWheelsFix` at 0 and the other three at 1.

### Settings file

With nothing changed the game runs locked to 30 frames a second while driving and racing and at up to 60 in the menus,
garage, shops and loading screens, in widescreen, with the touch screen as a replacement for a mouse. `frame_rate` sets
the rate in game and `menu_frame_rate` the rate in the menus: 30, 60 or 0 (unlocked) each.

Two fixes from NFSU2 Extra Options are always on and have no setting: cracked glass and other car damage show
outside the crash camera too (DamageFix), and the Megalow performance shop shows its own scenery (MegalowPartsFix).
NFSU2 Unlimiter 3.1.1.1337's car capacity fixes are always on; they change nothing until added cars exist. So are
its four per-car render settings, `LinkLicensePlateToTrunk`, `ShowTrunkUnderInFE`, `RemoveCentreBrakeWithCustomSpoiler`
and `HasSunroof` in `[CarRenderInfo]` of `scripts/UnlimiterData/<car>.ini`: a car without the file or the key keeps the game's own value.
While `scripts/NFSU2UnlimiterSettings.ini` is in the game folder, whatever it says, cars also get Unlimiter's two render
changes, as on the PC: no tire mask, and LOD A brakes in the game world.
NFSU2 Car Sound Tuner 1.2.0.1337 is always on too: added cars get their own engine, gear and turbo sounds from
`scripts/CarSoundData`, as the PC mod reads it; without those files the game's sounds are unchanged. Ids outside 0 to 99
keep the game's values (the PC mod reads past its tables). Car packs' engine files larger than the game's are
resampled to 32 kHz and cut to 150 grains when installed.
Headlights can be bound in Options > Controls > Customize: each press switches the lights off, to low beam and to high
beam. It is on D-pad down in Control Types 2 to 4; Type 1 has none by default.

The first time the game starts it writes a settings file, `ux0:data/NeedForSpeedUnderground2/NeedForSpeedUnderground2.cfg`.
Every setting in it is listed at its default behind a `#`. To change one, remove the `#` at the start of its line,
edit the value and start the game again, for example:

```
frame_rate=0
```

Delete the file to get a fresh copy on the next start.

The Language row of the manager's Config tab picks the game's language: `default` is the game's own, or
`french`, `german`, `italian`, `spanish`, `dutch`, `swedish`, `danish`, `korean`, `chinese` or `japanese`. It is kept
in `registry.txt` (the `Language` value, which the game reads itself), not in the settings file. A language is used
only if the game folder has its `LANGUAGES/<NAME>.BIN` and `memcard/LOCALE_<NAME>.loc`, copied from a PC copy of the
game that has them; if not, the game starts in its default language and `registry.txt` keeps your choice.

Settings that start with `dev_` are experiments that may change or go away. 

The first start writes graphics values tuned for the Vita. The game's own Display menu changes them, and they are
kept between sessions. The resolution stays at 960x544.

### Updates

The updater is built only with the CMake option `NFSU_UPDATER` (off by default; see [Build options](#build-options)).
The rest of this section describes such a build.

The game itself never goes online. Settings' **Update** tab reads the signed update manifest of this project's latest
GitHub release over HTTPS (when the Online or Update tab opens, at most once a minute; one check serves both). It
shows the running version and either the check in progress, up to date, the error, or a newer version with its
release notes and **Download**. It also shows the result of the last update. **Check for updates** on the LiveArea
opens Settings on this tab.

Download first saves any unsaved Mods and Config changes (if that fails it says why and installs nothing), then saves
the update to `update/` in the game folder, checks its size and SHA-256 against the
manifest, then installs a small helper app, **NFS Underground 2 Updater**, which installs the new version and removes
itself. From Download until then the PS button and auto-suspend are off. Only the app is replaced: game files, saves
and settings are not touched. If the install fails, the old version stays and the downloaded `NFSU2VITA.vpk` can be
installed with VitaShell.

## Mods

Existing PC mods will slowly be added to the port over its development.

### NFSU2 Extra Options

With its settings file in place the game works as with Extra Options 5.1.0.1340 on the PC for the options in the Mods
tab table, for each key the file has: a key that is missing leaves the game as it is, including the changes the mod
would make whatever the key says (the lap and opponent limits, the drift multiplier's thresholds and score factor, the game region,
the starting cash of a new career, the neon brightness). The hotkeys, the weather, sound and window options and the rest stay unsupported and are
never read. The port changes the same game code and data the mod changes, and reads the values the same way: a key
that is not a number takes the mod's code default, a decimal that is not a number reads as 0. `AnyTrackInAnyRaceMode`
and `UnlockAllThings` are read at start-up only; there is no hotkey.

## Build

You need your installed copy of the game and [Python 3](https://www.python.org/downloads/). One command does the
rest, on a Mac with Apple silicon or an x86-64 Windows PC (Linux is set up the same way but untested):

```sh
python3 tools/build.py "<folder with SPEED2.EXE>"   # -> build-vita/NFSU2VITA.vpk
```

It uses [VitaSDK](https://vitasdk.org) and [LLVM](https://llvm.org) (clang 22.1.8 or newer, with lld) if they
are installed, found through `VITASDK`, `NFSU_LLVM`, `PATH` or Homebrew, and [CMake](https://cmake.org) and
[Ninja](https://ninja-build.org) if they are on `PATH`. For anything missing it asks whether to download it or use a
folder you name. Downloads are pinned versions, checked against their publishers' checksums, about 1.1 GB in all on
Windows and 1.7 GB on macOS or Linux; they go once into `vita-tools` in your home folder, which later builds reuse
(`--download-tools` answers yes in advance). The first build takes a while; later ones only redo what changed.

By hand, with VitaSDK, LLVM, CMake 3.20 or newer and Ninja installed, from the repository root:

```sh
# 0. Where VitaSDK and LLVM are installed (your paths may differ)
export VITASDK=/usr/local/vitasdk
export NFSU_LLVM=/usr/local/opt/llvm

# 1. Recompiled game code from your game folder (about 5 minutes)
python3 tools/recompiler/generate.py --game ug2 --binaries "<game folder>" --out src/ug2/generated \
    --float-align all --inline-ftol2 --pure-natives --native-writes --promote-stack-slots --fold-rdata

# 2. Effect tables from the same executable
python3 -I tools/fx/fxtable.py --exe "<game folder>/SPEED2.EXE" --out include/winapi/d3d9_fxtables.h

# 3. Icon and LiveArea images with the game's logo, from your game files
python3 -I tools/vita/livearea_art.py "<game folder>"

# 4. The VPK (without step 3, add -DNFSU_PLAIN_ART=ON for the plain images)
cmake -S . -B build-vita -G Ninja -DCMAKE_BUILD_TYPE=Release -DNFSU_GAME_OPT=-O2
ninja -C build-vita                                    # -> build-vita/NFSU2VITA.vpk
```

- The build puts your `SPEED2.EXE`'s bytes into the game. It has only been tested with the executable named under
  [Requirements](#requirements); with any other it prints a warning that it may not work and asks before continuing.
  See [Mods](#mods).
- The build uses the profile in `pgo/` by default; `pgo/README.md` explains how it was recorded.
- The icon and LiveArea images in `sce_sys/` are plain. Step 3 makes ones with the game's logo from your own game
  files into `sce_sys/game/`, which the build uses when it is there; run it before `cmake`. See
  [Icon and LiveArea images](#icon-and-livearea-images).
- Shaders ship prebuilt in `shaders/gxp/`.
- The build uses clang and lld only.

| Path | Contents |
|------|----------|
| `include/` | virtual x86 CPU, runtime, Win32 and platform headers |
| `src/lib/` | runtime: guest memory, threads, Win32, C runtime, Direct3D 9 and D3DX |
| `src/platform/` | Vita backend: GXM renderer, audio, input, sync, logging |
| `src/ug2/` | entry point, native replacements of game functions |
| `src/mods/` | the PC mods, a folder each: settings, downloads, installers |
| `src/launcher/` | the tools app (`eboot.bin`): starts the game, the manager, mod downloads |
| `src/updater/` | the tools app's updater and its helper app, NFSU2UPDT |
| `shaders/` | Cg shaders and compiled binaries |
| `tools/` | recompiler and build scripts |

### Build options

These are CMake options. A normal build sets none of them; to change one, add it to the `cmake` line of step 4, for
example `-DDEV_SETTINGS=ON`.

| Option | Default | What it does |
|--------|---------|--------------|
| `NATIVE_FUNCTIONS` | `ON` | Uses the port's hand-written native versions of game functions. `OFF` uses their translated originals |
| `AUDIO_FAST_PATHS` | `ON` | Uses the native and NEON routines in the audio mixer. `OFF` uses the plain ones |
| `RENDER_FAST_PATHS` | `ON` | Uses the fast paths of the Direct3D layer and the renderer. `OFF` uses the straightforward ones |
| `DEV_SETTINGS` | `OFF` | For development: the settings file can switch each of these choices one by one, without a rebuild |
| `NFSU_LAUNCHER` | `ON` | The VPK's `eboot.bin` is the tools app (starts the game; the LiveArea's manager and updater) and the game is `game.bin`. `OFF` packs the game alone as `eboot.bin`. `build-vita/NFSU2VITA.self` is the game alone either way |
| `NFSU_UPDATER` | `OFF` | Builds the dormant updater: the LiveArea's **Check for updates**, Settings' Update tab, the start-up update check and the NFSU2UPDT helper app. `OFF` leaves all of them out; the LiveArea has **Mods** and **Settings** alone |
| `DEV_TOOLS` | `OFF` | For development: compiles the diagnostics from `src/dev` (hitch log, mixer counters, benchmark figures, test driver, scene log). Releases do not include them |

With `DEV_SETTINGS=OFF` the three choices are fixed when the program is compiled, and settings for them in the
settings file are ignored. With `DEV_SETTINGS=ON` each choice has its own key there, for example `matrix4_native=off`,
and the option above is only its default. The first lines of the log say which kind of build is running when
`log_info=on`.

With `DEV_TOOLS=OFF` the settings of those diagnostics (`hitch_log`, `dev_mixer_stats`, `scene_log`, `scene_log_frames`, `offload_count`, `d3d_record_test`,
`benchmark_seconds`, `benchmark_window`, `benchmark_frames`, `benchmark_exit`, `boot_drive`, `boot_drive_seed`) are ignored.

## Credits

- [UG1VITA](https://github.com/NDRWhun/UG1VITA): the Need for Speed Underground port this project grew out of
- [GrapheneCt](https://github.com/GrapheneCt): CapUnlocker
- [Electry](https://github.com/Electry): PSVshell
- [ThirteenAG](https://github.com/ThirteenAG): the WidescreenFixesPack, read as a guide to what a wider picture
  needs fixed; none of its code is used
- [nfsu2-recompiled](https://github.com/codepdbh/nfsu2-recompiled): another recompilation of the same game, read as
  a reference for how the game works; none of its code is used
- [PS Vita Alive](https://github.com/VegettoSan/PSVitaAlive) by VegettoSan: the self-update flow and the updater app
- [vitacompanion](https://github.com/devnoname120/vitacompanion) by devnoname120, with VitaDeploy's package header by
  [SKGleba](https://github.com/SKGleba): installing a package folder

## License

MIT for the port's own code ([LICENSE](LICENSE)); third-party parts: [THIRD_PARTY.md](THIRD_PARTY.md).

Unofficial, non-commercial fan port, not affiliated with or endorsed by Electronic Arts. *Need for Speed* is a
trademark of Electronic Arts. You must own the game.

## Contributions

Pull requests are welcome. Changes to engine behaviour are accepted when their purpose is performance: for example cheaper particles or more aggressive level of detail which only affect visual fidelity. They should be behind a setting, say what they change visually, and come with a before and after measurement on a real Vita.

Integrating existing PC mods is also very welcome and made easier with the modding skill for AI coding agents, [`.claude/skills/modding/SKILL.md`](.claude/skills/modding/SKILL.md), which `AGENTS.md` points to

Changes to core gameplay (handling, AI, career) are out of scope unless there is a very specific reason, e.g a bug that existed even in the PC version. 
