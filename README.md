# sillicene

A fork of [KytyPS5](https://github.com/KytyPS5/KytyPS5) focused on running
**Grand Theft Auto VI** (`PPSA38500`) on Windows.

[![Build](https://github.com/linoreal/sillicene/actions/workflows/build.yml/badge.svg)](https://github.com/linoreal/sillicene/actions/workflows/build.yml)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-0078D4.svg)](#requirements)
[![Status](https://img.shields.io/badge/status-boots%20to%20menu-orange.svg)](#status)
[![License](https://img.shields.io/badge/license-GPL--2.0-blue.svg)](LICENSE)

KytyPS5 is a free and open-source PlayStation 5 translation layer written in C++ for Windows
and Linux, with experimental macOS support. It is based on a heavily modified version of
[Kyty](https://github.com/InoriRus/Kyty). sillicene keeps that lineage and adds a native
performance overlay plus a self-updater aimed at this fork's releases.

> [!IMPORTANT]
> sillicene and KytyPS5 are not affiliated with Sony Interactive Entertainment, PlayStation,
> Take-Two Interactive, or Rockstar Games. This project does not distribute games or copyrighted
> system software. Use only game files that you have obtained legally.

## Status

The emulator reaches the GTA VI title screen and the in-game menu. It does not yet get past the
loading screen into the open world on the reference machine.

Measured on the reference machine (Ryzen 5 5500, RTX 3050 6 GB, 16 GB RAM, ReBAR enabled, game on
an HDD):

- Title/menu renders at ~30 FPS with ~5,300 GPU flip events in 180 seconds and no guest exceptions.
- Shader pipeline cache builds incrementally; the first minutes compile shaders on demand.
- VRAM use sits around 1.3 GB of the 5.1 GB available to the emulator at the menu.

### Known limitations

- Physics only advances when a frame is delivered in time; below roughly 15 FPS the simulation
  stalls and the loading sequence does not progress.
- Resizable BAR is effectively required. Without it the 256 MB chunk mapping path is much slower.
- Pre-rendered scenes are not MP4 video; they are decoded through the guest's own paths and are
  not fully implemented yet.
- Cloud layer LOD is incorrect, and ray tracing is used for part of the lighting, which is still
  approximated.
- Water physics runs on a separate path from the main simulation.
- The boat mission stalls, and mission 5 is especially demanding.

### What this fork changes

Compared with upstream KytyPS5, sillicene adds:

- A native ImGui performance overlay in the present path: usage and frame timing on the left,
  shader/pipeline telemetry on the right, and logs only in the detailed view.
- A sillicene splash screen (`--splash2` restores the game's own splash images).
- Persistent pipeline-cache warm-up, idle-pipeline eviction under memory pressure, and bounded
  descriptor-table materialization to reduce shader-compilation stalls at startup.
- PRT (page-table) memory mapping and diagnostics for guest faults and unresolved imports.
- Host telemetry (CPU/GPU/RAM sampling) and Discord presence.
- A rebranded launcher (`sillicene_launcher.exe`), emulator (`sillicene.exe`), icon, and a
  self-updater that follows this fork's GitHub releases.
- The `0.2.1+DDMMYYYY.BBBB` version scheme and matching release tags.

Everything else, including the shader recompiler, Vulkan backend, kernel, and library
implementations, comes from KytyPS5.

Windows is the primary target and receives the most testing. Linux and macOS build paths are
inherited from upstream KytyPS5 and are not regularly tested here.

## Versioning and releases

Every build reports a single version string:

```
0.2.1+DDMMYYYY.BBBB
```

- `DDMMYYYY` is the UTC build date.
- `BBBB` is the build total, zero-padded to four digits.

Release tags use the same day and build total:

```
sillicene-DDMMYYYY.BBBB
```

The Windows package is published as `sillicene-DDMMYYYY.BBBB-Windows-x64.zip`. CI takes the build
total from the GitHub Actions run number; local builds use the persistent counter in
`_Build/<dir>/build_number.txt`. The tag, the launcher, the window title, and the overlay all show
the same number. See [CHANGELOG.md](CHANGELOG.md) for what changed in each release.

Official builds check this fork's GitHub releases for updates. The repository is embedded at build
time with `KYTY_BUILD_REPOSITORY` and can be overridden for testing with the
`SILLICENE_UPDATE_REPOSITORY=owner/repo` environment variable.

## Requirements

Tested configuration:

- Windows 10 1809+ or Windows 11
- Ryzen 5 5500 (6 cores / 12 threads) or better
- 16 GB RAM (32 GB recommended for the open world)
- NVIDIA RTX 3050 6 GB or better, Vulkan 1.3 drivers
- Resizable BAR enabled in the BIOS
- SSD strongly recommended; the game was also tested on an HDD

General requirements:

- A 64-bit x86-64 processor
- A Vulkan 1.3-capable GPU with current drivers
- Mesh shader support

## Download and updates

Download the latest `sillicene-*-Windows-x64.zip` from
[Releases](https://github.com/linoreal/sillicene/releases), extract it to a writable folder, and run
`sillicene_launcher.exe`.

The launcher checks for updates on startup. It downloads the package for your platform, verifies
its SHA-256 checksum, and restarts after installation. Close any running game first. Settings,
saves, patches, and other files outside the release package are preserved, and failed replacements
restore the previous files. Source builds without a release tag update manually; fork builds follow
the releases of the repository they were built from.

## Building (Windows)

Requirements:

- Git
- CMake 3.22.1 or newer
- Ninja
- Visual Studio 2022 (or Build Tools 2022) with **Desktop development with C++** and
  **C++ Clang tools for Windows**
- Qt 6 for MSVC 2022 64-bit with Concurrent, Network, and Widgets (6.8 or newer; CI uses 6.10.3)
- [glslang](https://github.com/KhronosGroup/glslang/releases) (`glslang` or `glslangValidator`) on
  `PATH`
- Python 3 on `PATH`

The Microsoft compiler (`cl.exe`) is not supported; use `clang-cl`.

From an **x64 Native Tools Command Prompt for Visual Studio 2022**, in the repository root:

```powershell
git submodule update --init --recursive

cmake -S . -B _Build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
  -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2022_64"

cmake --build _Build/windows --target launcher
cmake --install _Build/windows --prefix _Build/windows/install
```

The install step stages `sillicene_launcher.exe`, `sillicene.exe`, `kyty_updater.exe`, the Qt
runtime, and the emulator assets in `_Build/windows/install`.

To build only the emulator without Qt:

```powershell
cmake -S . -B _Build/windows-no-qt -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
  -DKYTY_BUILD_LAUNCHER=OFF

cmake --build _Build/windows-no-qt --target sillicene_emulator
```

Linux and macOS instructions from upstream still apply; see the
[KytyPS5 README](https://github.com/KytyPS5/KytyPS5#building).

## Running

```powershell
.\_Build\windows\install\sillicene_launcher.exe
```

On first launch, add one or more game folders in the global settings. The launcher searches those
folders recursively for directories containing `eboot.bin`, and for ZArchive (`.zar`) dumps whose
archive root contains `eboot.bin`.

The emulator can also be started directly:

```powershell
.\_Build\windows\install\sillicene.exe --game "D:\Games\ExampleGame"
.\_Build\windows\install\sillicene.exe --game "D:\Games\ExampleGame.zar"
```

Run `sillicene.exe --help` to see the graphics, logging, validation, profiling, and debugging
options.

### Performance overlay

The overlay is enabled by default.

- `F2` toggles the overlay.
- `Shift+F2` toggles the detailed log panel.
- `--no-perf-overlay` starts with the overlay hidden.
- `--perf-overlay` forces it on.

The left panel shows frame timing, CPU/GPU use, memory, and build information. The right panel shows
per-stage shader counts (VS, PS, CS, GS, LS, HS, TES) and pipeline activity.

### Logging

The detailed log is only written when a log file is requested:

```powershell
.\sillicene.exe --game "D:\Games\ExampleGame" --printf-direction File --printf-output-file "D:\logs\gta6.log"
```

## Tests

Build and run the regression suite:

```powershell
cmake --build _Build/windows --target sillicene_tests
ctest --test-dir _Build/windows --output-on-failure
```

## Contributing

Testing games and submitting detailed bug reports are useful ways to contribute. Search existing
issues first, then use the **Game Emulation Status Report** template and attach the complete log
file.

Keep pull requests focused. Name the affected game, describe the exact problem, and provide evidence
showing what the change fixes. Large, unfocused changes that bundle unrelated work may be closed
without review.

### AI use

AI tools may be used for research, reverse engineering, and development assistance. Contributors
must fully understand, review, and test all code they submit and remain responsible for its
correctness. Repository communication, including pull-request descriptions, code comments, and
issue comments, must come from the human contributor rather than an autonomous AI agent.

Pull requests that include AI-assisted or AI-generated work should disclose the scope of the AI
involvement and describe the human review and testing performed before submission. Unverified or
untested generated changes may be closed without review.

## License

sillicene is licensed under the [GNU General Public License version 2](LICENSE) (`GPL-2.0-only`),
matching KytyPS5.

This project is based on the original [Kyty](https://github.com/InoriRus/Kyty), which was released
under the MIT License. Kyty's original copyright and license notice are preserved in
[`LICENSES/Kyty-MIT.txt`](LICENSES/Kyty-MIT.txt). Third-party components remain subject to the
licenses included with those components.

## Special thanks

- [KytyPS5/KytyPS5](https://github.com/KytyPS5/KytyPS5) — the PS5 translation layer this fork is
  built on.
- [InoriRus/Kyty](https://github.com/InoriRus/Kyty) — the original Kyty project.
- [shadps4-emu/shadPS4](https://github.com/shadps4-emu/shadPS4) — reference for PS4 memory
  behavior, GPU resource aliasing, cache coherency, and the AVPlayer implementation.
