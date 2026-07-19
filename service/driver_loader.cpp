#include "driver_loader.hpp"
#include "../driver/ioctl.hpp"

#include <windows.h>
#include <string>

namespace sentinel::user {

core::Status load_driver(const wchar_t* driver_path, const wchar_t* service_name) noexcept {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!scm) return core::Status::DriverLoadFailed;

    SC_HANDLE svc = CreateServiceW(scm, service_name, service_name,
                                   SERVICE_ALL_ACCESS,
                                   SERVICE_KERNEL_DRIVER,
                                   SERVICE_DEMAND_START,
                                   SERVICE_ERROR_NORMAL,
                                   driver_path, nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!svc) {
        svc = OpenServiceW(scm, service_name, SERVICE_ALL_ACCESS);
        if (!svc) { CloseServiceHandle(scm); return core::Status::DriverLoadFailed; }
    }
    if (!StartServiceW(svc, 0, nullptr)) {
        DWORD err = GetLastError();
        if (err != ERROR_SERVICE_ALREADY_RUNNING) {
            CloseServiceHandle(svc); CloseServiceHandle(scm);
            return core::Status::DriverLoadFailed;
        }
    }
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return core::Status::Ok;
}

core::Status unload_driver(const wchar_t* service_name) noexcept {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!scm) return core::Status::DriverLoadFailed;
    SC_HANDLE svc = OpenServiceW(scm, service_name, SERVICE_ALL_ACCESS);
    if (!svc) { CloseServiceHandle(scm); return core::Status::Ok; }

    SERVICE_STATUS ss{};
    ControlService(svc, SERVICE_CONTROL_STOP, &ss);
    DeleteService(svc);
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return core::Status::Ok;
}

core::Status open_device(const wchar_t* symlink, void*& handle) noexcept {
    HANDLE h = CreateFileW(symlink, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return core::Status::IoctlFailed;
    handle = static_cast<void*>(h);
    return core::Status::Ok;
}

void close_device(void* handle) noexcept {
    if (handle) CloseHandle(static_cast<HANDLE>(handle));
}

core::Status device_ioctl(void* handle, unsigned long code, void* in_buf,
                          unsigned long in_size, void* out_buf, unsigned long out_size,
                          unsigned long* bytes_returned) noexcept {
    DWORD bytes = 0;
    BOOL ok = DeviceIoControl(static_cast<HANDLE>(handle), code,
                              in_buf, in_size, out_buf, out_size,
                              &bytes, nullptr);
    if (bytes_returned) *bytes_returned = bytes;
    return ok ? core::Status::Ok : core::Status::IoctlFailed;
}

core::Status query_vmx_info(void* handle, VmxInfoView& out) noexcept {
    sentinel::driver::VmxInfoRequest req{};
    unsigned long got = 0;
    auto st = device_ioctl(handle, IOCTL_SENTINEL_GET_INFO,
                           nullptr, 0, &req, sizeof(req), &got);
    if (st != core::Status::Ok) return st;
    out.vmx_supported          = req.vmx_supported != 0;
    out.ept_supported          = req.ept_supported != 0;
    out.unrestricted_guest     = req.unrestricted_guest != 0;
    out.vmx_basic_revision     = req.vmx_basic_revision;
    out.vmx_basic_region_size  = req.vmx_basic_region_size;
    out.ept_capabilities       = req.ept_capabilities;
    out.num_cores              = req.num_cores;
    out.build_version          = req.build_version;
    return core::Status::Ok;
}

}
