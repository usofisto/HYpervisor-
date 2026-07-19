#pragma once

#include "../core/types.hpp"

namespace sentinel::user {

struct VmxInfoView {
    bool vmx_supported;
    bool ept_supported;
    bool unrestricted_guest;
    unsigned long vmx_basic_revision;
    unsigned long vmx_basic_region_size;
    unsigned long long ept_capabilities;
    unsigned long num_cores;
    unsigned long build_version;
};

core::Status load_driver(const wchar_t* driver_path, const wchar_t* service_name) noexcept;
core::Status unload_driver(const wchar_t* service_name) noexcept;
core::Status open_device(const wchar_t* symlink, void*& handle) noexcept;
void         close_device(void* handle) noexcept;
core::Status device_ioctl(void* handle, unsigned long code, void* in_buf,
                          unsigned long in_size, void* out_buf, unsigned long out_size,
                          unsigned long* bytes_returned) noexcept;

core::Status query_vmx_info(void* handle, VmxInfoView& out) noexcept;

}
