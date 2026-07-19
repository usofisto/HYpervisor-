#include "types.hpp"

namespace sentinel::core {

const char* status_to_string(Status s) noexcept {
    switch (s) {
        case Status::Ok:               return "ok";
        case Status::NotSupported:     return "feature not supported";
        case Status::AlreadyEnabled:   return "vmx already enabled";
        case Status::NotEnabled:       return "vmx not enabled";
        case Status::InvalidParam:     return "invalid parameter";
        case Status::NoMemory:         return "out of memory";
        case Status::CpuidFailed:      return "cpuid failed";
        case Status::VmxonFailed:      return "vmxon failed";
        case Status::VmptrldFailed:    return "vmptrld failed";
        case Status::VmclearFailed:    return "vmclear failed";
        case Status::VmwriteFailed:    return "vmwrite failed";
        case Status::VmreadFailed:     return "vmread failed";
        case Status::VmlaunchFailed:   return "vmlaunch failed";
        case Status::EptBuildFailed:   return "ept build failed";
        case Status::AlignmentFault:   return "alignment fault";
        case Status::NotAligned:       return "address not page-aligned";
        case Status::DriverLoadFailed: return "driver load failed";
        case Status::IoctlFailed:      return "ioctl failed";
        case Status::NotImplemented:   return "not implemented";
    }
    return "unknown";
}

}
