#include "runtime/linux/LinuxKvmBackend.hpp"

namespace a2d {

LinuxKvmBackend::LinuxKvmBackend() : QemuVmBackend(QemuPlatformMode::LinuxKvm) {}

} // namespace a2d
