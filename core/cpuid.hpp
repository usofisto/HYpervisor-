#pragma once

#include "types.hpp"

namespace sentinel::core {

struct CpuidResult {
    u32 eax;
    u32 ebx;
    u32 ecx;
    u32 edx;
};

struct VmxCapabilities {
    bool supported;
    u32  vmx_basic_revision;
    u32  vmx_basic_region_size;
    u32  vmx_basic_mem_type;
    u32  vmx_basic_pin_ctls;
    u32  vmx_basic_proc1_ctls;
    u32  vmx_basic_proc2_ctls;
    u32  vmx_basic_exit_ctls;
    u32  vmx_basic_entry_ctls;
    u32  vmx_basic_true_ctls;
    u32  vmx_basic_misc;
    u32  vmx_basic_cr0_fixed0;
    u32  vmx_basic_cr0_fixed1;
    u32  vmx_basic_cr4_fixed0;
    u32  vmx_basic_cr4_fixed1;
    u64  ept_capabilities;
    bool  ept_supported;
    bool  unrestricted_guest;
    u32  vmx_cr3_count;
    u64  vmx_cr3_fixed0;
    u64  vmx_cr3_fixed1;
};

CpuidResult cpuid(u32 leaf, u32 subleaf) noexcept;
bool        is_intel_cpu() noexcept;
bool        is_vmx_supported() noexcept;
bool        is_ept_supported() noexcept;
bool        is_unrestricted_guest_supported() noexcept;
VmxCapabilities probe_vmx_capabilities() noexcept;

}
