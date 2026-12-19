# A2Droid Architecture & Implementation Plan

## Design Principles

1. **Zero bloat**: Qt 6 Widgets + pure C++20 core (`a2droid_core` has zero Qt dependency).
2. **Event-driven, zero idle polling**: Resource monitor polls only when its screen is visible (or on manual refresh). No background daemons.
3. **Honest capability reporting**: Never assume Binder, KVM, WHPX, GPU acceleration, or Android images exist. Never silently fall back to TCG software emulation.
4. **No hardcoded paths**: All config/data/log paths resolve via XDG (`XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_STATE_HOME`) on Linux and `%APPDATA%`/`%LOCALAPPDATA%` on Windows. Tool lookups resolve through `PATH`.
5. **Safe process management**: RAII `ProcessRunner` uses `argv` arrays (`posix_spawn` / `CreateProcessW`), never shells out, enforces timeouts, and cleans up process groups.

## Layer Overview

```
ui/                 Qt 6 Widgets dark UI (thin presentation layer)
 └── src/runtime/   RuntimeManager + IRuntimeBackend
      ├── linux/    LinuxContainerBackend (Binder/namespaces/cgroups/LXC/Wayland)
      └── windows/  WindowsQemuBackend (QEMU + WHPX + VirtIO)
 ├── src/platform/  CapabilityDetector (Linux /proc+/sys+/dev, Windows Win32/WHPX)
 ├── src/process/   ProcessRunner (RAII argv executor, timeout, group kill)
 ├── src/monitoring/ResourceMonitor (on-demand RSS/CPU/host RAM)
 └── src/core/      Types, Result<T>, Logger, Config
```

## Phase 2 Status & Unsupported Capabilities

Implemented:
- `ManagedProcess` (`src/process/ManagedProcess.{hpp,cpp}`): RAII long-lived process supervisor, non-blocking pipe drain, unexpected exit detection.
- `QmpClient` (`src/runtime/QmpClient.{hpp,cpp}`): QMP handshake (`qmp_capabilities`), `query-status`, `system_powerdown`, `system_reset`, `quit` over Unix socket (Linux) / named pipe (Windows).
- `QemuVmBackend` (`src/runtime/QemuVmBackend.{hpp,cpp}`): shared QEMU lifecycle engine with non-overwriting sparse `userdata.qcow2` provisioning, free-space guard (`>= 512 MiB`), graceful shutdown (`system_powerdown` -> `quit` -> `SIGTERM` -> `SIGKILL`), QMP socket cleanup.
- `LinuxKvmBackend` (`src/runtime/linux/LinuxKvmBackend.{hpp,cpp}`): priority-1 Linux VM backend (`/dev/kvm` verified; refuses silent TCG fallback).
- `WindowsQemuBackend` (`src/runtime/windows/WindowsQemuBackend.{hpp,cpp}`): delegates to `QemuVmBackend` with WHPX acceleration.
- `LinuxContainerBackend` (`src/runtime/linux/LinuxContainerBackend.{hpp,cpp}`): real Binder/binderfs/namespace/cgroup v2/Wayland/LXC preflight + LXC config generator with cgroup v2 limits + `ManagedProcess` supervision.
- `DeviceStore` (`src/core/DeviceProfile.{hpp,cpp}`): persistent virtual device profiles with built-in templates and isolated per-device data dirs.

Explicitly unsupported / gated on current host:
- **Android guest boot verification**: no compatible Android disk image (`.qcow2`/`.img`/`.iso`) exists on this machine yet. QEMU+KVM+QMP lifecycle was tested with an empty test disk only — Android boot & ADB connectivity are NOT yet verified.
- **Linux container launch**: kernel has `CONFIG_ANDROID_BINDER_IPC_RUST=y` with `CONFIG_ANDROID_BINDER_DEVICES=""` and no mounted `/dev/binderfs`; `lxc-start` is not installed.
- **QEMU SDL display backend**: local QEMU `11.1.1` package exposes `gtk`/`egl-headless`/`none` (no `sdl`), so `QemuVmBackend` uses `gtk,gl=on` (or `none` when headless).
- **Phase 3/4 emulator controls**: GPS/Battery/Network/Camera/Sensors injection, APK install/uninstall, file transfer, clipboard sync, live snapshot actions, and embedded Wayland/SDL3 guest viewport remain cleanly staged and gated in the UI until Phases 3–4.
- **Windows WHPX runtime execution**: code compiles cleanly behind `#ifdef _WIN32`, not executed on this Linux host.

## Roadmap

- **Phase 1 — Foundation** *(current)*: Repo, CMake+Ninja, `a2droid_core`, Logger, Config, Result, ProcessRunner, ResourceMonitor, Linux/Windows CapabilityDetector, RuntimeManager + backend preflight skeletons (no fake starts), Qt 6 dark UI (6 screens), GTest suite, baseline RAM/CPU measurement.
- **Phase 2 — Runtime**: Full Linux container launch/teardown (Wayland socket bind, binderfs check/helper, cgroups v2 memory/CPU limits, storage overlay), Windows QEMU+WHPX lifecycle (QMP socket control, VirtIO-blk/net/gpu/input, snapshot/clean shutdown). Optional Linux QEMU+KVM backend when Binder is absent.
- **Phase 3 — Android Integration**: Async `AdbClient` (over `adb` CLI or direct ADB TCP protocol), APK install/uninstall, package listing, push/pull file transfer, clipboard sync, persistent `userdata` image management.
- **Phase 4 — Graphics**: VirGL / Vulkan / OpenGL acceleration negotiation, SDL3 or Wayland subsurface display integration, dynamic resolution & DPI scaling, keyboard/mouse/touch forwarding.
- **Phase 5 — Optimization**: Profile RSS/PSS/heap, eliminate wakes/allocations, optimize startup time, benchmark frame times, audit leaks (ASan/LSan).
- **Phase 6 — Distribution**: AppImage / Arch PKGBUILD / deb/rpm, Windows MSI/portable zip, reproducible builds, user & packaging docs.
