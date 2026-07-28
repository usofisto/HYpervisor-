// Per-core VT-x runtime state.
//
// Initialization uses KeGenericCallDpc to run a DPC callback on every
// processor.  Each core's VMXON, VMCS, MSR bitmap and EPT are set up
// ON that core because VMX state is per-physical-processor and VMXON
// must execute in the context of the owning core.
//
// The per-core state array is allocated dynamically from non-paged pool
// based on the actual active processor count returned by
// KeQueryActiveProcessorCount().
//
// Memory API note: ExAllocatePool2 (Win 10 2004+) is used instead of the
// deprecated ExAllocatePoolWithTag.  On older targets, fall back via
// the POOL_FLAG_NON_PAGED flag (same tag 'tnS' is preserved).

#pragma once

#include "../core/types.hpp"
#include "../core/cpuid.hpp"
#include "../vmx/vmcs.hpp"
#include "../vmx/vmcs_fields.hpp"
#include "../ept/ept.hpp"
#include "../vmexit/vmexit.hpp"
#include "../syscall/syscall.hpp"

#include <cstring>

#if defined(_KERNEL_MODE)

extern "C" {
    NTKERNELAPI NTSTATUS NTAPI IoCreateDriver(PUNICODE_STRING, PDRIVER_INITIALIZE);

    NTKERNELAPI PHYSICAL_ADDRESS NTAPI MmGetPhysicalAddress(PVOID);
    NTKERNELAPI PVOID NTAPI MmAllocateContiguousMemory(SIZE_T, PHYSICAL_ADDRESS);
    NTKERNELAPI VOID NTAPI MmFreeContiguousMemory(PVOID);

    NTKERNELAPI ULONG NTAPI KeQueryActiveProcessorCount(PKAFFINITY);
    NTKERNELAPI ULONG NTAPI KeGetCurrentProcessorNumber(VOID);

    // KeGenericCallDpc runs Routine on ALL active processors.
    // Routine receives (PKDPC Dpc, PVOID Context, PVOID Arg1, PVOID Arg2).
    //   Arg1 = the Routine parameter passed to KeGenericCallDpc (our context)
    //   Arg2 = (PVOID)(ULONG_PTR)KeGetCurrentProcessorNumber()
    // Routine is called at IRQL = IPI_LEVEL with all interrupts masked.
    NTKERNELAPI VOID NTAPI KeGenericCallDpc(
        PKDEFERRED_ROUTINE Routine,
        PVOID              Context
    );

    NTKERNELAPI VOID NTAPI KeStallExecutionProcessor(ULONG MicroSeconds);
}

#endif // _KERNEL_MODE

namespace sentinel::runtime {

using namespace sentinel::vmx;
using namespace sentinel::ept;
using namespace sentinel::syscall;

// ── Per-core state ──────────────────────────────────────────────────

struct PerCoreState {
    // VMX regions — must be 4 KB aligned, < 4 GB physical
    u8           vmxon_region[4096] alignas(4096);
    u8           vmcs_region[4096]  alignas(4096);
    u8           msr_bitmap[4096]   alignas(4096);
    u8           io_bitmap_a[4096]  alignas(4096);
    u8           io_bitmap_b[4096]  alignas(4096);

    // EPT
    EptPageTable  ept_pml4;
    EptState      ept;

    // Host stack (used as RSP when VM-exit fires)
    u8           host_stack[16384]  alignas(16);

    // Cached physical addresses (filled at init time)
    u64          vmxon_phys;
    u64          vmcs_phys;
    u64          msr_phys;
    u64          ioa_phys;
    u64          iob_phys;
    u64          ept_pml4_phys;

    // Real host CR0/CR3/CR4 captured at VMXON time (not hardcoded constants).
    // Used to configure both host-state area and guest initial state.
    u64          host_cr0;
    u64          host_cr3;
    u64          host_cr4;

    // Runtime flags
    bool         vmxon_active;
    bool         launched;
    core::Status last_status;

