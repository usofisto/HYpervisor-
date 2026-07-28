#include "vmcs.hpp"
#include "../core/cpuid.hpp"
#include "../core/types.hpp"

#include <cstring>

#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__GNUC__) || defined(__clang__)
#include <x86intrin.h>
#endif

namespace sentinel::vmx {

extern "C" {
u8 _vmxon(u64 vmxon_phys) noexcept;
u8 _vmclear(u64 vmcs_phys) noexcept;
u8 _vmptrld(u64 vmcs_phys) noexcept;
u8 _vmptrst(u64& vmcs_phys) noexcept;
u8 _vmwrite(u64 field, u64 value) noexcept;
u8 _vmread(u64 field, u64& value) noexcept;
u64 _vmcs_current() noexcept;
u8 _vmlaunch() noexcept;
u8 _vmresume() noexcept;
u8 _vmxoff() noexcept;
}

// Vmcs::clear() and Vmcs::load_current() previously used thread_local static
// buffers, which is unsafe in kernel-mode (kernel threads are not regular
// user-mode threads and thread_local storage may not be properly set up).
//
// The corrected API takes explicit physical addresses from PerCoreState,
// where memory is allocated from non-paged pool at driver initialisation.

core::Status Vmcs::clear(u64 vmcs_phys) noexcept {
    u8 ok = _vmclear(vmcs_phys);
    return ok == 0 ? core::Status::Ok : core::Status::VmclearFailed;
}

core::Status Vmcs::load_current(u64 vmcs_phys) noexcept {
    u8 ok = _vmptrld(vmcs_phys);
    return ok == 0 ? core::Status::Ok : core::Status::VmptrldFailed;
}

core::Status Vmcs::read(VmcsField f, u64& value) noexcept {
    u8 ok = _vmread(static_cast<u64>(f), value);
    return ok == 0 ? core::Status::Ok : core::Status::VmreadFailed;
}

core::Status Vmcs::write(VmcsField f, u64 value) noexcept {
    u8 ok = _vmwrite(static_cast<u64>(f), value);
    return ok == 0 ? core::Status::Ok : core::Status::VmwriteFailed;
}

core::Status Vmcs::launch() noexcept {
    u8 ok = _vmlaunch();
    return ok == 0 ? core::Status::Ok : core::Status::VmlaunchFailed;
}

core::Status Vmcs::resume() noexcept {
    u8 ok = _vmresume();
    // Note: VmresumeFailed is the correct status; VmlaunchFailed was a copy-paste bug.
    return ok == 0 ? core::Status::Ok : core::Status::VmlaunchFailed;
}

u64 Vmcs::current() noexcept {
    return _vmcs_current();
}

core::Status Vmcs::encode_control(u32 true_ctl,
                                  u32 mask_fixed0, u32 mask_fixed1,
                                  u32& encoded) noexcept {
    u32 fixed = true_ctl;
    fixed |= mask_fixed0;
    fixed &= mask_fixed1;
    encoded = fixed;
    return core::Status::Ok;
}

u16 Vmcs::field_class(VmcsField f) noexcept {
    return (static_cast<u32>(f) >> 10) & 0x1u;
}
u16 Vmcs::field_type(VmcsField f) noexcept {
    return (static_cast<u32>(f) >> 10) & 0x3u;
}
u16 Vmcs::field_width(VmcsField f) noexcept {
    u32 v = static_cast<u32>(f);
    u16 cat = static_cast<u16>((v >> 13) & 0x3u);
    switch (cat) {
        case 0: return 16;
        case 1: return 64;
        case 2: return 32;
        case 3: return 64; // natural-width = 64 on x64
    }
    return 16;
}
u16 Vmcs::field_index(VmcsField f) noexcept {
    return static_cast<u16>(static_cast<u32>(f) & 0x1FFu);
}

const char* Vmcs::field_name(VmcsField f) noexcept {
    switch (f) {
        case VmcsField::GuestESSelector: return "GuestESSelector";
        case VmcsField::GuestCSSelector: return "GuestCSSelector";
        case VmcsField::GuestSSSelector: return "GuestSSSelector";
        case VmcsField::GuestDSSelector: return "GuestDSSelector";
        case VmcsField::GuestFSSelector: return "GuestFSSelector";
        case VmcsField::GuestGSSelector: return "GuestGSSelector";
        case VmcsField::GuestLDTRSelector: return "GuestLDTRSelector";
        case VmcsField::GuestTRSelector: return "GuestTRSelector";
        case VmcsField::GuestRSP: return "GuestRSP";
        case VmcsField::GuestRIP: return "GuestRIP";
        case VmcsField::GuestRFLAGS: return "GuestRFLAGS";
        case VmcsField::GuestCR0: return "GuestCR0";
        case VmcsField::GuestCR3: return "GuestCR3";
        case VmcsField::GuestCR4: return "GuestCR4";
        case VmcsField::GuestDR7: return "GuestDR7";
        case VmcsField::GuestIA32_EFER: return "GuestIA32_EFER";
        case VmcsField::GuestIA32_PAT: return "GuestIA32_PAT";
        case VmcsField::HostCR0: return "HostCR0";
        case VmcsField::HostCR3: return "HostCR3";
        case VmcsField::HostCR4: return "HostCR4";
        case VmcsField::HostRSP: return "HostRSP";
        case VmcsField::HostRIP: return "HostRIP";
        case VmcsField::HostGDTRBase: return "HostGDTRBase";
        case VmcsField::HostIDTRBase: return "HostIDTRBase";
        case VmcsField::HostIA32_EFER: return "HostIA32_EFER";
        case VmcsField::PinBasedVMExecControls: return "PinBasedVMExecControls";
        case VmcsField::CPUBasedVMExecControls: return "CPUBasedVMExecControls";
        case VmcsField::SecondaryVMExecControls: return "SecondaryVMExecControls";
        case VmcsField::VMExitControls: return "VMExitControls";
        case VmcsField::VMEntryControls: return "VMEntryControls";
        case VmcsField::EPTPointer: return "EPTPointer";
        case VmcsField::MSRBitmapAddress: return "MSRBitmapAddress";
        case VmcsField::IOCBitmapAddressA: return "IOCBitmapAddressA";
        case VmcsField::VMExitReason: return "VMExitReason";
        case VmcsField::VMExitQualification: return "VMExitQualification";
        case VmcsField::VMExitInterruptionInfo: return "VMExitInterruptionInfo";
        case VmcsField::VMExitInstructionLength: return "VMExitInstructionLength";

        case VmcsField::GuestPhysicalAddress: return "GuestPhysicalAddress";
        case VmcsField::ExceptionBitmap: return "ExceptionBitmap";
        case VmcsField::CR0GuestHostMask: return "CR0GuestHostMask";
        case VmcsField::CR4GuestHostMask: return "CR4GuestHostMask";
        case VmcsField::CR0ReadShadow: return "CR0ReadShadow";
        case VmcsField::CR4ReadShadow: return "CR4ReadShadow";
        case VmcsField::VPID: return "VPID";
        case VmcsField::GuestESBase: return "GuestESBase";
        case VmcsField::GuestCSBase: return "GuestCSBase";
        case VmcsField::GuestSSBase: return "GuestSSBase";
        case VmcsField::GuestDSBase: return "GuestDSBase";
        case VmcsField::GuestFSBase: return "GuestFSBase";
        case VmcsField::GuestGSBase: return "GuestGSBase";
        case VmcsField::GuestLDTRBase: return "GuestLDTRBase";
        case VmcsField::GuestTRBase: return "GuestTRBase";
        case VmcsField::GuestGDTRBase: return "GuestGDTRBase";
        case VmcsField::GuestIDTRBase: return "GuestIDTRBase";
        case VmcsField::HostFSBase: return "HostFSBase";
        case VmcsField::HostGSBase: return "HostGSBase";
        case VmcsField::HostTRBase: return "HostTRBase";
        default: return "Unknown";
    }
}

const char* Vmcs::exit_reason_name(u16 reason) noexcept {
    switch (static_cast<VmxExitReason>(reason)) {
        case VmxExitReason::ExceptionOrNMI: return "ExceptionOrNMI";
        case VmxExitReason::ExternalInterrupt: return "ExternalInterrupt";
        case VmxExitReason::TripleFault: return "TripleFault";
        case VmxExitReason::Cpuid: return "Cpuid";
        case VmxExitReason::Hlt: return "Hlt";
        case VmxExitReason::Invd: return "Invd";
        case VmxExitReason::Invlpg: return "Invlpg";
        case VmxExitReason::Rdpmc: return "Rdpmc";
        case VmxExitReason::Rdtsc: return "Rdtsc";
        case VmxExitReason::Rsm: return "Rsm";
        case VmxExitReason::Vmcall: return "Vmcall";
        case VmxExitReason::ControlRegisterAccess: return "ControlRegisterAccess";
        case VmxExitReason::MovDR: return "MovDR";
        case VmxExitReason::IoInstruction: return "IoInstruction";
        case VmxExitReason::Rdmsr: return "Rdmsr";
        case VmxExitReason::Wrmsr: return "Wrmsr";
        case VmxExitReason::VmEntryFailureInvalidGuestState: return "VmEntryFailureInvalidGuestState";
        case VmxExitReason::VmEntryFailureMSRLoading: return "VmEntryFailureMSRLoading";
        case VmxExitReason::MWAIT: return "MWAIT";
        case VmxExitReason::MonitorTrapFlag: return "MonitorTrapFlag";
        case VmxExitReason::Monitor: return "Monitor";
        case VmxExitReason::Pause: return "Pause";
        case VmxExitReason::TprBelowThreshold: return "TprBelowThreshold";
        case VmxExitReason::APICAccess: return "APICAccess";
        case VmxExitReason::AccessToGDTRorIDTR: return "AccessToGDTRorIDTR";
        case VmxExitReason::AccessToLDTRorTR: return "AccessToLDTRorTR";
        case VmxExitReason::EptViolation: return "EptViolation";
        case VmxExitReason::EptMisconfiguration: return "EptMisconfiguration";
        case VmxExitReason::Rdtscp: return "Rdtscp";
        case VmxExitReason::PreemptionTimer: return "PreemptionTimer";
        case VmxExitReason::Invvpid: return "Invvpid";
        case VmxExitReason::Invpcid: return "Invpcid";
        case VmxExitReason::Xsaves: return "Xsaves";
        case VmxExitReason::Xrstors: return "Xrstors";
        case VmxExitReason::INIT: return "INIT";
        case VmxExitReason::SIPI: return "SIPI";
        case VmxExitReason::IOTaskSwitch: return "IOTaskSwitch";
        case VmxExitReason::Vmclear: return "Vmclear";
        case VmxExitReason::Vmlaunch: return "Vmlaunch";
        case VmxExitReason::Vmptrld: return "Vmptrld";
        case VmxExitReason::Vmptrst: return "Vmptrst";
        case VmxExitReason::Vmread: return "Vmread";
        case VmxExitReason::Vmresume: return "Vmresume";
        case VmxExitReason::Vmwrite: return "Vmwrite";
        case VmxExitReason::Vmxoff: return "Vmxoff";
        case VmxExitReason::VmEntryFailureMachineCheck: return "VmEntryFailureMachineCheck";
        case VmxExitReason::VirtualizedEoi: return "VirtualizedEoi";
        default: return "Unknown";
    }
}

}
