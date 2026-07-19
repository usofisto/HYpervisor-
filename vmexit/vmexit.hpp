#pragma once

#include "../core/types.hpp"
#include "../vmx/vmcs_fields.hpp"

namespace sentinel::vmexit {

using core::u8;
using core::u16;
using core::u32;
using core::u64;

struct VmExitContext {
    u64 rax, rbx, rcx, rdx;
    u64 rsi, rdi, rbp, rsp;
    u64 r8,  r9,  r10, r11;
    u64 r12, r13, r14, r15;
    u64 rip;
    u64 rflags;
    u64 cr0, cr3, cr4;
    u64 msr_lstar;
};

struct HypercallInfo {
    bool dispatched;
    u32 op;
    u64 arg0;
    u64 arg1;
    u64 arg2;
    u64 result;
};

core::Status handle_cpuid(VmExitContext& ctx, u64& guest_rip_delta) noexcept;
core::Status handle_cr_access(VmExitContext& ctx, u64 qualification, u64& guest_rip_delta) noexcept;
core::Status handle_rdmsr(VmExitContext& ctx, u64& guest_rip_delta) noexcept;
core::Status handle_wrmsr(VmExitContext& ctx, u64& guest_rip_delta) noexcept;
core::Status handle_vmcall(VmExitContext& ctx, HypercallInfo& hc, u64& guest_rip_delta) noexcept;
core::Status handle_hlt(VmExitContext& ctx, u64& guest_rip_delta) noexcept;
core::Status handle_ept_violation(VmExitContext& ctx, u64 qualification,
                                  u64 guest_phys, u64& guest_rip_delta) noexcept;
core::Status handle_invd(VmExitContext& ctx, u64& guest_rip_delta) noexcept;

core::Status advance_guest_rip(u64 delta) noexcept;

}
