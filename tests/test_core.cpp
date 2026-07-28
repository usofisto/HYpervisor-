#include "../core/cpuid.hpp"
#include "../vmx/vmcs.hpp"
#include "../vmx/vmcs_fields.hpp"
#include "../ept/ept.hpp"
#include "../syscall/syscall.hpp"
#include "../vmexit/vmexit.hpp"
#include "../core/types.hpp"

#include <cstdio>
#include <cstring>
#include <cassert>
#include <new>

using namespace sentinel::core;
using namespace sentinel::vmx;
using namespace sentinel::ept;
using namespace sentinel::syscall;
using namespace sentinel::vmexit;

static int failures = 0;
static int total    = 0;

#define CHECK(expr) do {                                                     \
    total++;                                                                 \
    if (!(expr)) {                                                           \
        std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr);\
        failures++;                                                          \
    }                                                                        \
} while (0)

static void test_cpu_identity() {
    std::printf("== test_cpu_identity ==\n");
    auto caps = probe_vmx_capabilities();
    std::printf("  intel cpu     : %s\n", is_intel_cpu() ? "yes" : "no");
    std::printf("  vmx supported : %s\n", caps.supported ? "yes" : "no");
    std::printf("  ept supported : %s\n", caps.ept_supported ? "yes" : "no");
    std::printf("  unrestr guest : %s\n", caps.unrestricted_guest ? "yes" : "no");
    std::printf("  vmx_basic_rev : 0x%08x\n", caps.vmx_basic_revision);
    std::printf("  vmx_region_sz : %u bytes\n", caps.vmx_basic_region_size);
    std::printf("  ept_cap       : 0x%016llx\n", (unsigned long long)caps.ept_capabilities);
    CHECK(is_intel_cpu());
    CHECK(caps.supported);
    CHECK(caps.ept_supported);
    CHECK(caps.vmx_basic_region_size >= 4096);
}

static void test_vmcs_field_encoding() {
    std::printf("== test_vmcs_field_encoding ==\n");
    CHECK(static_cast<u32>(VmcsField::GuestRIP)        == 0x681Eu);
    CHECK(static_cast<u32>(VmcsField::GuestRSP)        == 0x681Cu);
    CHECK(static_cast<u32>(VmcsField::GuestRFLAGS)     == 0x6820u);
    CHECK(static_cast<u32>(VmcsField::GuestCR0)        == 0x6800u);
    CHECK(static_cast<u32>(VmcsField::GuestCR3)        == 0x6802u);
    CHECK(static_cast<u32>(VmcsField::GuestCR4)        == 0x6804u);
    CHECK(static_cast<u32>(VmcsField::PinBasedVMExecControls)  == 0x4000u);
    CHECK(static_cast<u32>(VmcsField::CPUBasedVMExecControls)  == 0x4002u);
    CHECK(static_cast<u32>(VmcsField::SecondaryVMExecControls) == 0x401Eu);
    CHECK(static_cast<u32>(VmcsField::VMExitControls)          == 0x400Cu);
    CHECK(static_cast<u32>(VmcsField::VMEntryControls)         == 0x4012u);
    CHECK(static_cast<u32>(VmcsField::MSRBitmapAddress)        == 0x2004u);
    CHECK(static_cast<u32>(VmcsField::EPTPointer)              == 0x201Au);
    CHECK(static_cast<u32>(VmcsField::VMExitReason)            == 0x4402u);
    CHECK(Vmcs::field_class(VmcsField::GuestRIP) == 0);
    CHECK(Vmcs::field_class(VmcsField::HostCR0)  == 1);
    CHECK(Vmcs::field_width(VmcsField::GuestRIP) == 64);
    CHECK(Vmcs::field_width(VmcsField::PinBasedVMExecControls) == 32);
}

static void test_control_encoding() {
    std::printf("== test_control_encoding ==\n");
    u32 fixed0 = 0x00000016u;
    u32 fixed1 = 0x07FFFFFFu;
    u32 true_ctl = 0;
    u32 encoded = 0;
    auto st = Vmcs::encode_control(true_ctl, fixed0, fixed1, encoded);
    CHECK(st == Status::Ok);
    CHECK(encoded == 0x00000016u);

    true_ctl = 0x100u;
    Vmcs::encode_control(true_ctl, fixed0, fixed1, encoded);
    CHECK(encoded == (0x100u | 0x16u));

    true_ctl = 0x90000000u;
    Vmcs::encode_control(true_ctl, fixed0, fixed1, encoded);
    CHECK(encoded == 0x00000016u);
}

static void test_exit_reasons() {
    std::printf("== test_exit_reasons ==\n");
    CHECK(std::strcmp(Vmcs::exit_reason_name(10),  "Cpuid") == 0);
    CHECK(std::strcmp(Vmcs::exit_reason_name(12),  "Hlt")   == 0);
    CHECK(std::strcmp(Vmcs::exit_reason_name(18),  "Vmcall") == 0);
    CHECK(std::strcmp(Vmcs::exit_reason_name(28),  "ControlRegisterAccess") == 0);
    CHECK(std::strcmp(Vmcs::exit_reason_name(31),  "Rdmsr") == 0);
    CHECK(std::strcmp(Vmcs::exit_reason_name(32),  "Wrmsr") == 0);
    CHECK(std::strcmp(Vmcs::exit_reason_name(48),  "EptViolation") == 0);
    CHECK(std::strcmp(Vmcs::exit_reason_name(49),  "EptMisconfiguration") == 0);
}

