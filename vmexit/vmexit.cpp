#include "vmexit.hpp"
#include "../vmx/vmcs.hpp"
#include "../core/cpuid.hpp"
#include "../driver/event_log.hpp"

#ifdef _KERNEL_MODE
#include <ntddk.h>
#endif

#include <cstring>

#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <x86intrin.h>
#endif

namespace sentinel::vmexit {

using namespace sentinel::vmx;

core::Status advance_guest_rip(u64 delta) noexcept {
    u64 rip = 0;
    if (auto st = Vmcs::read(VmcsField::GuestRIP, rip); st != core::Status::Ok) return st;
    if (auto st = Vmcs::write(VmcsField::GuestRIP, rip + delta); st != core::Status::Ok) return st;
    return core::Status::Ok;
}

core::Status handle_cpuid(VmExitContext& ctx, u64& guest_rip_delta) noexcept {
    core::CpuidResult r = core::cpuid(static_cast<u32>(ctx.rax), static_cast<u32>(ctx.rcx));
    if (static_cast<u32>(ctx.rax) == 0x1u) {
        r.ecx &= ~(1u << 5);
    }
    if (static_cast<u32>(ctx.rax) == 0x480u) {
        r.eax = 0; r.ebx = 0; r.ecx = 0; r.edx = 0;
    }
    ctx.rax = r.eax;
    ctx.rbx = r.ebx;
    ctx.rcx = r.ecx;
    ctx.rdx = r.edx;
    guest_rip_delta = 2;
    return core::Status::Ok;
}

core::Status handle_cr_access(VmExitContext& ctx, u64 qualification, u64& guest_rip_delta) noexcept {
    u32 cr   = static_cast<u32>((qualification >> 0)  & 0xF);
    u32 op   = static_cast<u32>((qualification >> 4)  & 0x3);
    u32 gpr  = static_cast<u32>((qualification >> 8)  & 0xF);
    u32 lmsw = static_cast<u32>((qualification >> 6)  & 0x1);
    (void)lmsw;

    u64* regs[] = {&ctx.rax, &ctx.rcx, &ctx.rdx, &ctx.rbx,
                   &ctx.rsp, &ctx.rbp, &ctx.rsi, &ctx.rdi,
                   &ctx.r8,  &ctx.r9,  &ctx.r10, &ctx.r11,
                   &ctx.r12, &ctx.r13, &ctx.r14, &ctx.r15};
    if (gpr >= 16) return core::Status::InvalidParam;

    switch (cr) {
        case 0:
            if (op == 0) { ctx.cr0 = *regs[gpr]; }
            else if (op == 1) { ctx.cr0 |= *regs[gpr]; }
            else if (op == 2) { ctx.cr0 = ctx.cr0 & ~(*regs[gpr]); }
            else { *regs[gpr] = ctx.cr0; }
            break;
        case 3:
            if (op == 0) { ctx.cr3 = *regs[gpr]; }
            else if (op == 1) { ctx.cr3 |= *regs[gpr]; }
            else if (op == 2) { ctx.cr3 = ctx.cr3 & ~(*regs[gpr]); }
            else { *regs[gpr] = ctx.cr3; }
            break;
        case 4:
            if (op == 0) { ctx.cr4 = *regs[gpr]; }
            else if (op == 1) { ctx.cr4 |= *regs[gpr]; }
            else if (op == 2) { ctx.cr4 = ctx.cr4 & ~(*regs[gpr]); }
            else { *regs[gpr] = ctx.cr4; }
            break;
        default:
            return core::Status::InvalidParam;
    }

    switch (cr) {
        case 0: Vmcs::write(VmcsField::GuestCR0, ctx.cr0); break;
        case 3: Vmcs::write(VmcsField::GuestCR3, ctx.cr3); break;
        case 4: Vmcs::write(VmcsField::GuestCR4, ctx.cr4); break;
    }
    guest_rip_delta = 3;
    return core::Status::Ok;
}

core::Status handle_rdmsr(VmExitContext& ctx, u64& guest_rip_delta) noexcept {
    u32 msr = static_cast<u32>(ctx.rcx);
    switch (msr) {
        case 0x174u: ctx.rax = 0;  ctx.rdx = 0;  break;
        case 0x175u: ctx.rax = 0;  ctx.rdx = 0;  break;
        case 0x176u: ctx.rax = 0;  ctx.rdx = 0;  break;
        default: {
            u32 a = 0, d = 0;
#if defined(_MSC_VER)
            u64 val = __readmsr(msr);
            a = static_cast<u32>(val);
            d = static_cast<u32>(val >> 32);
#else
            __asm__ __volatile__("rdmsr" : "=a"(a), "=d"(d) : "c"(msr));
#endif
            ctx.rax = a;
            ctx.rdx = d;
        }
    }
    guest_rip_delta = 2;
    return core::Status::Ok;
}

core::Status handle_wrmsr(VmExitContext& ctx, u64& guest_rip_delta) noexcept {
    u32 msr = static_cast<u32>(ctx.rcx);
    u64 val = (ctx.rdx << 32) | (ctx.rax & 0xFFFFFFFFu);
    switch (msr) {
        case 0x174u: break;
        case 0x175u: break;
        case 0x176u: break;
        default:
#if defined(_MSC_VER)
            (void)val;
#else
            __asm__ __volatile__("wrmsr" : : "c"(msr), "a"(static_cast<u32>(val & 0xFFFFFFFFu)), "d"(static_cast<u32>(val >> 32)));
#endif
            break;
    }
    guest_rip_delta = 2;
    return core::Status::Ok;
}

core::Status handle_vmcall(VmExitContext& ctx, HypercallInfo& hc, u64& guest_rip_delta) noexcept {
    hc.dispatched = true;
    hc.op   = static_cast<u32>(ctx.rax);
    hc.arg0 = ctx.rbx;
    hc.arg1 = ctx.rcx;
    hc.arg2 = ctx.rdx;
    hc.result = 0xDEADCAFEull;
    guest_rip_delta = 3;
    return core::Status::Ok;
}

core::Status handle_hlt(VmExitContext& ctx, u64& guest_rip_delta) noexcept {
    (void)ctx;
    guest_rip_delta = 1;
    return core::Status::Ok;
}

core::Status handle_invd(VmExitContext& ctx, u64& guest_rip_delta) noexcept {
    (void)ctx;
    // INVD invalidates all internal caches without writeback — dangerous in
    // a hypervisor context because it can corrupt host memory.  The correct
    // emulation is to execute WBINVD (write-back + invalidate) so modified
    // cache lines are flushed to RAM before invalidation.
#if defined(_MSC_VER)
    __wbinvd();
#else
    __asm__ __volatile__("wbinvd" ::: "memory");
#endif
    guest_rip_delta = 2;
    return core::Status::Ok;
}

// EPT violation qualification bits (Intel SDM Vol 3C, Section 27.2.1)
static constexpr u64 EPT_QUAL_DATA_READ       = (1ull << 0);
static constexpr u64 EPT_QUAL_DATA_WRITE      = (1ull << 1);
static constexpr u64 EPT_QUAL_INSTR_FETCH     = (1ull << 2);
static constexpr u64 EPT_QUAL_PAGE_READABLE   = (1ull << 3);
static constexpr u64 EPT_QUAL_PAGE_WRITEABLE  = (1ull << 4);
static constexpr u64 EPT_QUAL_PAGE_EXECUTABLE = (1ull << 5);
static constexpr u64 EPT_QUAL_GVA_VALID       = (1ull << 7);

core::Status handle_ept_violation(VmExitContext& ctx, u64 qualification,
                                  u64 guest_phys, u64& guest_rip_delta) noexcept {
    (void)ctx;

    // Decode access type that caused the violation.
    const bool was_read  = (qualification & EPT_QUAL_DATA_READ)   != 0;
    const bool was_write = (qualification & EPT_QUAL_DATA_WRITE)  != 0;
    const bool was_exec  = (qualification & EPT_QUAL_INSTR_FETCH) != 0;

    // Page permissions at the time of violation.
    const bool pg_r = (qualification & EPT_QUAL_PAGE_READABLE)   != 0;
    const bool pg_w = (qualification & EPT_QUAL_PAGE_WRITEABLE)  != 0;
    const bool pg_x = (qualification & EPT_QUAL_PAGE_EXECUTABLE) != 0;

    (void)was_read; (void)was_write; (void)was_exec;
    (void)pg_r;     (void)pg_w;     (void)pg_x;
    (void)guest_phys;

#ifdef _KERNEL_MODE
    // Log the EPT violation
    u32 core_id = KeGetCurrentProcessorNumberEx(NULL);
    u64 guest_virt = 0;
    if (qualification & EPT_QUAL_GVA_VALID) {
        Vmcs::read(VmcsField::GuestLinearAddress, guest_virt);
    }
    
    u64 guest_rip = 0;
    Vmcs::read(VmcsField::GuestRIP, guest_rip);

    auto log_ev = driver::make_ept_event(core_id, guest_phys, guest_virt, qualification, guest_rip);
    driver::event_log_push(log_ev);
#endif

    // In a full implementation:
    //   - Look up the GPA in the hook table.
    //   - If hooked: swap in the shadow page, adjust permissions, VMRESUME.
    //   - If not hooked: this is a genuine misconfiguration — inject #GP or
    //     halt the core.
    //
    // For now we perform a no-op (RIP does NOT advance on EPT violations;
    // the faulting instruction must be retried after the PTE is fixed).
    guest_rip_delta = 0;
    return core::Status::Ok;
}

}
