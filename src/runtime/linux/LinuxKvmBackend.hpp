#pragma once

#include "runtime/QemuVmBackend.hpp"

namespace a2d {

class LinuxKvmBackend final : public QemuVmBackend {
public:
    LinuxKvmBackend();
};

} // namespace a2d
