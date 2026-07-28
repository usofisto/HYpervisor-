#include "../service/driver_loader.hpp"
#include "../core/cpuid.hpp"
#include "../core/types.hpp"
#include "../driver/ioctl.hpp"
#include "../driver/event_log.hpp"
#include "../syscall/syscall_table_nt.hpp"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <thread>
#include <chrono>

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

// ── Dashboard / Monitor ──────────────────────────────────────────────────

static int run_monitor() {
    void* h = nullptr;
    auto st = sp::user::open_device(L"\\\\.\\SentinelHv0", h);
    if (st != sp::core::Status::Ok) {
        std::fprintf(stderr, "Failed to connect to SentinelHv driver: %s\n", sp::core::status_to_string(st));
        return 1;
    }

    std::printf("\x1b[36m[SentinelHv] \x1b[0mLive event stream started. Press Ctrl+C to exit.\n\n");

    const u32 max_events = 64;
    std::vector<u8> buffer(sizeof(sp::driver::EventBufferRequest) + max_events * sizeof(sp::driver::HvEvent));
    auto* req = reinterpret_cast<sp::driver::EventBufferRequest*>(buffer.data());

    u64 total_syscalls = 0;
    u64 total_ept = 0;

    while (true) {
        req->max_events = max_events;
        req->events_read = 0;
        req->events_pending = 0;

        unsigned long bytes_ret = 0;
        st = sp::user::device_ioctl(h, IOCTL_SENTINEL_READ_EVENTS, req, sizeof(sp::driver::EventBufferRequest),
                                    buffer.data(), (unsigned long)buffer.size(), &bytes_ret);
        
        if (st == sp::core::Status::Ok && req->events_read > 0) {
            auto* events = reinterpret_cast<sp::driver::HvEvent*>(req + 1);
            for (u32 i = 0; i < req->events_read; ++i) {
                const auto& ev = events[i];
                if (ev.type == sp::driver::EventType::Syscall) {
                    total_syscalls++;
                    const char* name = sp::syscall::nt_syscall_name(ev.syscall.sysnum);
                    const char* action = (ev.syscall.action == 1) ? "\x1b[31mBLOCK\x1b[0m" : "\x1b[32mTRACE\x1b[0m";
                    std::printf("\x1b[90m[%08x] \x1b[35m[CORE %u]\x1b[0m SYSCALL %-20s %s RIP: 0x%016llx A0: 0x%llx\n",
                                (u32)ev.timestamp, ev.core_id, name, action, ev.syscall.rip, ev.syscall.arg0);
                } else if (ev.type == sp::driver::EventType::EptViolation) {
                    total_ept++;
                    std::printf("\x1b[90m[%08x] \x1b[35m[CORE %u]\x1b[0m \x1b[31mEPT_VIO\x1b[0m GPA: 0x%016llx GVA: 0x%016llx QUAL: 0x%llx\n",
                                (u32)ev.timestamp, ev.core_id, ev.ept.guest_phys, ev.ept.guest_virt, ev.ept.qualification);
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    
    sp::user::close_device(h);
    return 0;
}

// ── EPT Hooking ──────────────────────────────────────────────────────────

static int run_hook(const char* phys_addr_hex) {
    void* h = nullptr;
    auto st = sp::user::open_device(L"\\\\.\\SentinelHv0", h);
    if (st != sp::core::Status::Ok) {
        std::fprintf(stderr, "Failed to connect to SentinelHv driver: %s\n", sp::core::status_to_string(st));
        return 1;
    }

    sp::driver::EptHookRequest req{};
    req.guest_phys = std::strtoull(phys_addr_hex, nullptr, 16);
    req.hook_read = 0;
    req.hook_write = 0;
    req.hook_exec = 1;

    unsigned long bytes_ret = 0;
    st = sp::user::device_ioctl(h, IOCTL_SENTINEL_EPT_HOOK, &req, sizeof(req), nullptr, 0, &bytes_ret);
    
    if (st == sp::core::Status::Ok) {
        std::printf("\x1b[32m[+] EPT execute-only hook applied to GPA 0x%016llx\x1b[0m\n", req.guest_phys);
    } else {
        std::printf("\x1b[31m[-] EPT hook failed: %s\x1b[0m\n", sp::core::status_to_string(st));
    }

    sp::user::close_device(h);
    return (st == sp::core::Status::Ok) ? 0 : 1;
}

static void usage() {
    std::printf("SentinelHv CLI\n");
    std::printf("  info                          Show VMX/EPT capabilities of the host CPU\n");
    std::printf("  install <path\\to\\sys>         Load driver and init hypervisor\n");
    std::printf("  monitor                       Live stream of intercepted syscalls & EPT violations\n");
    std::printf("  hook <phys_addr_hex>          Install an EPT execute-only hook on GPA\n");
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
    } else if (cmd == "monitor") {
        // Enable ANSI colors in Windows console
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD dwMode = 0;
        if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &dwMode)) {
            SetConsoleMode(hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
        return run_monitor();
    } else if (cmd == "hook") {
        if (argc < 3) { std::fprintf(stderr, "hook: missing <phys_addr_hex>\n"); return 1; }
        return run_hook(argv[2]);
    } else if (cmd == "test") {
        return std::system("sentinel-test.exe");
    } else {
        usage();
        return 1;
    }
}
