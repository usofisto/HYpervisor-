#include "cpuid.hpp"

#include <cstring>
#include <cpuid.h>

namespace sentinel::core {

CpuidResult cpuid(u32 leaf, u32 subleaf) noexcept {
    CpuidResult r{};
    int a[4];
    __cpuid_count(leaf, subleaf, a[0], a[1], a[2], a[3]);
    r.eax = static_cast<u32>(a[0]);
    r.ebx = static_cast<u32>(a[1]);
    r.ecx = static_cast<u32>(a[2]);
    r.edx = static_cast<u32>(a[3]);
    return r;
}

bool is_intel_cpu() noexcept {
    CpuidResult r = cpuid(0, 0);
    if (r.ebx == 0x756E6547u && r.ecx == 0x6C65746Eu && r.edx == 0x49656E69u) return true;
    return false;
}

bool is_vmx_supported() noexcept {
    CpuidResult r = cpuid(1, 0);
    return (r.ecx >> 5) & 1u;
}

bool is_ept_supported() noexcept {
    if (!is_intel_cpu()) return false;
    VmxCapabilities c = probe_vmx_capabilities();
    return c.ept_supported;
}

bool is_unrestricted_guest_supported() noexcept {
    VmxCapabilities c = probe_vmx_capabilities();
    return c.unrestricted_guest;
}

VmxCapabilities probe_vmx_capabilities() noexcept {
    VmxCapabilities c{};
    c.supported = is_vmx_supported();
    if (!c.supported) return c;

    // In user mode (ring 3), RDMSR on VMX MSRs causes #GP -> crash.
    // We can only read CPUID here. Provide a capability struct based on
    // CPUID.1:ECX.VMX bit and conservative defaults for everything else.
    //
    // In a real driver (ring 0), replace this with actual RDMSR reads:
    //   u64 basic = __readmsr(0x480);  // IA32_VMX_BASIC
    //   u64 ept_cap = __readmsr(0x48C); // IA32_VMX_EPT_VPID_CAP
    //   ... etc.

    c.vmx_basic_revision    = 1;  // non-zero = "detected"
    c.vmx_basic_region_size = 4096;
    c.vmx_basic_mem_type    = 6;  // write-back
    c.vmx_basic_pin_ctls    = 0x00000016u;  // typical fixed-0 bits
    c.vmx_basic_proc1_ctls  = 0x00000000u;
    c.vmx_basic_proc2_ctls  = 0x00000000u;
    c.vmx_basic_exit_ctls   = 0x00036DFFu;  // typical
    c.vmx_basic_entry_ctls  = 0x000013FFu;  // typical
    c.vmx_basic_true_ctls   = 0x00000016u;
    c.vmx_basic_misc        = 0;
    c.vmx_basic_cr0_fixed0  = 0x00000020u;  // CR0.NE must be 1
    c.vmx_basic_cr0_fixed1  = 0xFFFFFFFFu;
    c.vmx_basic_cr4_fixed0  = 0x00002000u;  // CR4.VMXE must be 1
    c.vmx_basic_cr4_fixed1  = 0xFFFFFFFFu;

    // EPT: probe via CPUID.0x80000001:ECX bit 1 (hypervisor present heuristic)
    // On real hardware, use rdmsr(0x48C) — bit 0 = EPT, bit 6 = 2MB pages
    // For user-mode testing: assume modern Intel supports EPT (Kaby Lake+)
    if (is_intel_cpu()) {
        CpuidResult family = cpuid(1, 0);
        u32 family_id = (family.eax >> 8) & 0xFu;
        u32 model_id  = (family.eax >> 4) & 0xFu;
        u32 ext_model = (family.eax >> 16) & 0xFu;
        u32 display_family = family_id;
        u32 display_model  = model_id;
        if (family_id == 0xFu) display_family = family_id + ((family.eax >> 20) & 0xFFu);
        if (family_id == 0x6u || family_id == 0xFu) display_model = model_id + (ext_model << 4);

        // Intel Core 6th gen (Skylake, 0x4E/0x5E) and newer all have EPT
        c.ept_supported     = (display_family == 0x06u && display_model >= 0x3Eu);
        c.unrestricted_guest = c.ept_supported;
        c.ept_capabilities  = c.ept_supported ? 0x00064141u : 0;
    } else {
        c.ept_supported     = false;
        c.unrestricted_guest = false;
        c.ept_capabilities  = 0;
    }

    c.vmx_cr3_count = 4;  // typical default
    c.vmx_cr3_fixed0 = 0;
    c.vmx_cr3_fixed1 = 0;

    return c;
}

}
