# Third-party code and licensing

This repository's own code is licensed under the MIT License ([LICENSE](LICENSE)), which covers the port's own
source. The parts below come from other projects and keep their own terms.

## UG1VITA

This project grew out of [UG1VITA](https://github.com/NDRWhun/UG1VITA) by NDRWhun, the PS Vita port of Need for
Speed Underground, and still contains code from it. UG1VITA is MIT licensed; its copyright notice is kept in
[LICENSE](LICENSE) beside this project's own, as that license requires.

## PlayStation Vita illustration

The Vita picture on the Joypad Configuration screen (`src/ug2/diagram_art.h`, made by `images/controls/make_diagrams.py`)
uses "PlayStation Vita illustration.svg" by Tokyoship, <https://commons.wikimedia.org/wiki/File:PlayStation_Vita_illustration.svg>,
licensed [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). Modified: the SONY, PS VITA and PS logos removed, a
game screenshot in its screen and leader lines added. The modified illustration is `images/controls/vita_front_shaded.svg`.

## pefile

`tools/recompiler/disasm/pefile.py` and `tools/recompiler/disasm/ordlookup/`, from the pefile project (Ero Carrera,
version 2018.8.8), MIT License. The license text is in `tools/recompiler/disasm/LICENSE.pefile`.

## Capstone

The recompiler disassembles with Capstone (BSD 3-Clause License), version pinned in
`tools/recompiler/requirements.txt`. It is not part of the repository: pip or `tools/recompiler/bootstrap.py`
installs it into `.pydeps/`.

## LLVM compiler-rt

The optional profile-guided build links compiler-rt's profile runtime (Apache License 2.0 with LLVM Exceptions). It
is not part of the repository: `cmake/pgo-runtime.cmake` downloads it for the compiler's version.

## NFSU-XtendedInput

The right stick's car orbit in the garage (the game's own car orbit pad events) and menu navigation kept to the
d-pad and left stick follow the approach of [NFSU-XtendedInput](https://github.com/xan1242/NFSU-XtendedInput) by
xan1242, MIT License, Copyright (c) 2022 Lovro Pleše. The port reimplements the behaviour natively
(`src/ug2/garage_stick.h`, `src/ug2/native/sub_4a5d90.cpp`, `src/ug2/native/sub_571d50.cpp`) and contains none of
its code.

## FFmpeg

The optional native VP6 movie decoder (`movies=vp6preferred` and `vp6only`) links libavcodec and libavutil from FFmpeg 7.1.2
(https://ffmpeg.org/releases/ffmpeg-7.1.2.tar.xz), under the GNU Lesser General Public License, version 2.1 or later.
The build uses no GPL or nonfree options: `tools/vita/build_ffmpeg_vp6.py` downloads that release, checks its SHA-256,
applies the port's changes to it and builds only the VP6 decoders as a static library. The changes are the patches in
`tools/vita/ffmpeg-patches/` (also under the LGPL 2.1 or later): the coefficients of a frame parsed on a second thread,
Huffman tables kept while their model is unchanged, and a NEON version of one inverse DCT. The port is open source and
built from these scripts, so anyone can rebuild it with their own copy of FFmpeg: replace the library in
`build-ffmpeg-vp6/install` (or point `NFSU_FFMPEG_DIR` at it) and build again; a copy without these patches lacks
`ff_vp56_set_split`, which `src/ug2/vp6native.cpp` calls. FFmpeg's license texts are in its source release.

## Noto Sans

The start-up screen draws its text with the Vita's own system font when the firmware's font library is available,
and otherwise with Noto Sans Regular (Copyright 2022 The Noto Project Authors), SIL Open Font License
1.1. Its Latin glyphs are rasterised by `tools/fonts/make_atlas.py` into `src/ug2/font_atlas.h`; the license text
is in `src/ug2/fonts/OFL.txt`.

## Mods tab descriptions

The start-up screen's Mods tab quotes each feature's description from its mod's readme, credited to the mod's authors:
Extra Options' from the NFSU2 Extra Options readme, by the ExOpts Team, and the Visual Reputation Remover's from its
readme, by thelink2012, and the car packs' from their nfsmods.xyz pages: 'Bayview's Best' Car Pack's, by moses; Acura
Integra Type-R (DC2) [Add-On]'s and Honda S2000 (AP1) [Add-On]'s, by NFS2019; Nissan Silvia (S15) [Add-On]'s, by Darknes
& MatiTheMudkip. Bayview Forever's descriptions are written by the port, not quoted.

## mINI

`src/ug2/mini/ini.h` is mINI 0.9.20 (https://github.com/metayeti/mINI) by Danijel Durakovic, MIT License; the license
text is in `src/ug2/mini/LICENSE`. It reads and edits the mods' ini files. It is locally modified to add `//` comments
(comment lines, and trailing comments at `;` or the last ` //`, which a changed value keeps); each change is marked
`NFSU2VITA patch`.

## Mod downloads

The launcher can fetch a mod's files for the Mods tab (`src/launcher/mods_download.cpp`); only the launcher
(eboot.bin) links the code and libraries below, the game links none of them. The updater shares the transfers. Archives are read with
[libarchive](https://www.libarchive.org) 3.8.9, BSD 2-Clause License, with liblzma from XZ Utils 5.8.4 (BSD Zero Clause
License) and bzip2 1.0.8 (its own BSD-style license) for 7z and zip compression. Its RAR readers (RAR4 and RAR5) are
libarchive's own BSD 2-Clause code, RAR4 with the public-domain PPMd decoder by Igor Pavlov and Dmitry Shkarin; they
use no unRAR code and add no licence terms. libarchive is not part of the
repository: `tools/vita/build_libarchive.py` downloads that release, checks its SHA-256 and builds only its readers as a
static library. Transfers use libcurl 8.22.0 built with Mbed TLS (curl license), Mbed TLS 3.6.5 (Apache License 2.0),
Zstandard (BSD) and zlib (zlib License). These libraries and liblzma and bzip2 are VitaSDK packages that
`tools/deps.py packages` downloads. The transfer options in `src/launcher/net_curl.cpp` come from the HTTP client of
[PS Vita Alive](https://github.com/VegettoSan/PSVitaAlive) (Copyright (c) 2026 VegettoSan / PS Vita Alive Store
contributors, MIT License). `src/launcher/cacert.pem` is the Mozilla CA bundle as published by the curl project on
5 November 2026 (Mozilla Public License 2.0). The licence texts are in `src/launcher/LICENSES.txt`, which the VPK
carries as `launcher/LICENSES.txt`.

The files are fetched from their hosts when the player asks, or read from a zip the player put in `mods/downloads/`;
none are in the repository or the VPK, and the download pop-ups credit each host:

- EU Car Content: the Peugeot 106 and Vauxhall Corsa car files of the European PC release (Electronic Arts), from the
  "Regional US and EU Cars REUP" upload on nfsmods.xyz, through its MediaFire link
  (`Regional US and EU Cars.zip`). Only the two EU cars are installed; its US cars (Civic, RSX) are the US game's own
  and are never written. The pop-up says "Files from MediaFire, via nfsmods.xyz".
- 'Bayview's Best' Car Pack 2.0.1 by moses ([nfsmods.xyz/mod/5196](https://nfsmods.xyz/mod/5196)),
  from its MediaFire link. The pop-up names moses and "MediaFire, via nfsmods.xyz".
- Acura Integra Type-R (DC2) [Add-On] 1.1.5 by NFS2019 ([nfsmods.xyz/mod/5185](https://nfsmods.xyz/mod/5185)), Honda
  S2000 (AP1) [Add-On] 2.0.1 by NFS2019 ([nfsmods.xyz/mod/5291](https://nfsmods.xyz/mod/5291)) and Nissan Silvia (S15)
  [Add-On] 1.0 by Darknes & MatiTheMudkip, model by RedCarDriver, installer template by moses
  ([nfsmods.xyz/mod/5585](https://nfsmods.xyz/mod/5585)), each its rar from nfsmods.xyz. The pop-up names the authors and
  "nfsmods.xyz". Their pages ask that the mods go in no mod pack without permission: the launcher downloads each from
  its page's own link when the player switches it on, and nothing of them is in the repository or the VPK.

## nfsu2-web free roam

Online free roam is ported from [nfsu2-web](https://github.com/th0mk/nfsu2-web) by th0mk (archived on 9 November
2026, commit 9e02302), MIT License, "Copyright (c) 2026 th0mk, Portions copyright (c) 2026 Talha Müderrisoğlu (the
original recompiler and macOS runtime)". The licence text is in `src/roam/LICENSE.nfsu2-web`. Ported files, each marked
with its origin and its changes at the top:

- `src/roam/roam_core.h`, `src/roam/roam_core.c`: the free-roam core (wire format, session, interpolation), from
  `runtime/roam_core.{h,c}`; smaller buffers for the Vita (`ROAM_SMALL`), a Vita platform number.
- `src/roam/names.h`: names that read as a slur, from `runtime/names.h`, unchanged.
- `src/roam/flags.dat`: the flags before players' names (flag-icons' pictures, MIT License, as his
  `web/tools/mkflags.mjs` packs them), from `runtime/flags.dat` as the fork (unclejahjah 821c030) carries it.
- `src/roam/roam_game.c`: the game side (friends' cars, names, minimap arrows, hits, Ghost mode), from
  `runtime/roam_game.c`; built as `ROAM_HOST_VITA` (`src/roam/roam_host_vita.h`, after `win/roam_asi/roam_host_win.h`),
  every change marked "(port: ...)".
- `src/roam/drift.c`: free roam's drift mode, from `runtime/drift.c`, hosted on the Vita as the fork does, without its
  drift battles; its HUD (roam_game.c `dh_draw`) after the fork's.
- `src/roam/carsfx.c`: other players' engines, nitrous and hydraulics, from `runtime/carsfx.c`, hosted on the Vita
  as the fork unclejahjah/NFSUG2Revived-vita (821c030) does; changes marked "(port: ...)".
- `src/roam/roam_plat.h`, `src/roam/carsfx.h`: from `runtime/`, unchanged; `src/roam/roam_plat_vita.cpp` copies
  `roam_plat_parse_peers` and `roam_plat_guard` from `runtime/roam_bsd.c`.
- `tests/roam/roam_unit.c`, `tests/roam/roam_selftest.c`: th0mk's core tests, from `tests/`.
- `src/roam/mp/mprace.c`, `src/roam/mp/mpcredit.c`, `src/roam/mprace.h`, `src/roam/mpcredit.h`, `src/roam/racenet.h`,
  `src/roam/mp/game.h`: races from free roam (the trip into the game's LAN race and back, the prize money, the quit
  fee, the career's win, the evening-out of the cars), from `runtime/`; changes marked "(port: ...)".
- `src/roam/mp/mpvita.c`, `src/roam/mp/guest.h`: the helpers of his `autotest.c`, `career.c`, `garage.c`,
  `language.c` and `guest.h` that those files call, on the port.
- `src/roam/lobbypad.cpp`: the lobby card's d-pad holds, after his `runtime/dinput_pad.c`.
- `src/launcher/xyz_words.h`: the 1296 words of a new passphrase, from his `web/src/app/vault-words.ts`: EFF's short
  wordlist 1 (<https://www.eff.org/dice>, by Joseph Bonneau and the EFF, [CC BY 3.0 US](https://creativecommons.org/licenses/by/3.0/us/)),
  "yo-yo" changed to "yolk" as he did. The passphrase is made as his `vault.ts` `newPhrase` makes it, and the account
  calls (`src/launcher/account_net.cpp`) follow his `web/server-rs/src/app/names.rs` and `vault.rs`.
- `tests/servermodule/guestmodule.cpp` (host test only, in no game build): server.dll as a second guest module, after
  his `runtime/module.c` (and `tools/prepare_module.py`, whose rebasing `tools/recompiler/disasm/image.py` does in
  place).
- `src/roam/vlan.cpp`: the virtual LAN, written anew with the rules of his `runtime/web/net_lan.c`.

The free-roam server (`server/`) and the relay framing (`src/roam/relay.h`) follow the design of nfsu2-web's virtual
LAN switch and free-roam hub (`web/server-rs/crates/lan`, `crates/roam`), written anew in C++ for UDP. Its LAN lobby
(`server/src/aries.cpp`, `server/src/lanlobby.cpp`) is written from server.dll's own answers to a scripted
conversation (`tests/lobbyscript.h`, run live against the user's server.dll; nothing of EA's is stored); no code of
nfsu2-web's `crates/online` is used.

## NFSUG2Revived-vita cloud saves

The cloud saves' protocol code comes from the fork [unclejahjah/NFSUG2Revived-vita](https://github.com/unclejahjah/NFSUG2Revived-vita)
(`upstream/main` 2c93aa7), MIT License, under the same copyright notice as [LICENSE](LICENSE):

- `src/cloud/vault_zip.h`: its `src/platform/vault_zip.h` (the zip and deflate of a vault box), only the include guard
  renamed.
- `src/cloud/vault.cpp`: the passphrase's keys, sealing, opening and the GET and PUT of its
  `src/platform/cloud_saves.cpp`; the start-up and after-save syncs are the port's.
- `src/cloud/folder.cpp`: its save-file filter (`kept`, covers left out), safe paths, file writes and backups.
- `src/cloud/stream_http.cpp`: the reading of an answer of its `request()`.

## meshoptimizer

`src/mods/carpack/meshopt/` holds `meshoptimizer.h`, `allocator.cpp`, `simplifier.cpp` and `vcacheoptimizer.cpp` of
[meshoptimizer](https://github.com/zeux/meshoptimizer) 1.3 by Arseny Kapoulkine, MIT License, unchanged (release tarball
`v1.3.tar.gz`, SHA-256 `ca4f47d451201593904b9e3067fa54b65db94bc34ab5173864950862b748a145`). The launcher uses it to
make simpler distant models for car packs whose models copy the full one ([docs/carpack.md](docs/carpack.md)). The
licence text is in `src/mods/carpack/meshopt/LICENSE.md` and in `src/launcher/LICENSES.txt`, shipped as
`launcher/LICENSES.txt`; the game links none of it.

## Nikki and Endscript (Binarius 2.11.1)

`src/mods/carpack/binary/` is a C++ port of the parts of [Nikki](https://github.com/MaxHwoy/Nikki) and
[Endscript](https://github.com/SpeedReflect/Endscript) by MaxHwoy, and of their forks
[Darius](https://github.com/nlgxzef/Darius) and [Endscript](https://github.com/nlgxzef/Endscript) by nlgxzef (MIT
License, at the commits Binarius 2.11.1 builds with: Darius 3e030c3, Endscript d8ab37e), that load and save Need for
Speed Underground 2 files and run a Binary endscript, so the launcher writes the bytes Binarius 2.11.1 writes. The
notice is in `src/launcher/LICENSES.txt`, shipped as `launcher/LICENSES.txt`. Binary and Binarius themselves (GPLv3)
are not used, nor Footman (Binarius' compressor, no licence): the port saves the files unpacked.

## NFSU2 Extra Options

The EU Car Content feature, which lifts the game's regional car lock, and the other Extra Options settings of the
Mods tab are based on [NFSU2 Extra Options](https://github.com/ExOptsTeam/NFSU2ExOpts) 5.1.0.1340 by the ExOpts Team
(nlgxzef and others), GPLv3, and are switched by that mod's own settings file. The port makes the same changes to the
game's code and data that Extra Options makes (`src/ug2/mods_runtime.cpp`, `MOD_SWITCHES` in
`tools/recompiler/games/ug2.py`, `src/ug2/native/exopts.cpp`, `src/ug2/native/exopts_drift.cpp`), reimplemented from
its behaviour, and contains none of Extra Options' code. The splash screen line it shows and the Mods tab's
descriptions are quoted from the mod.

The always-on fixes in `PATCHES` (`tools/recompiler/games/ug2.py`) follow the behaviour of Extra Options 5.1.0.1340's
DamageFix and MegalowPartsFix, by the ExOpts Team; the patches are the port's own.

## NFSU2 Unlimiter

The always-on car capacity fixes and per-car render settings, the tire mask and LOD A brake changes of its settings
file, and that file's Extra Customization, Disappearing Wheels Fix, Cabin Neon Fix and FNG Fix, which only a mod
package or a hand-placed file sets and the Mods tab does not show (`src/ug2/unlimiter.cpp`, `src/ug2/native/unlimiter.cpp`,
`src/ug2/native/unlimiter_custom.cpp`, the `src/ug2/native/sub_<hex>.cpp` files they name, `src/ug2/mods_runtime.cpp`,
and `PATCHES`, `MOD_SWITCHES` and `NATIVE_OVERRIDES` in `tools/recompiler/games/ug2.py`) follow the behaviour of
[NFSU2 Unlimiter](https://github.com/nlgxzef/NFSU2Unlimiter) 3.1.1.1337 by nlgxzef, whose repository states no licence.
They are reimplemented from its behaviour and contain none of its code; the 170 values of its car slot to unlockable
table (`unlimiter::Unlockables`) are its data. The files it reads (`scripts/NFSU2UnlimiterSettings.ini`,
`scripts/UnlimiterData/<car>.ini`, `_General.ini`, `_RimBrands.ini`, `_FNGFixes.ini`) keep its layout. Its 20
language strings (`src/ug2/native/unlimiter_strings.cpp`) are the texts of its release's Binary step. Its Body Shop
icons are not in this repository: they are read from the player's own download of its release zip (from GitHub, before
a mod that needs it installs) or a hand-placed copy.

## NFSU2 Car Sound Tuner

The always-on car sound tables and car type to sound mapping (`src/ug2/car_sound.cpp`, `src/ug2/native/car_sound.cpp`
and `MOD_SWITCHES` in `tools/recompiler/games/ug2.py`) follow the behaviour of
[NFSU2 Car Sound Tuner](https://github.com/nlgxzef/NFSU2CarSoundTuner) 1.2.0.1337 by nlgxzef, whose repository states no
licence. They are reimplemented from its behaviour and the game's own code and contain none of its code or text. The
files it reads (`scripts/CarSoundData/<table>/NN.ini`, `scripts/CarSoundData/CarTypeMapping/<car>.ini`) keep its
layout. The engine file converter (`src/mods/car_sound_tuner/install/`) is the port's own.

## NFSU/NFSU2 Visual Reputation Remover

The Visual Rating Removal feature of the Mods tab is based on the NFSU2 half of
[NFSU/NFSU2 Visual Reputation Remover](https://github.com/thelink2012/novisualrep) 1.1 by thelink2012 (Denilson das
Mercês Amorim, LINK/2012), MIT License, Copyright (c) 2015 Denilson das Mercês Amorim. The port makes the same two
changes to the game's code (`MOD_SWITCHES` and `NATIVE_OVERRIDES` in `tools/recompiler/games/ug2.py`,
`src/ug2/native/novisrep.cpp`, `src/ug2/native/sub_5234c0.cpp`), reimplemented from its behaviour, and contains none of
its code. Its settings file is the port's own, as the mod has none. The Mods tab's description is quoted from the mod's
readme.

## Updater

`src/updater/` follows the self-update design of [PS Vita Alive](https://github.com/VegettoSan/PSVitaAlive)
(Copyright (c) 2026 VegettoSan / PS Vita Alive Store contributors, MIT License): download, unpack to a staging
folder, install a helper title, and let it install the new package and start the game again. `helper.c` (the
NFSU2UPDT title) is its `updater/main.c` with this game's titles and paths; the promote calls in `promote.c` and the
helper install and launch in `session.cpp` are taken from its `update_checker.cpp` and `updater/main.c`. Its
transfers use the launcher's `src/launcher/net_curl.cpp` (see [Mod downloads](#mod-downloads)).

The package head (`head.bin`) and `param.sfo` code in `promote.c`, `sha1.c` and `promote_head_template.c` come from
[vitacompanion](https://github.com/devnoname120/vitacompanion) (Copyright (c) 2019 devnoname120, MIT License). The
head template in it is [VitaDeploy](https://github.com/SKGleba/VitaDeploy)'s (Copyright (c) 2021 skgleba, MIT
License), and its SHA-1 is Brad Conte's public-domain implementation. PS Vita Alive's own head template, which is
GPLv3 (from NeoVitaDB Downloader), is not used.

`power_lock.c` keeps the PS button and auto-suspend off while the tools write files, in the way
[VitaShell](https://github.com/TheOfficialFloW/VitaShell)'s `powerLock`, `powerUnlock` and power tick thread in
`utils.c` do (`sceShellUtilLock` with the PS button, `sceKernelPowerTick` with auto-suspend disabled). VitaShell is
GPLv3; no code is copied, the file is written anew from that description.

The signature check and the online names' keys use [Monocypher](https://monocypher.org) 4.0.2
(`src/updater/monocypher/`, unmodified), dual-licensed BSD-2-Clause or CC0-1.0; its licence is in `src/updater/monocypher/LICENCE.md`. The updater uses the
same libcurl, Mbed TLS, Zstandard and zlib and the same CA bundle (`src/launcher/cacert.pem`) as the mod downloads;
the helper links libvita2d (MIT). The licence texts are in `src/launcher/LICENSES.txt`, which the VPK carries as
`launcher/LICENSES.txt`.
## Bayview Forever

The Bayview Forever entry of the Mods tab (`src/mods/bayviewforever/`, `src/ug2/bvf*.cpp`, `src/ug2/native/bvf*.cpp` and its `MOD_SWITCHES` in `tools/recompiler/games/ug2.py`) has behaviour after
[Bayview Forever](https://github.com/cleone12/nfsug2_bayviewforever) 0.2.9 by Broski280, GPLv3; no code used. The port rebuilds six of its features from their behaviour and the game's own code. It reads that mod's settings file (`scripts/BayviewForever.ini`) with the same sections, keys and shipped values; the Mods tab's texts are the port's own.

## Need for Speed Underground 2

Game code, binaries and assets are the property of Electronic Arts Inc. and its licensors and are not part of this
repository, with two exceptions: the LiveArea item icons `sce_sys/livearea/contents/update.png` (texture
PERFORMANCE_ICON_PACKAGE_4, the level 4 upgrade package from the performance shop, in `FRONTEND/FrontB.lzc`) and
`config.png` (texture PERFORMANCE_TRANSMISSION, the gears, in `GLOBAL/GLOBALB.BUN`) are the game's own front-end
icons, © Electronic Arts, scaled and given a shadow. Users supply their own copy of the game; the code generated from
its executable (`src/ug2/generated/`) is not tracked.
