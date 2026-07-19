#include "../service/driver_loader.hpp"
#include "../core/cpuid.hpp"
#include "../core/types.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace sp = sentinel;

static int run_info() {
    sp::user::VmxInfoView v{};
    sp::core::VmxCapabilities caps = sp::core::probe_vmx_capabilities();
    v.vmx_supported          = caps.supported;
    v.ept_supported          = caps.ept_supported;
    v.unrestricted_guest     = caps.unrestricted_guest;
    v.vmx_basic_revision     = caps.vmx_basic_revision;
    v.vmx_basic_region_size  = caps.vmx_basic_region_size;
    v.ept_capabilities       = caps.ept_capabilities;
    v.num_cores              = 1;
    v.build_version          = 0x00010000u;
    std::printf("CPU       : %s\n", sp::core::is_intel_cpu() ? "Intel" : "Unknown");
    std::printf("VMX       : %s\n", v.vmx_supported ? "supported" : "NOT supported");
    std::printf("EPT       : %s\n", v.ept_supported ? "supported" : "NOT supported");
    std::printf("UGuest    : %s\n", v.unrestricted_guest ? "yes" : "no");
    std::printf("Region    : %lu bytes\n", v.vmx_basic_region_size);
    std::printf("Revision  : 0x%08lx\n", v.vmx_basic_revision);
    std::printf("EPT caps  : 0x%016llx\n", (unsigned long long)v.ept_capabilities);
    return v.vmx_supported ? 0 : 1;
}

static int run_install(const wchar_t* driver_path) {
    const wchar_t* service_name = L"SentinelHv";
    auto st = sp::user::load_driver(driver_path, service_name);
    if (st != sp::core::Status::Ok) {
        std::fprintf(stderr, "load_driver failed: %s\n", sp::core::status_to_string(st));
        return 2;
    }
    void* h = nullptr;
    st = sp::user::open_device(L"\\\\.\\SentinelHv0", h);
    if (st != sp::core::Status::Ok) {
        std::fprintf(stderr, "open_device failed: %s\n", sp::core::status_to_string(st));
        sp::user::unload_driver(service_name);
        return 3;
    }
    sp::user::VmxInfoView v{};
    st = sp::user::query_vmx_info(h, v);
    sp::user::close_device(h);
    sp::user::unload_driver(service_name);
    if (st != sp::core::Status::Ok) {
        std::fprintf(stderr, "query_vmx_info failed: %s\n", sp::core::status_to_string(st));
        return 4;
    }
    std::printf("Driver version: 0x%08lx\n", v.build_version);
    return 0;
}

static void usage() {
    std::printf("sentinel-cli <command> [args]\n");
    std::printf("  info                          Show VMX/EPT capabilities of the host CPU\n");
    std::printf("  install <path\\to\\SentinelHv.sys>\n");
    std::printf("                                Load the WDM driver and query VMX info via IOCTL\n");
    std::printf("  test                          Run the in-process test suite\n");
}

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 1; }
    std::string cmd = argv[1];
    if (cmd == "info") {
        return run_info();
    } else if (cmd == "install") {
        if (argc < 3) { std::fprintf(stderr, "install: missing <driver.sys> path\n"); return 1; }
        std::wstring wpath;
        for (const char* p = argv[2]; *p; ++p) wpath.push_back(static_cast<wchar_t>(*p));
        return run_install(wpath.c_str());
    } else if (cmd == "test") {
        return std::system("sentinel-test.exe");
    } else {
        usage();
        return 1;
    }
}
