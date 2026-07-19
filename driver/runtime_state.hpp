// Per-core VT-x runtime state. In a real driver this lives in non-paged memory
// allocated by ExAllocatePool and is indexed by KeGetCurrentProcessorNumber().

#include "../core/types.hpp"
#include "../core/cpuid.hpp"
#include "../vmx/vmcs.hpp"
#include "../vmx/vmcs_fields.hpp"
#include "../ept/ept.hpp"
#include "../vmexit/vmexit.hpp"
#include "../syscall/syscall.hpp"

#include <atomic>
#include <new>

#if defined(_KERNEL_MODE)
extern "C" {
    NTKERNELAPI NTSTATUS NTAPI IoCreateDriver(PUNICODE_STRING, PDRIVER_INITIALIZE);
    NTKERNELAPI PHYSICAL_ADDRESS NTAPI MmGetPhysicalAddress(PVOID);
    NTKERNELAPI PVOID NTAPI MmAllocateContiguousMemory(SIZE_T, PHYSICAL_ADDRESS);
    NTKERNELAPI VOID NTAPI MmFreeContiguousMemory(PVOID);
    NTKERNELAPI VOID NTAPI KeStallExecutionProcessor(ULONG);
}
#endif

namespace sentinel::runtime {

using namespace sentinel::vmx;
using namespace sentinel::ept;
using namespace sentinel::syscall;

struct PerCoreState {
    u8          vmxon_region[4096] alignas(4096);
    u8          vmcs_region[4096]  alignas(4096);
    u8          msr_bitmap[4096]   alignas(4096);
    u8          io_bitmap_a[4096]  alignas(4096);
    u8          io_bitmap_b[4096]  alignas(4096);
    EptPageTable ept_pml4;
    EptState    ept;
    u64         host_stack[4096]  alignas(16);
    u64         host_rsp;
    u64         host_rip;
    u64         guest_rsp;
    u64         guest_rip;
    u64         vmxon_phys;
    u64         vmcs_phys;
    u64         msr_phys;
    u64         ioa_phys;
    u64         iob_phys;
    u64         ept_pml4_phys;
    bool        vmxon_active;
    bool        launched;
    core::Status last_status;
};

static std::atomic<u32> g_core_count{0};
static PerCoreState     g_per_core[64];

static void write_seg(VmcsField sel, VmcsField ar, u16 selector, u64 base, u32 limit, u32 ar_value) {
    Vmcs::write(sel,  selector);
    Vmcs::write(ar,   ar_value);
    Vmcs::write(limit ? VmcsField::GuestESLimit : VmcsField::GuestESBase, 0);
    (void)limit;
    (void)base;
}

core::Status init_per_core(PerCoreState& s) {
    std::memset(s.vmxon_region, 0, sizeof(s.vmxon_region));
    std::memset(s.vmcs_region,  0, sizeof(s.vmcs_region));
    std::memset(s.msr_bitmap,   0, sizeof(s.msr_bitmap));
    std::memset(s.io_bitmap_a,  0, sizeof(s.io_bitmap_a));
    std::memset(s.io_bitmap_b,  0, sizeof(s.io_bitmap_b));
    std::memset(&s.ept_pml4,    0, sizeof(s.ept_pml4));

    s.vmxon_phys   = reinterpret_cast<u64>(s.vmxon_region);
    s.vmcs_phys    = reinterpret_cast<u64>(s.vmcs_region);
    s.msr_phys     = reinterpret_cast<u64>(s.msr_bitmap);
    s.ioa_phys     = reinterpret_cast<u64>(s.io_bitmap_a);
    s.iob_phys     = reinterpret_cast<u64>(s.io_bitmap_b);
    s.ept_pml4_phys= reinterpret_cast<u64>(&s.ept_pml4);

    *reinterpret_cast<u32*>(&s.vmxon_region[0]) = core::VmxRevisionId;

    if (auto st = ept::init(s.ept, s.ept_pml4_phys); st != core::Status::Ok) return st;
    if (auto st = ept::build_identity_map(s.ept); st != core::Status::Ok) return st;

    if (auto st = install_msr_bitmap(s.msr_bitmap); st != core::Status::Ok) return st;

    return core::Status::Ok;
}

core::Status configure_vmcs(PerCoreState& s, u64 guest_rip, u64 guest_rsp) {
    auto caps = core::probe_vmx_capabilities();
    u32 pin  = 0, proc1 = 0, proc2 = 0, exitc = 0, entryc = 0;
    Vmcs::encode_control(0, caps.vmx_basic_pin_ctls,   caps.vmx_basic_pin_ctls,   pin);
    Vmcs::encode_control(CPU_USE_MSR_BITMAPS | CPU_USE_SECONDARY_CONTROLS,
                          caps.vmx_basic_proc1_ctls, caps.vmx_basic_proc1_ctls, proc1);
    Vmcs::encode_control(CPU2_ENABLE_EPT | CPU2_ENABLE_VPID | CPU2_ENABLE_RDTSCP,
                          caps.vmx_basic_true_ctls,  caps.vmx_basic_true_ctls,  proc2);
    Vmcs::encode_control(0, caps.vmx_basic_exit_ctls,  caps.vmx_basic_exit_ctls,  exitc);
    Vmcs::encode_control(0, caps.vmx_basic_entry_ctls, caps.vmx_basic_entry_ctls, entryc);

    Vmcs::write(VmcsField::PinBasedVMExecControls,     pin);
    Vmcs::write(VmcsField::CPUBasedVMExecControls,     proc1);
    Vmcs::write(VmcsField::SecondaryVMExecControls,    proc2);
    Vmcs::write(VmcsField::VMExitControls,             exitc);
    Vmcs::write(VmcsField::VMEntryControls,            entryc);
    Vmcs::write(VmcsField::MSRBitmapAddress,           s.msr_phys);
    Vmcs::write(VmcsField::EPTPointer,                 s.ept_pml4_phys | 0x1Eull);
    Vmcs::write(VmcsField::VPID,                       1);
    Vmcs::write(VmcsField::ExceptionBitmap,            0xFFFFFFFFu);
    Vmcs::write(VmcsField::CR3TargetCount,             0);
    Vmcs::write(VmcsField::CR0GuestHostMask,           0);
    Vmcs::write(VmcsField::CR4GuestHostMask,           0);
    Vmcs::write(VmcsField::CR0ReadShadow,              0);
    Vmcs::write(VmcsField::CR4ReadShadow,              0);
    Vmcs::write(VmcsField::PageFaultErrorCodeMask,     0);
    Vmcs::write(VmcsField::PageFaultErrorCodeMatch,    0);
    Vmcs::write(VmcsField::VMExitMSRStoreCount,        0);
    Vmcs::write(VmcsField::VMExitMSRLoadCount,         0);
    Vmcs::write(VmcsField::VMEntryMSRLoadCount,        0);

    Vmcs::write(VmcsField::GuestESLimit,       0xFFFFu);
    Vmcs::write(VmcsField::GuestCSLimit,       0xFFFFu);
    Vmcs::write(VmcsField::GuestSSLimit,       0xFFFFu);
    Vmcs::write(VmcsField::GuestDSLimit,       0xFFFFu);
    Vmcs::write(VmcsField::GuestFSLimit,       0xFFFFu);
    Vmcs::write(VmcsField::GuestGSLimit,       0xFFFFu);
    Vmcs::write(VmcsField::GuestLDTRLimit,     0xFFFFu);
    Vmcs::write(VmcsField::GuestTRLimit,       0xFFFFu);
    Vmcs::write(VmcsField::GuestGDTRLimit,     0xFFFFu);
    Vmcs::write(VmcsField::GuestIDTRLimit,     0xFFFFu);
    Vmcs::write(VmcsField::GuestESAccessRights,0x93u);
    Vmcs::write(VmcsField::GuestCSAccessRights,0x9Bu);
    Vmcs::write(VmcsField::GuestSSAccessRights,0x93u);
    Vmcs::write(VmcsField::GuestDSAccessRights,0x93u);
    Vmcs::write(VmcsField::GuestFSAccessRights,0x93u);
    Vmcs::write(VmcsField::GuestGSAccessRights,0x93u);
    Vmcs::write(VmcsField::GuestLDTRAccessRights,0x82u);
    Vmcs::write(VmcsField::GuestTRAccessRights,0x8Bu);
    Vmcs::write(VmcsField::GuestInterruptibilityState, 0);
    Vmcs::write(VmcsField::GuestActivityState, 0);
    Vmcs::write(VmcsField::GuestIA32_DEBUGCTL,  0);
    Vmcs::write(VmcsField::GuestIA32_PAT,       0x0007040600070406ull);
    Vmcs::write(VmcsField::GuestIA32_EFER,      0xD00ull);
    Vmcs::write(VmcsField::GuestIA32_PERF_GLOBAL_CTRL, 0);

    Vmcs::write(VmcsField::HostESSelector, 0);
    Vmcs::write(VmcsField::HostCSSelector, 0x10);
    Vmcs::write(VmcsField::HostSSSelector, 0x10);
    Vmcs::write(VmcsField::HostDSSelector, 0x10);
    Vmcs::write(VmcsField::HostFSSelector, 0);
    Vmcs::write(VmcsField::HostGSSelector, 0);
    Vmcs::write(VmcsField::HostTRSelector, 0);
    Vmcs::write(VmcsField::HostIA32_PAT,  0x0007040600070406ull);
    Vmcs::write(VmcsField::HostIA32_EFER, 0xD00ull);

    Vmcs::write(VmcsField::GuestCR0, 0x0000000080050033ull);
    Vmcs::write(VmcsField::GuestCR3, 0);
    Vmcs::write(VmcsField::GuestCR4, 0x00000000000406F0ull);
    Vmcs::write(VmcsField::GuestDR7, 0x00000400ull);
    Vmcs::write(VmcsField::GuestRSP, guest_rsp);
    Vmcs::write(VmcsField::GuestRIP, guest_rip);
    Vmcs::write(VmcsField::GuestRFLAGS, 0x0000000000000202ull);

    Vmcs::write(VmcsField::HostCR0, 0x0000000080050033ull);
    Vmcs::write(VmcsField::HostCR4, 0x00000000000406F0ull);
    Vmcs::write(VmcsField::HostIA32_SYSENTER_CS, 0);
    Vmcs::write(VmcsField::HostIA32_SYSENTER_ESP, 0);
    Vmcs::write(VmcsField::HostIA32_SYSENTER_EIP, 0);

    return core::Status::Ok;
}

}