    // Processor number this state belongs to (filled during init)
    u32          processor_number;
};

// ── Globals ─────────────────────────────────────────────────────────

static PerCoreState** g_per_core   = nullptr;   // array of pointers, indexed by proc#
static u32            g_core_count = 0;

// ── DPC callback: runs on every processor via KeGenericCallDpc ─────
//
//  Arg2 = (PVOID)(ULONG_PTR) current_processor_number
//
//  The callback:
//    1. Picks the PerCoreState for this processor
//    2. Zeroes and sets up VMXON revision
//    3. Sets up EPT identity map and MSR bitmap
//    4. Executes VMXON (ring 0, on the owning core)

static void init_core_dpc(
    PKDPC /*dpc*/,
    PVOID context,       // unused
    PVOID /*arg1*/,
    PVOID arg2           // = (PVOID)(ULONG_PTR)KeGetCurrentProcessorNumber()
) noexcept {
    ULONG cpu = static_cast<ULONG>(reinterpret_cast<ULONG_PTR>(arg2));
    (void)context;

    if (cpu >= g_core_count || !g_per_core || !g_per_core[cpu])
        return;

    PerCoreState& s = *g_per_core[cpu];
    s.processor_number = cpu;

    // Zero all regions
    std::memset(s.vmxon_region, 0, sizeof(s.vmxon_region));
    std::memset(s.vmcs_region,  0, sizeof(s.vmcs_region));
    std::memset(s.msr_bitmap,   0, sizeof(s.msr_bitmap));
    std::memset(s.io_bitmap_a,  0, sizeof(s.io_bitmap_a));
    std::memset(s.io_bitmap_b,  0, sizeof(s.io_bitmap_b));
    std::memset(&s.ept_pml4,    0, sizeof(s.ept_pml4));

    // Write VMX revision ID into VMXON region (required by hardware)
    *reinterpret_cast<u32*>(&s.vmxon_region[0]) = core::VmxRevisionId;

    // Physical addresses for hardware structures
    s.vmxon_phys    = reinterpret_cast<u64>(MmGetPhysicalAddress(s.vmxon_region).QuadPart);
    s.vmcs_phys     = reinterpret_cast<u64>(MmGetPhysicalAddress(s.vmcs_region).QuadPart);
    s.msr_phys      = reinterpret_cast<u64>(MmGetPhysicalAddress(s.msr_bitmap).QuadPart);
    s.ioa_phys      = reinterpret_cast<u64>(MmGetPhysicalAddress(s.io_bitmap_a).QuadPart);
    s.iob_phys      = reinterpret_cast<u64>(MmGetPhysicalAddress(s.io_bitmap_b).QuadPart);
    s.ept_pml4_phys = reinterpret_cast<u64>(MmGetPhysicalAddress(&s.ept_pml4).QuadPart);

    // Init EPT identity map
    s.last_status = ept::init(s.ept, s.ept_pml4_phys);
    if (s.last_status == core::Status::Ok)
        s.last_status = ept::build_identity_map(s.ept);

    // Init MSR bitmap (intercept LSTAR, SYSENTER, etc.)
    if (s.last_status == core::Status::Ok)
        s.last_status = install_msr_bitmap(s.msr_bitmap);

    // Execute VMXON ON THIS CORE
    if (s.last_status == core::Status::Ok) {
        // Read real CR0/CR4 from the processor instead of using hardcoded values.
        // This ensures the host/guest state matches the actual CPU configuration.
        u64 real_cr0 = __readcr0();
        u64 real_cr4 = __readcr4();

        // Set CR4.VMXE (bit 13) — required before VMXON
        __writecr4(real_cr4 | 0x2000ULL);
        s.host_cr0 = real_cr0;
        s.host_cr4 = real_cr4 | 0x2000ULL;
        s.host_cr3 = __readcr3();

        u8 ok = _vmxon(s.vmxon_phys);
        s.last_status = (ok == 0) ? core::Status::Ok : core::Status::VmxonFailed;
        s.vmxon_active = (ok == 0);
    }
}

// ── Teardown DPC: VMXOFF on every core ─────────────────────────────

static void teardown_core_dpc(
    PKDPC /*dpc*/,
    PVOID /*context*/,
    PVOID /*arg1*/,
    PVOID arg2
) noexcept {
    ULONG cpu = static_cast<ULONG>(reinterpret_cast<ULONG_PTR>(arg2));

    if (cpu >= g_core_count || !g_per_core || !g_per_core[cpu])
        return;

    PerCoreState& s = *g_per_core[cpu];

    if (s.vmxon_active) {
        // VMXOFF must be called exactly once.
        // If the guest was launched, VMRESUME is still active — VMXOFF
        // transitions the processor from VMX root to non-VMX operation.
        _vmxoff();
        s.vmxon_active = false;
        s.launched     = false;
    }

    // Restore CR4.VMXE to its original state
    __writecr4(__readcr4() & ~0x2000ULL);
}

// ── Public API ──────────────────────────────────────────────────────

// Allocate per-core state for all active processors and run VMXON
// on each core via KeGenericCallDpc.
//
// MUST be called at PASSIVE_LEVEL from DriverEntry.

inline core::Status init_all_cores() {
    // Query active processor count
    g_core_count = KeQueryActiveProcessorCount(NULL);
    if (g_core_count == 0) return core::Status::NotSupported;
    if (g_core_count > 64) g_core_count = 64;  // safety cap

    // Allocate pointer array from non-paged pool.
    // ExAllocatePool2 (Win 10 2004+) replaces deprecated ExAllocatePoolWithTag;
    // it zero-initialises by default (POOL_FLAG_NON_PAGED_EXECUTE not needed here).
#if (NTDDI_VERSION >= NTDDI_WIN10_VB)
    g_per_core = static_cast<PerCoreState**>(
        ExAllocatePool2(POOL_FLAG_NON_PAGED,
                        sizeof(PerCoreState*) * g_core_count,
                        'tnS'));
#else
    g_per_core = static_cast<PerCoreState**>(
        ExAllocatePoolWithTag(NonPagedPool,
                              sizeof(PerCoreState*) * g_core_count,
                              'tnS'));
    if (g_per_core) std::memset(g_per_core, 0, sizeof(PerCoreState*) * g_core_count);
#endif
    if (!g_per_core) return core::Status::NoMemory;

    // Allocate each PerCoreState from non-paged pool.
    for (u32 i = 0; i < g_core_count; ++i) {
#if (NTDDI_VERSION >= NTDDI_WIN10_VB)
        g_per_core[i] = static_cast<PerCoreState*>(
            ExAllocatePool2(POOL_FLAG_NON_PAGED,
                            sizeof(PerCoreState),
                            'tnS'));
#else
        g_per_core[i] = static_cast<PerCoreState*>(
            ExAllocatePoolWithTag(NonPagedPool,
                                  sizeof(PerCoreState),
                                  'tnS'));
        if (g_per_core[i]) std::memset(g_per_core[i], 0, sizeof(PerCoreState));
#endif
        if (!g_per_core[i]) {
            // Rollback all prior allocations
            for (u32 j = 0; j < i; ++j)
                ExFreePoolWithTag(g_per_core[j], 'tnS');
            ExFreePoolWithTag(g_per_core, 'tnS');
            g_per_core   = nullptr;
            g_core_count = 0;
            return core::Status::NoMemory;
        }
    }

    // KeGenericCallDpc fires init_core_dpc on ALL processors.
    // Each core sets up its own VMXON, VMCS, EPT, MSR bitmap.
    KeGenericCallDpc(init_core_dpc, nullptr);

    // Check that every core completed VMXON successfully.
    for (u32 i = 0; i < g_core_count; ++i) {
        if (!g_per_core[i]->vmxon_active)
            return g_per_core[i]->last_status;
    }

    return core::Status::Ok;
}

// VMXOFF on all cores and free memory.
inline void teardown_all_cores() {
    if (!g_per_core) return;

    // VMXOFF on each core via DPC
    KeGenericCallDpc(teardown_core_dpc, nullptr);

    // Free per-core allocations
    for (u32 i = 0; i < g_core_count; ++i) {
        if (g_per_core[i])
            ExFreePoolWithTag(g_per_core[i], 'tnS');
    }
    ExFreePoolWithTag(g_per_core, 'tnS');
    g_per_core = nullptr;
    g_core_count = 0;
}

// Get PerCoreState for a specific processor.
// Returns nullptr if out of range.
inline PerCoreState* get_core_state(u32 cpu) noexcept {
    if (!g_per_core || cpu >= g_core_count) return nullptr;
    return g_per_core[cpu];
}

// Get PerCoreState for the current processor.
inline PerCoreState* get_current_core_state() noexcept {
    ULONG cpu = KeGetCurrentProcessorNumber();
    return get_core_state(cpu);
}

inline u32 active_core_count() noexcept {
    return g_core_count;
}

// ── VMCS configuration (called on the target core) ──────────────────

inline core::Status configure_vmcs(PerCoreState& s, u64 guest_rip, u64 guest_rsp) {
    auto caps = core::probe_vmx_capabilities();
    u32 pin  = 0, proc1 = 0, proc2 = 0, exitc = 0, entryc = 0;
    Vmcs::encode_control(0, caps.vmx_basic_pin_ctls,   caps.vmx_basic_pin_ctls,   pin);
    Vmcs::encode_control(CPU_USE_MSR_BITMAPS | CPU_USE_SECONDARY_CONTROLS,
                          caps.vmx_basic_proc1_ctls, caps.vmx_basic_proc1_ctls, proc1);
    Vmcs::encode_control(CPU2_ENABLE_EPT | CPU2_ENABLE_VPID | CPU2_ENABLE_RDTSCP,
                          caps.vmx_basic_true_ctls,  caps.vmx_basic_true_ctls,  proc2);
    // VM-exit: set HOST_ADDR_SPACE_SIZE (bit 9) for 64-bit host
    Vmcs::encode_control(0x200u, caps.vmx_basic_exit_ctls,  caps.vmx_basic_exit_ctls,  exitc);
    // VM-entry: set IA32E_MODE_GUEST (bit 9) for 64-bit guest
    Vmcs::encode_control(0x200u, caps.vmx_basic_entry_ctls, caps.vmx_basic_entry_ctls, entryc);

    Vmcs::write(VmcsField::PinBasedVMExecControls,     pin);
    Vmcs::write(VmcsField::CPUBasedVMExecControls,     proc1);
    Vmcs::write(VmcsField::SecondaryVMExecControls,    proc2);
    Vmcs::write(VmcsField::VMExitControls,             exitc);
    Vmcs::write(VmcsField::VMEntryControls,            entryc);
    Vmcs::write(VmcsField::MSRBitmapAddress,           s.msr_phys);
    // EPT pointer: memory type WB (bits 3:0 = 6), page-walk length 4 (bits 5:3 = 3 → value 0x18),
    // enable accessed/dirty flags (bit 6) → 0x1E = 0b0001_1110
    Vmcs::write(VmcsField::EPTPointer,                 s.ept_pml4_phys | 0x1Eull);
    Vmcs::write(VmcsField::VPID,                       1);
    Vmcs::write(VmcsField::ExceptionBitmap,            0x00000000u); // intercept nothing by default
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

    Vmcs::write(VmcsField::GuestESLimit,       0xFFFFFFFFu);
    Vmcs::write(VmcsField::GuestCSLimit,       0xFFFFFFFFu);
    Vmcs::write(VmcsField::GuestSSLimit,       0xFFFFFFFFu);
    Vmcs::write(VmcsField::GuestDSLimit,       0xFFFFFFFFu);
    Vmcs::write(VmcsField::GuestFSLimit,       0xFFFFFFFFu);
    Vmcs::write(VmcsField::GuestGSLimit,       0xFFFFFFFFu);
    Vmcs::write(VmcsField::GuestLDTRLimit,     0xFFFFu);
    Vmcs::write(VmcsField::GuestTRLimit,       0x67u);   // TSS limit for 64-bit
    Vmcs::write(VmcsField::GuestGDTRLimit,     0xFFFFu);
    Vmcs::write(VmcsField::GuestIDTRLimit,     0xFFFFu);
    // Segment access rights: present (bit 7), 32/64-bit data/code
    Vmcs::write(VmcsField::GuestESAccessRights, 0xC093u); // G=1, D/B=1, P=1, type=3
    Vmcs::write(VmcsField::GuestCSAccessRights, 0xA09Bu); // G=1, L=1 (64-bit), P=1, type=11
    Vmcs::write(VmcsField::GuestSSAccessRights, 0xC093u);
    Vmcs::write(VmcsField::GuestDSAccessRights, 0xC093u);
    Vmcs::write(VmcsField::GuestFSAccessRights, 0xC093u);
    Vmcs::write(VmcsField::GuestGSAccessRights, 0xC093u);
    Vmcs::write(VmcsField::GuestLDTRAccessRights, 0x10082u); // unusable=1
    Vmcs::write(VmcsField::GuestTRAccessRights,   0x8Bu);    // P=1, type=11 (busy TSS)
    Vmcs::write(VmcsField::GuestInterruptibilityState, 0);
    Vmcs::write(VmcsField::GuestActivityState, 0);
    Vmcs::write(VmcsField::GuestIA32_DEBUGCTL,  0);
    // Read real host PAT and EFER — don't assume fixed values
    Vmcs::write(VmcsField::GuestIA32_PAT,  __readmsr(0x277));  // IA32_PAT
    Vmcs::write(VmcsField::GuestIA32_EFER, __readmsr(0xC0000080)); // IA32_EFER
    Vmcs::write(VmcsField::GuestIA32_PERF_GLOBAL_CTRL, 0);

    // Host segment selectors — read from actual GDT in a production driver;
    // here we use conventional Windows x64 kernel selectors.
    Vmcs::write(VmcsField::HostESSelector, 0);
    Vmcs::write(VmcsField::HostCSSelector, 0x10);
    Vmcs::write(VmcsField::HostSSSelector, 0x18);
    Vmcs::write(VmcsField::HostDSSelector, 0);
    Vmcs::write(VmcsField::HostFSSelector, 0);
    Vmcs::write(VmcsField::HostGSSelector, 0);
    Vmcs::write(VmcsField::HostTRSelector, 0x40);
    Vmcs::write(VmcsField::HostIA32_PAT,  __readmsr(0x277));
    Vmcs::write(VmcsField::HostIA32_EFER, __readmsr(0xC0000080));

    // Use real CR0/CR3/CR4 values captured during VMXON
    Vmcs::write(VmcsField::GuestCR0,   s.host_cr0);
    Vmcs::write(VmcsField::GuestCR3,   s.host_cr3);
    Vmcs::write(VmcsField::GuestCR4,   s.host_cr4);
    Vmcs::write(VmcsField::GuestDR7,   0x00000400ull);
    Vmcs::write(VmcsField::GuestRSP,   guest_rsp);
    Vmcs::write(VmcsField::GuestRIP,   guest_rip);
    Vmcs::write(VmcsField::GuestRFLAGS, 0x0000000000000202ull);

    Vmcs::write(VmcsField::HostCR0, s.host_cr0);
    Vmcs::write(VmcsField::HostCR3, s.host_cr3);
    Vmcs::write(VmcsField::HostCR4, s.host_cr4);
    Vmcs::write(VmcsField::HostIA32_SYSENTER_CS,  __readmsr(0x174));
    Vmcs::write(VmcsField::HostIA32_SYSENTER_ESP, __readmsr(0x175));
    Vmcs::write(VmcsField::HostIA32_SYSENTER_EIP, __readmsr(0x176));

    return core::Status::Ok;
}

} // namespace sentinel::runtime
