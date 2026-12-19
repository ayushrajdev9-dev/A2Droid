# Development Environment Report

Recorded during Phase 1 inspection (2026-12-19).

## Host Hardware & OS

| Component | Detected Value |
|---|---|
| OS / Kernel | Linux `7.2.9-zen1-1-zen` x86_64 (PREEMPT_DYNAMIC) |
| CPU | Intel Core i3-4150 (2 cores / 4 threads, Haswell, VMX + EPT + VPID) |
| RAM | 7.4 GiB total (~4.9 GiB available at inspection) |
| GPU | Intel 4th Gen IGD (`8086:041e`), driver `i915`, `/dev/dri/renderD128` (`rw-rw-rw-`) |
| Display Session | Wayland (`wayland-1`), X11 (`:1`) |
| Vulkan | Loader 1.4.357; ICDs: `intel_hasvk`, `intel`, `lvp`, `nvidia` |
| Disk free (`/home`) | 73 GiB |

## Toolchain & Libraries

| Tool / Library | Version / Status |
|---|---|
| `g++` | GCC 16.2.1 |
| `clang++` | Installed |
| `cmake` | 4.4.4 |
| `ninja` | 1.13.2 |
| `Qt6` | 6.12.0 (`Core`, `Gui`, `Widgets`, `Network`, `Test`, `Concurrent`, `DBus`) |
| `SDL3` | 3.4.16 |
| `virglrenderer` | 1.3.0 |
| `GTest` | Installed |
| `adb` | 1.0.41 (37.0.0-android-tools) |
| `qemu-system-x86_64` | 11.1.1 (`virtio-gpu-gl-pci`, `virtio-gpu-rutabaga-pci`, `virtio-vga-gl`) |
| `qemu-img` | Installed |

## Android Runtime & Virtualization Capabilities

| Capability | Status | Notes |
|---|---|---|
| Kernel Binder IPC | `CONFIG_ANDROID_BINDER_IPC_RUST=y` | `binder` fs in `/proc/filesystems`, `CONFIG_ANDROID_BINDER_DEVICES=""` |
| `/dev/binder*` / `/dev/binderfs` | Not present | Requires privileged `mount -t binder binder /dev/binderfs` |
| Namespaces / User NS | Enabled | `CONFIG_NAMESPACES=y`, `CONFIG_USER_NS=y`, `CONFIG_USER_NS_UNPRIVILEGED=y` |
| Cgroups | Enabled | `CONFIG_CGROUPS=y` |
| OverlayFS / SquashFS | Modules (`m`) | `CONFIG_OVERLAY_FS=m`, `CONFIG_SQUASHFS=m` |
| KVM | Ready | `/dev/kvm` (`crw-rw-rw-`), `kvm_intel` loaded |
| `lxc-start` / `waydroid` | Not installed | Container launch unavailable until installed or native clone/unshare backend added in Phase 2 |

## Supported Android Images & Licensing

1. **LineageOS / Waydroid x86_64 Container Images**
   - Base: LineageOS 20 (Android 13), `system.img` + `vendor.img`, `x86_64` and `arm64`.
   - License: Host Waydroid tooling GPL-3.0; AOSP/LineageOS Apache 2.0 (+ component licenses).
   - Vanilla image is redistributable under open-source terms. GAPPS builds contain proprietary Google software (not redistributable).
2. **AOSP Generic System Image (GSI) / Emulator Images**
   - Android SDK images are subject to Android SDK License Terms.
   - Pure self-built AOSP images use Apache 2.0 (userspace) + GPL-2.0 (kernel).
3. **Policy for A2Droid**
   - A2Droid bundles no proprietary images, GMS, or DRM components.
   - Users supply or opt-in download compatible images; paths are configurable (never hardcoded).

## Architectural Implications for This Host

- Because `/dev/binder*` is unmounted and `lxc-start`/`waydroid` are absent while `/dev/kvm` + `qemu-system-x86_64` + `virglrenderer` are ready, Linux diagnostics must accurately report container readiness vs KVM availability without faking Binder support.
- Phase 2 will implement real container preflight/execution paths for Linux (and consider optional KVM/QEMU backend on Linux where Binder is unavailable, explicitly surfaced to the user).
- Host UI uses Qt 6 Widgets (not QML/WebEngine) to keep idle RAM well below 50 MB and idle CPU at 0%.
