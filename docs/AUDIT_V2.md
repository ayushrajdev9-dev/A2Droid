# A2Droid 2.0 Architecture Audit & Execution Plan

## Baseline Audit (from commit `6f9be44`)
- **Passing baseline**: 19/19 GTest cases (`3.65s`), including live `qemu-system-x86_64 -accel kvm` + QMP lifecycle test.
- **Working components preserved**:
  - `src/core/{Types,Result,Logger,Config,DeviceProfile}` — zero-Qt C++20 core, XDG/AppData paths, atomic writes.
  - `src/process/{ProcessRunner,ManagedProcess}` — RAII argv execution, timeouts, group kill, crash callback.
  - `src/runtime/{QmpClient,QemuVmBackend,RuntimeManager}`, `linux/{LinuxKvmBackend,LinuxContainerBackend}`, `windows/WindowsQemuBackend`.
  - `src/platform/CapabilityDetector_{linux,windows}`, `src/monitoring/ResourceMonitor`.
- **Available system libs**: `libcurl 8.22.0`, `openssl 3.6.4`, `Qt6Network 6.12.0`, `tar`, `zstd`, `adb 37.0.0`, `qemu-system-x86_64 11.1.1`, `qemu-img 11.1.1`.
- **Missing functionality to build for 2.0**:
  - Streaming SHA-256 verification (`src/security/`).
  - Image Center & format inspection (ISO/QCOW2/RAW/IMG) + async HTTP Range Download Manager (`src/images/`, `src/downloads/`).
  - Real Snapshot Manager (`qemu-img snapshot` + metadata sidecar, honest disk-only vs VM-state labeling) (`src/snapshots/`).
  - Real ADB Client (`src/adb/`) for APK Studio, File Manager, Terminal, Logcat, Device Info.
  - Instance Clone (full & linked qcow2), safe disk resize, backup export/import with manifest + SHA-256, host swap/commit monitoring, resource overcommit presets (`src/instances/`, `src/backup/`, `src/monitoring/`).
  - 12-section A2Droid 2.0 Darkmatter UI + multi-step VM Creation Wizard.

## Key Constraints Enforced
- **Zero invented image URLs**: Catalog stores verified metadata fields only and clearly marks custom/user-provided sources.
- **Honest Android boot status**: No compatible Android image exists locally; QEMU+KVM+QMP lifecycle and `qemu-img` snapshots/clones/resizes are tested against real temporary QCOW2 disks, never claimed as Android boots.
- **Resource overcommit**: Users may configure virtual RAM/CPU beyond physical host capacity with clear memory-pressure/swap warnings — never falsely presented as physically available RAM.
- **Security**: No shell concatenation, ADB loopback-only by default (`127.0.0.1`), safe deletion confirmations, never overwrite user data.
- **Lightweight**: Native Qt 6 Widgets + pure C++20 `a2droid_core` + `Qt6::Network` only for async downloads. Target ~55–75 MiB idle RSS, 0.00% idle CPU.
