# Luigi's Mansion 3 Revamped

<p align="center"><a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a></p>

A version of [Hotel Luigi](https://github.com/Zexyen/Hotel-Luigi) by [Zexyen](https://github.com/Zexyen) that makes the port feel like part
of the game. Hotel Luigi does the hard work of bringing the game to the PC; this version adds:

- **Settings in the game:** *PC Settings* in the game's own Settings, in its look, instead of a panel over the picture.
- **Xbox buttons everywhere:** real button pictures in hints, dialogs, the map, the Controls page and over things to use, changing with the
  controller in use. Every button can be moved in the settings, and so can every key.
- **The Guide opens:** the pause menu's Guide shows the game's own pages, with the buttons in use.
- **Two controllers without a detour:** the game's co-op dialog asks for the second one, and a page says whose controller is whose.
- **Upscaling and frame rate** are offered as what the graphics card can run.

It is not affiliated with Hotel Luigi. Please report problems of this version [here](https://github.com/SomeoneIsWorking/hotel-luigi-recomp/issues), not there.
Built with AI assistance (Claude and other LLMs).

## Showcase

| | |
|---|---|
| ![Luigi above a canal with a rubber duck in it](docs/screenshots/play.jpg) The game, from the Windows package | ![A page of the game's Settings with PC options](docs/screenshots/settings.jpg) PC settings in the game's own menu |
| ![The page that changes what each button does](docs/screenshots/buttons.jpg) Every button can be moved | ![A page of the Guide with an Xbox X button](docs/screenshots/guide.jpg) The Guide, with the buttons in use |

## What it is

A native PC port of *Luigi's Mansion 3*, built by static recompilation: the Switch binary's ARM64 code is translated to C
on your PC, compiled, and linked against a native runtime (Vulkan 1.3 for the GPU; SDL3 for windowing, audio, and
controllers). It is not an emulator and contains nothing from the game—you build it locally from your own copy.

**Platforms:** Linux (x86-64, glibc 2.35+) and Windows (10/11, x86-64), with a Vulkan 1.3–capable GPU and driver. There is no Mac
package of this version yet.

## Status

Early / in active development. The game boots to the title screen, menus and the opening cutscene work, the hotel lobby is
playable, and saves write and load cleanly. Automated testing currently covers the title through the lobby
([docs/TESTING.md](docs/TESTING.md)); later floors, ghost fights, and multiplayer modes (co-op and ScreamPark) are still
being tested and fixed.

PC enhancements (configurable in `config/graphics.ini`, `config/controllers.ini`, the launcher, or the in-game settings
menu):

- **High frame rates:** 60 to 120 fps at the game's original speed (`frame_rate`, default `30`), with cutscene timing kept in sync
- **Native aspect ratios:** `auto` (monitor shape), 21:9, 32:9, or custom aspect ratios (`aspect_ratio`, default `16:9`)
- **Internal resolution scaling:** 0.25× to 3.0× (`resolution_scale`, default `1.0`), with dynamic resolution scaling disabled
- **Upscaling & frame generation (experimental):** FSR 3.1 on any GPU (`upscaler`), plus DLSS (NVIDIA RTX, Windows and Linux), FSR 4, Intel XeSS Super Resolution and frame generation (Windows), whose vendor files the launcher downloads once you accept their licence (*Settings → Upscaling*: Get DLSS, Get FSR 4, Get XeSS), or your own DLLs
- **HDR output:** automatic HDR10 / scRGB output following your desktop HDR setting (`hdr`, default `auto`), with configurable white level and peak brightness
- **Controllers and prompts:** auto-switching Xbox, PlayStation, Switch, and keyboard/mouse prompts (`button_prompts`), Nintendo or Xbox / PlayStation face buttons (`layout`), adjustable stick dead zone (`deadzone`), X/Y camera axis inversion (`invert_camera_x`, `invert_camera_y`), rumble, DualSense HD Rumble via [RenHDrum](https://github.com/trzz1214/RenHDrum) (`hd_rumble`, USB and Bluetooth), and gyro support, and remappable pads and keys
- **In-game settings:** *PC Settings* in the pause menu's Settings has pages for display, upscaling, controllers, buttons or keys, the ScareScraper, and the game; `frame_time_overlay = on` shows the frame rate and frame time
- **HUD toggle:** hide health, money, and the map in the story for a clean picture (`hud = off`, default `on`); menus, prompts, and dialogue stay
- **5.1 surround sound:** the game's own 5.1 mix on a 5.1 or 7.1 output (`audio_output = surround`, default `stereo`), in the launcher or `config/graphics.ini`
- **ScareScraper timer:** stop the floor clock for a ScareScraper run without time pressure (`scarescraper_timer = off`, default `on`); floors still end when their goal is met; in a room with other PCs, the host's setting is the room's
- **ScareScraper traps:** with one player on this PC, traps (trick door, pull trap, searchable trap, mimic chest) let you go at once (`scarescraper_traps = off`, default `on`); not while another PC is in the room
- **Online & LAN ScareScraper multiplayer:** bridges ScareScraper Local Wireless (`nn::ldn` + PIA) over Steam Lobbies & Steam Networking Messages (Valve SDR relay, dynamically loaded `libsteam_api.so` / `steam_api64.dll`, default AppID 480) or local UDP LAN (`multiplayer = steam | lan | off`, in *PC Settings* > *ScareScraper* or `config/graphics.ini`; see [docs/MULTIPLAYER.md](docs/MULTIPLAYER.md))
- **Language selection:** follows your system language by default (`language = auto`), or choose any of the game's 13 supported languages (including Spanish for Spain and Latin America) in the launcher, `config/graphics.ini`, or `HL_LANGUAGE`
- **Mods:** emulator-style code patches (`.pchtxt`, `.ips`) applied at build time and data mods (`romfs/` folders) loaded at startup
- **Discord Rich Presence:** off in this version; `HL_DISCORD_APP_ID=<id>` shows your current floor, room and money through a Discord application of your own

Not tried yet in this version: playing the ScareScraper online over Steam, and two real controllers at once. Reports of either are welcome.

## What you dump from your own console

The simplest is a `.nup` of your copy, made with [NUP](https://github.com/a55uka/nup): it is unencrypted, so no keys are needed, and it can hold the 1.4.0 update too (or give the update as a second `.nup`: `--dump game.nup --update update.nup`).

Or your console's packages and keys:

```text
game.xci or game.nsp     the base game (1.0.0 is fine; merged base + 1.4.0 packages work too)
update.nsp               the 1.4.0 update (v327680; omit if your package is already 1.4.0 or merged)
prod.keys                your console's keys, used to read both
title.keys               only for a package with a console-personalised ticket (--title-keys, or put it beside prod.keys)
```

or a single folder with the decrypted, extracted contents of your copy:

```text
<dump>/
  exefs/    main, sdk, subsdk1, main.npdm (plus optional rtld)   (decrypted NSOs and NPDM)
  romfs/    *.pkz, movie/, ...                                   (239 files, ~7.5 GB)
  guide/    html-document/...                                    (optional: the HtmlDocument content, the pause menu's Guide)
```

Only **version 1.4.0** is supported (title `0100DCA0064A6000`, `main` build ID `79e5950ffa85acf6`, nnSdk 7.3.2). The
`verify` step checks ExeFS SHA-256 hashes and the RomFS manifest and reports anything that differs.

**Keep these files where they are:** the game is played from them, and setup makes no second copy of the 7 GB of game data.
Packages are decrypted while the game reads them, with your key file, which is read in place too and never copied. When a
file has moved, the launcher shows the setup screen again, names the file and asks where it is. Compressed packages (`.nsz`, `.xcz`) are not supported—decompress them first.

The game is not distributed here in any form, and will not be. Do not ask for it in issues.

## Play

### Using RecompLauncher (recommended)

[RecompLauncher](https://recomplauncher.com) handles setup end to end: download the port, point it at your copy (an
`.xci`/`.nsp` with update and `prod.keys`, or an extracted dump folder), let it build, and play.

### Using a standalone release

Release archives bundle everything needed to build and play (the launcher, `hlbuild`, the prebuilt runtime, `clang`,
and `lld`), so no compiler or Python installation is required.

1. Download the archive for your OS from the [releases page](https://github.com/SomeoneIsWorking/hotel-luigi-recomp/releases):
   - **Windows:** unpack the `.zip` and run `hotel-luigi-game.exe`.
   - **Linux:** make the `.AppImage` executable and run it.
2. Point the launcher at your extracted dump folder and start the build. The build has five stages (compiling is the
   longest) and is resumable—closing the launcher keeps completed work.
3. Once built, play directly from the launcher (or pass `--play` to skip the launcher screens, e.g. for Steam or
   Playnite shortcuts). Settings, mods, and self-updates are available in the launcher (turn off *Settings → General →
   Check for updates*, or set `check_updates = off` in `config/launcher.ini`, to skip update checks and launch
   straight into the game with `--play`).

> **Building from `.xci` / `.nsp` packages without RecompLauncher:** the launcher's setup screen currently takes an
> extracted dump folder. To build from packages, run the headless prepare step once from a terminal in the folder of the
> download, then start the launcher as usual:
>
> ```sh
> # Linux
> ./Luigis-Mansion-3-Revamped-*.AppImage --prepare --dump=game.xci --update=update.nsp --keys=prod.keys
>
> # Windows
> hotel-luigi-game.exe --prepare --dump=game.xci --update=update.nsp --keys=prod.keys
> ```

### Where files are stored

- **Unpacked release folder:** the build (~2 GB; the game data stays in your own files), `config/`, `mods/`, saves (`build/userdata`),
  caches, and logs (`build/run`) live inside the release folder.
- **Linux `.AppImage`:** writable data is stored in `~/.local/share/luigis-mansion-3-revamped`.
- **Custom location:** pass `--data <folder>` (or set `HL_DATA=<folder>`) every time you start the launcher to keep all
  writable files in that folder instead.

## Build from source

**Requirements:** Rust, `clang` and `lld`, CMake (3.20+), Ninja, and development packages for SDL3 (3.2+), FreeType,
Vulkan headers (1.3+), glslang, FFmpeg, and OpenGL. On Windows, build with `llvm-mingw`.

```sh
# 1. Build the build tool
cargo build --release --manifest-path tools/hlbuild/Cargo.toml

# 2. Build the game from your dump (resumable; --status shows progress)
tools/hlbuild/target/release/hlbuild setup --dump <dump>
# Or from packages:
# tools/hlbuild/target/release/hlbuild setup --dump <game.xci|nsp> --update <update.nsp> --keys <prod.keys>

# 3. Build the launcher (fetches RmlUi 6.3, or pass -DRMLUI_SOURCE_DIR=<path> offline) and start it
cmake -S launcher -B build/launcher -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/launcher
build/hotel-luigi-game
```

The release packages are built by [`scripts/release/release.py`](scripts/release/release.py) (`--help`): an AppImage for
Linux and a `.zip` for Windows, both made in an Ubuntu 22.04 container. The exact source of every library in them is pinned in
[`scripts/release/archives.py`](scripts/release/archives.py).

`hlbuild setup` runs these steps in order, writing per-step logs to `build/logs/`:

| Step | What it does |
|---|---|
| `deps` | Locates `clang`, `lld`, and required libraries |
| `verify` | Opens the `.xci`/`.nsp` packages (`nx.rs`) or the dump folder and verifies that it matches 1.4.0 |
| `convert` | Converts NSOs to ELF under `targets/` and notes in `targets/romfs/source.txt` where the game data is read from |
| `mods` | Patches enabled `.pchtxt` / `.ips` code mods into `targets/exefs/main.elf` |
| `tables` | Extracts runtime tables from your dump's `sdk` and `main` |
| `lift` | Translates ARM64 code to C (`build/gen_eh/`) |
| `compile` | Compiles lifted C files (the longest step) |
| `link` | Links the game library and, in a source checkout, builds the runtime |
| `check` | Reserved / skipped (see `tools/lifter-check/` for the developer Unicorn check) |

Useful `hlbuild setup` options:

- `--from <step>` reruns from `<step>` onward; `--only <step>` runs just that step; `--status` prints completed steps.
- After editing `runtime/` or `games/lm3/runtime/`, run `--from link` (or `hlbuild link`) to rebuild the runtime
  directly—a plain `setup` either reruns from `tables` (for `runtime/` changes) or does not detect `games/lm3/runtime/`
  changes.
- `--accept-licenses nvidia,amd,intel` downloads the vendors' upscaler files before the build (as `hlbuild runtimes` does): NVIDIA
  DLSS (Windows and Linux), AMD FSR 4 and Intel XeSS (Windows), each from the vendor's GitHub at one pinned commit, checked against
  its SHA-256 and put beside the game. A failed download is a warning and the build goes on.
- `clang` is searched in `--llvm <folder>`, `deps/llvm/bin`, `$LLVM_ROOT/bin`, and then `PATH`.

## Layout

| Path | What |
|---|---|
| [`tools/hlbuild/`](tools/hlbuild) | Rust build tool: package reading, dump verification, NSO-to-ELF, mod patching, ARM64 lifter, compile, link |
| [`runtime/`](runtime) | Native runtime: OS/SDK services, NVN-to-Vulkan renderer, audio, input, and the options of the in-game settings pages |
| [`games/lm3/`](games/lm3) | Game-specific code: supported version hashes, patches, imports, button prompts, debug menu, Discord presence |
| [`launcher/`](launcher) | Desktop launcher (C++, SDL3 + RmlUi) |
| [`config/`](config) | Default `graphics.ini` and `controllers.ini` (every key is documented inline) |
| [`tests/`](tests) | Standalone runtime unit tests (no game dump needed) |
| [`tools/lifter-check/`](tools/lifter-check) | Developer verification of the ARM64 lifter against Unicorn |
| [`scripts/`](scripts) | Release packages, headless scripted playtest and Ghidra export scripts |
| [`docs/TESTING.md`](docs/TESTING.md) | Test matrix, debug menu (`LM3_DEBUG=1`), and pass criteria |

## Testing

Without a game dump:

```sh
cargo test --release --manifest-path tools/hlbuild/Cargo.toml
```

The C tests in `tests/` stand alone: each one's first lines give the command that builds and runs it. The Unicorn check of
the lifter is in `tools/lifter-check/`.

With a built game, `scripts/playtest.sh <name> 300` runs a headless scripted playthrough from the title screen into the
hotel lobby and reports frame times and screenshots. See [docs/TESTING.md](docs/TESTING.md) for the full test matrix and
pass criteria.

## Credits and licence

The whole of it, source and packages, is GPL-3.0 ([`LICENSE`](LICENSE)); parts taken from projects with a freer licence, such as the
Xbox button pictures (MIT), keep that licence for themselves and are listed in [`NOTICE.md`](NOTICE.md). The runtime and lifter descend from [ssbu-recomp](https://github.com/Denkishi/ssbu-recomp)
by Denkishi, by way of B2recomp by [K0NL](https://github.com/K0NL) and
[Witch Time](https://github.com/Zexyen/Witch-Time), whose shared base Hotel Luigi is built on. This repository is a fork of [Hotel Luigi](https://github.com/Zexyen/Hotel-Luigi) by Zexyen.
[`NOTICE.md`](NOTICE.md) lists copied files, origins, licences, and third-party components.

Not affiliated with or endorsed by Nintendo or Next Level Games. *Luigi's Mansion* is a trademark of Nintendo. This
repository contains no code, data, assets, or keys of theirs.
