# A2Droid

Ultra-lightweight, open-source Android runtime and emulator manager built in **C++20** and **Qt 6 Widgets**.

> **Core philosophy: Do less, use less, run faster.**

## Architecture

- **Linux**: Container-based Android backend (Binder/BinderFS, namespaces, cgroups v2, Wayland, LXC/Waydroid).
- **Windows**: Hardware-accelerated VM backend (`QEMU` + `WHPX` + VirtIO). Never silently falls back to slow software emulation.
- **Core (`a2droid_core`)**: Zero Qt dependencies, pure C++20.
- **UI (`a2droid`)**: Minimal dark Qt 6 Widgets interface with zero idle polling.

## Build (Linux / Windows)

```bash
chmod +x scripts/build.sh
./scripts/build.sh
```

Or manually:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
```

Options:
- `-DA2DROID_BUILD_UI=OFF` — build headless core + tests without Qt 6.
- `-DA2DROID_BUILD_TESTS=OFF` — skip GTest suite.

## Current Status

**Phase 1 — Foundation** complete:
- Repository layout, CMake + Ninja build, MIT license.
- Thread-safe ring-buffered logger with optional file sink.
- Atomic config store with XDG / AppData path resolution and strict input validation.
- Real Linux host capability detector (Binder/BinderFS, kernel config, namespaces, cgroups v2, OverlayFS/SquashFS, Wayland, KVM, GPU render node, Vulkan ICDs, PATH tool versions) and Windows WHPX detector.
- RAII `ProcessRunner` (no shell injection, timeouts, process-group kill).
- On-demand `ResourceMonitor` (host RSS/Peak RSS/CPU separated from guest memory).
- `RuntimeManager` + honest backend preflight checks (no fake starts).
- Dark Qt 6 Widgets shell (Dashboard, Runtime Status, Android Display, Resource Monitor, Settings, Diagnostics).
- GTest unit test suite.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/ENVIRONMENT_REPORT.md](docs/ENVIRONMENT_REPORT.md).

## License

MIT — see [LICENSE](LICENSE).
