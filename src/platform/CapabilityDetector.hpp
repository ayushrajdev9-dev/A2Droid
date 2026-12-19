#pragma once

#include "core/Types.hpp"

#include <string>

namespace a2d {

class CapabilityDetector {
public:
    static HostCapabilities detect();
    static std::string formatReport(const HostCapabilities& caps);
};

} // namespace a2d
