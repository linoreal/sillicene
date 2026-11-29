# Sillicene — agent instructions

This file is the project-level guide for AI agents and contributors. The detailed
diagnostic diary is `agents/notes.md` (local-only, listed in `.gitignore`); read
it before changing runtime code.

## Project
- Sillicene is a PS5 emulator (KytyPS5 fork) for Windows/Linux/macOS.
- Version scheme: `0.2.0+DDMMYYYY.BBBB` (build counter is per build directory).
- Targets: `sillicene_emulator` -> `sillicene` (Windows) / `kyty_emulator` (other OS),
  `launcher` -> `sillicene_launcher`, `sillicene_updater` -> `kyty_updater`,
  `sillicene_tests` (custom target) plus many `*_tests` executables.

## Build (Windows)
- clang-cl only; MSVC `cl.exe` is not supported. Use Ninja.
- Entry point: `_Build/build.bat` (sets up vcvars64, PATH, runs cmake --build).
- Or manually: `cmake -S . -B _Build/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2022_64"`, then `cmake --build _Build/build --target sillicene_emulator`.
- `glslang`/`glslangValidator` must be on PATH at configure time.
- Qt 6.8+ required only for the launcher/updater.

## Rules for agents
- Do not modify source code without a validated build and a focused pull request.
- One correction per pull request; validate each change before continuing.
- `agents/notes.md` is append-only. Never rewrite it; append a dated entry using
  `AAAA/MM/DD @ HH:MM:SS - [cliente - modelo] título`.
- `agents/` is gitignored; the diary is local-only.
- The performance overlay and telemetry are core product features: never remove them.
- Do not run games or launch the emulator unless explicitly asked.

## Key paths
- `src/emulator.cpp` — startup flow (Init, Run, Execute).
- `src/common/subsystems.h` — subsystem lifecycle registration (auto-timed for diagnostics).
- `src/common/diagnostics.h` — startup diagnostic registry (errors, exceptions, unavailable
  components, memory, graphics failures).
- `src/graphics/host_gpu/vulkanCommon.cpp` — central Vulkan failure hook.
- `src/common/assert.cpp` — fatal error path; writes the diagnostic report before exiting.
- `tests/DiagnosticsTests.cpp` — unit tests for the diagnostics module.

## Diagnostics
- CLI: `--diagnostics` (print report at startup) and `--diagnostics-file <path>` (JSON).
- Report includes startup stages, component status, memory snapshot, recent log tail.
- Record new unavailable components with `Common::Diagnostics::Record(...)`.
- Record graphics failures with `Common::Diagnostics::RecordGraphicsFailure(...)`.

## Notes on stale names
- On Windows the emulator binary is `sillicene.exe`; on Linux/macOS it is `kyty_emulator`.
- The CTest suite is `sillicene_tests`; orphan test targets are `EXCLUDE_FROM_ALL`.
