# Changelog

Versions use `0.2.1+DDMMYYYY.BBBB`, where `DDMMYYYY` is the UTC build date and `BBBB` is the
build total. Release tags and package names use the same numbers: `sillicene-DDMMYYYY.BBBB` and
`sillicene-DDMMYYYY.BBBB-Windows-x64.zip`.

## 0.2.1+02122026

### Rendering

- Pixel shaders keep their guest wave size on the host. Wave32 fragment shaders now ask
  Vulkan for a 32-lane subgroup when the device default is 64 and subgroup-size control
  supports the fragment stage, instead of lowering lane operations for 32 lanes and then
  running them in a 64-lane subgroup. The same mismatch was reported to stall the GPU and
  end in a device-loss timeout on the clustered-lighting draw that follows the first
  compute passes, which kept the game on the loading screen.
- The device log reports `Vulkan fragment subgroup control` and the first shader that
  needs the requested size, so a run shows whether the correction applied.

### Known limitations

- The subgroup correction depends on the driver advertising the fragment stage in
  `requiredSubgroupSizeStages`. Devices that do not are left unchanged and the Wave32
  mismatch remains.
- The loading-screen fatal of the title itself, the remaining unresolved imports, the
  cold-cache pipeline stalls and the memory pressure are unaffected by this release.

## 0.2.0+29112026

First packaged release of the fork. Windows x64 only. Each CI run appends its own build
total, so the exact version is reported by the launcher and by the release tag
(`sillicene-29112026.BBBB`).

### Emulator

- Boots Grand Theft Auto VI (`PPSA38500`) to the title screen and the in-game menu at ~30 FPS.
  It does not yet get past the loading screen into the open world on the reference machine.
- Implements the `Agc*GetSize`, `AgcAcquireMemSetEngine` and `AmmCommandBufferAllocatePaForPrt`
  imports that aborted the guest early, plus the PRT page-table mapping they depend on.
- Unresolved imports are reported as diagnostics instead of terminating the process.
- Adds the x86-64 instructions the guest needs during startup.

### Overlay

- Native ImGui overlay in the present path. Left panel: frame time, 1% low, worst frame, CPU/GPU
  use, memory, build information. Right panel: per-stage shader counts (VS, PS, CS, GS, LS, HS,
  TES), pipelines, draws and dispatches.
- Enabled by default. `F2` toggles it, `Shift+F2` toggles the log panel, `--no-perf-overlay`
  starts hidden.
- Frame timing is judged against the 30 FPS cap: green from 28 to 31 FPS, yellow down to 20, red
  below. Above the cap the previous 60 FPS thresholds return, and the FPS readout keeps its
  orange accent.

### Shader startup

- Persistent Vulkan pipeline cache in `_PipelineCache/<TITLE_ID>.bin`, saved at most once a
  minute.
- Idle pipelines are evicted after 60 frames, and indirect descriptor tables are capped at
  262,144 candidates, which keeps startup memory bounded.

### Launcher and updates

- Rebranded launcher (`sillicene_launcher.exe`), emulator (`sillicene.exe`), icon and splash.
  `--splash2` restores the game's own splash images.
- Self-updater downloads this repository's release for the current platform, verifies the
  SHA-256 digest published by GitHub, validates the payload, and restores the previous files if
  an install fails.
- Builds embed the release tag and repository they came from. Source builds and dirty checkouts
  update manually; fork builds follow the repository they were built from, and
  `SILLICENE_UPDATE_REPOSITORY=owner/repo` overrides it at runtime.

### Packaging and CI

- Windows CI builds the launcher, the emulator, the updater and the regression suite, then
  publishes a release for every push to `main`.
- The release job checks that the package contains `sillicene_launcher.exe`, `sillicene.exe` and
  `kyty_updater.exe` before uploading it.
- Submodule commits are recorded in the repository, so recursive checkouts fetch the exact
  SDL3, SPIRV-Tools, fmt, ImGui, ffmpeg-core and other revisions used by the build.

### Known limitations

- Physics only advances when a frame is delivered in time; below roughly 15 FPS the loading
  sequence stalls.
- Resizable BAR is effectively required; without it the 256 MB chunk mapping path is much slower.
- Pre-rendered scenes are not MP4 and are not fully implemented.
- Cloud LOD is incorrect and the ray-traced part of the lighting is approximated.
- The boat mission stalls, and mission 5 is especially demanding.
