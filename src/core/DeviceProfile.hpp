#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace a2d {

struct DeviceProfile {
    std::string id;
    std::string name;
    std::string templateName;
    std::string androidVersion;
    RuntimeConfig runtime;
};

class DeviceStore {
public:
    static std::vector<DeviceProfile> builtinTemplates();
    static DeviceProfile createFromTemplate(const DeviceProfile& tpl, const std::string& name,
                                              const std::string& baseDataDir);

    static Result<std::vector<DeviceProfile>> load(const std::string& path);
    static Result<void> save(const std::string& path, const std::vector<DeviceProfile>& devices);
    static std::string makeUniqueId(const std::string& seed);
};

} // namespace a2d