static void test_msr_bitmap() {
    std::printf("== test_msr_bitmap ==\n");
    u8 bm[4096];
    std::memset(bm, 0, sizeof(bm));
    install_msr_bitmap(bm);
    // LSTAR = 0xC0000082, index = 0x82 = 130
    // Write bitmap region starts at offset 0x0C00
    // Byte: 0x0C00 + 130/8 = 0x0C00 + 16 = 0x0C10 = 3088
    // Bit:  130 % 8 = 2
    u32 lstar_index = 0xC0000082u - 0xC0000000u; // 0x82 = 130
    u32 lstar_byte = 0x0C00 + lstar_index / 8;   // 0x0C10 = 3088
    u32 lstar_bit  = lstar_index % 8;             // 2
    CHECK(lstar_byte < 4096);
    CHECK(bm[lstar_byte] & (1u << lstar_bit));
    set_lstar_intercept(bm, false);
    CHECK((bm[lstar_byte] & (1u << lstar_bit)) == 0);
    set_lstar_intercept(bm, true);
    CHECK(bm[lstar_byte] & (1u << lstar_bit));
}

static void test_ept_split() {
    std::printf("== test_ept_split ==\n");
    // Test EPT init and identity map
    EptPageTable pml4{};
    u64 pml4_phys = reinterpret_cast<u64>(&pml4);
    EptState s;
    auto st = init(s, pml4_phys);
    CHECK(st == Status::Ok);
    CHECK(s.pml4_phys == pml4_phys);
    CHECK(s.ready == false); // will be true after build_identity_map
    CHECK(s.pml4 == &pml4);

    st = build_identity_map(s);
    CHECK(st == Status::Ok);
    CHECK(s.ready == true);

    // Test PTE flags
    CHECK(EptPte::Read    == 0x01u);
    CHECK(EptPte::Write   == 0x02u);
    CHECK(EptPte::Execute == 0x04u);
    CHECK(EptPte::Large   == 0x80u);
    CHECK(EptPte::DefaultRWX == 0x07u);

    // Test EPT pointer helper
    CHECK(pointer_to_pml4(s) == pml4_phys);

    // Test set_ept_pml4
    EptPageTable pml4b{};
    u64 pml4b_phys = reinterpret_cast<u64>(&pml4b);
    set_ept_pml4(s, pml4b_phys);
    CHECK(s.pml4 == &pml4b);
    CHECK(s.pml4_phys == pml4b_phys);

    // Test ept_mt_for
    CHECK(ept_mt_for(0) == 0); // UC
    CHECK(ept_mt_for(1) == 4); // WC
    CHECK(ept_mt_for(6) == 0); // UC-
    CHECK(ept_mt_for(7) == 6); // WB

    // Test hook state defaults
    CHECK(s.hook_count == 0);
    CHECK(!is_hooked(s, 0x1000));

    // Test unhook with no hook active
    st = unhook_page_by_gpa(s, 0x1000);
    CHECK(st == Status::NotEnabled);
}

static void test_syscall_dispatch() {
    std::printf("== test_syscall_dispatch ==\n");
    SyscallEvent ev{};
    // Test a tracing syscall: NtCreateFile is 0x05B in Win10
    auto st = dispatch_syscall(0, 0x05B, 0, 0, 0, 0, 0, 0, ev);
    CHECK(st == Status::Ok);
    CHECK(ev.action == SyscallAction::Trace);
    CHECK(std::strcmp(syscall_name(0x05B), "NtCreateFile") == 0);
    
    // Test an allow syscall: NtAccessCheck (0x000)
    st = dispatch_syscall(0, 0x000, 0, 0, 0, 0, 0, 0, ev);
    CHECK(st == Status::Ok);
    CHECK(ev.action == SyscallAction::Allow);
    CHECK(std::strcmp(syscall_name(0), "NtAccessCheck") == 0);
    
    // Out of bounds check
    CHECK(std::strcmp(syscall_name(9999), "NtUnknown") == 0);
}

static void test_vmexit_cpuid() {
    std::printf("== test_vmexit_cpuid ==\n");
    VmExitContext ctx{};
    ctx.rax = 0;
    ctx.rcx = 0;
    u64 delta = 0;
    auto st = handle_cpuid(ctx, delta);
    CHECK(st == Status::Ok);
    CHECK(delta == 2);
    CHECK(ctx.rax > 0);  // CPUID.0 returns max standard leaf in EAX
}

int main() {
    std::printf("SentinelHv self-test suite\n");
    std::printf("Built on: %s %s\n", __DATE__, __TIME__);
    std::printf("Compiler : %s\n", __VERSION__ ? __VERSION__ : "msvc");
    test_cpu_identity();
    test_vmcs_field_encoding();
    test_control_encoding();
    test_exit_reasons();
    test_msr_bitmap();
    test_ept_split();
    test_syscall_dispatch();
    test_vmexit_cpuid();

    std::printf("\nResult: %d / %d passed, %d failed\n", total - failures, total, failures);
    return failures == 0 ? 0 : 1;
}
