# A2Droid — Product Context

## Core Job
A2Droid is an ultra-lightweight, open-source Android virtual device manager and runtime studio for Linux and Windows. It combines Genymotion Desktop's device-centric workflow and hardware control surface with minimal host overhead (C++20 core, Qt 6 Widgets UI, zero Electron/Docker/daemon bloat).

## Audience & Mode
- **Audience**: Android developers, QA engineers, and power users running local virtual Android devices on Linux (KVM/QEMU or Binder container) and Windows (WHPX/QEMU).
- **Mode**: **Operate** — precision, scannability, density, familiar device-manager ergonomics, honest real-time status.

## Design Direction
- **Reference requested by user**: Genymotion Desktop workflow and full control surface (Device Manager, device templates, emulator workspace, vertical hardware control rail for GPS/Battery/Network/Camera/Sensors/Apps/Files/Snapshots, Runtime Preflight, Performance Monitor, Diagnostics/Logs, Settings).
- **Palette**: Dark technical studio (graphite canvas `#13161B`, recessed rail `#0E1115`, elevated surface `#1A1E26`, hairline `#262C36`, crisp slate text `#E6EAF0`, muted `#8A94A6`, calm electric blue primary `#3B82F6` with semantic green/amber/red status pills).
- **Typography**: Clean system sans with tight scale (11–20px), tabular alignment for metrics/specs, monospace strictly for logs, paths, commands, and identifiers.
- **Iconography**: Custom single-weight crisp `QPainter` vector icons (zero emoji/Unicode icons, zero `Qt6Svg` extra RAM overhead).

## Non-Negotiable Truth Rules
- Never simulate a running Android guest or fake sensor/ADB injection.
- Never silently fall back to slow TCG software emulation.
- Never overwrite existing user data or `userdata.qcow2`.
- Keep host RAM around ~50–65 MiB idle and idle CPU at 0.00% (no polling when Resource Monitor is hidden).
