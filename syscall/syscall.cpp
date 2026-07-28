#include "syscall.hpp"
#include "syscall_table_nt.hpp"
#include "../vmx/vmcs.hpp"
#include "../driver/event_log.hpp"

#ifdef _KERNEL_MODE
#include <ntddk.h>
#endif

#include <cstring>

namespace sentinel::syscall {

using namespace sentinel::vmx;

// ── MSR bitmap helpers ───────────────────────────────────────────────────

void set_msr_bitmap_bit(u8* bitmap_4k, u32 msr, bool intercept_read, bool intercept_write) noexcept {
    if (!bitmap_4k) return;

    // Intel SDM Vol 3, Section 24.6.9 — MSR Bitmap Layout
    // 4 regions, each 1024 bytes (8192 bits = 8192 MSRs), 1 bit per MSR:
    //   Region 0 (offset 0x0000): Read intercept  for MSR 0x00000000-0x00001FFF
    //   Region 1 (offset 0x0400): Write intercept for MSR 0x00000000-0x00001FFF
    //   Region 2 (offset 0x0800): Read intercept  for MSR 0xC0000000-0xC0001FFF
    //   Region 3 (offset 0x0C00): Write intercept for MSR 0xC0000000-0xC0001FFF

    u32 msr_index  = 0;
    u32 read_base  = 0;
    u32 write_base = 0;

    if (msr <= 0x1FFFu) {
        msr_index  = msr;
        read_base  = 0x0000;
        write_base = 0x0400;
    } else if (msr >= 0xC0000000u && msr <= 0xC0001FFFu) {
        msr_index  = msr - 0xC0000000u;
        read_base  = 0x0800;
        write_base = 0x0C00;
    } else {
        return; // MSR not covered by bitmap — will always cause VM-exit
    }

    if (intercept_read)
        bitmap_4k[read_base  + msr_index / 8] |=  (1u << (msr_index % 8));
    else
        bitmap_4k[read_base  + msr_index / 8] &= ~(1u << (msr_index % 8));

    if (intercept_write)
        bitmap_4k[write_base + msr_index / 8] |=  (1u << (msr_index % 8));
    else
        bitmap_4k[write_base + msr_index / 8] &= ~(1u << (msr_index % 8));
}

void set_lstar_intercept(u8* bitmap_4k, bool intercept) noexcept {
    // IA32_LSTAR (0xC0000082) — the target RIP for 64-bit syscall instruction.
    // Intercepting writes lets us detect when the OS changes the syscall handler.
    set_msr_bitmap_bit(bitmap_4k, 0xC0000082u, false, intercept);
}

core::Status install_msr_bitmap(u8* bitmap_4k) noexcept {
    if (!bitmap_4k) return core::Status::InvalidParam;

    // Start with all-zeros: no intercepts by default (fast path for most MSRs)
    std::memset(bitmap_4k, 0, 4096);

    // Syscall-related MSRs — intercept both reads and writes:
    //   IA32_EFER        (0xC0000080) — LME/LMA/SCE bits
    //   IA32_STAR        (0xC0000081) — legacy CS/SS selectors for syscall
    //   IA32_LSTAR       (0xC0000082) — 64-bit syscall handler address
    //   IA32_CSTAR       (0xC0000083) — compat syscall handler (32-bit)
    //   IA32_FMASK       (0xC0000084) — RFLAGS mask applied at syscall entry
    set_msr_bitmap_bit(bitmap_4k, 0xC0000080u, true, true); // IA32_EFER
    set_msr_bitmap_bit(bitmap_4k, 0xC0000081u, true, true); // IA32_STAR
    set_msr_bitmap_bit(bitmap_4k, 0xC0000082u, true, true); // IA32_LSTAR
    set_msr_bitmap_bit(bitmap_4k, 0xC0000083u, true, true); // IA32_CSTAR
    set_msr_bitmap_bit(bitmap_4k, 0xC0000084u, true, true); // IA32_FMASK

    // SYSENTER MSRs (IA32_SYSENTER_CS/ESP/EIP)
    set_msr_bitmap_bit(bitmap_4k, 0x174u, true, true);
    set_msr_bitmap_bit(bitmap_4k, 0x175u, true, true);
    set_msr_bitmap_bit(bitmap_4k, 0x176u, true, true);

    return core::Status::Ok;
}

// ── Syscall dispatcher ───────────────────────────────────────────────────
//
// Called by the VM-exit handler when a syscall instruction causes a VM-exit
// (via IA32_LSTAR interception).  Fills in the SyscallEvent and determines
// the appropriate action based on the default NT policy.

core::Status dispatch_syscall(u32 vector, u64 rax, u64 rdi, u64 rsi, u64 rdx,
                              u64 r10, u64 r8, u64 r9,
                              SyscallEvent& ev) noexcept {
    ev.vector = vector;
    ev.rax    = rax;
    ev.rdi    = rdi;
    ev.rsi    = rsi;
    ev.rdx    = rdx;
    ev.r10    = r10;
    ev.r8     = r8;
    ev.r9     = r9;

    // On Windows x64, the syscall number is in the low 12 bits of RAX.
    // (High bits are used by Wow64 for the service table index.)
    u32 sysnum = static_cast<u32>(rax) & 0xFFFu;

    // Apply default NT syscall policy
    SyscallSensitivity sens = default_policy(sysnum);
    switch (sens) {
        case SyscallSensitivity::Trace: ev.action = SyscallAction::Trace;  break;
        case SyscallSensitivity::Block: ev.action = SyscallAction::Block;  break;
        default:                        ev.action = SyscallAction::Allow;  break;
    }

#ifdef _KERNEL_MODE
    // Log trace and block events to the ring buffer
    if (ev.action == SyscallAction::Trace || ev.action == SyscallAction::Block) {
        u32 core_id = KeGetCurrentProcessorNumberEx(NULL);
        auto log_ev = driver::make_syscall_event(core_id, sysnum, static_cast<u32>(ev.action),
                                                 ev.rip, ev.r10, ev.rdx, ev.r8, ev.r9); // arguments for x64 syscall
        driver::event_log_push(log_ev);
    }
#endif

    return core::Status::Ok;
}

// ── Name lookup ─────────────────────────────────────────────────────────

const char* syscall_name(u32 vector) noexcept {
    // Extract Windows syscall number (low 12 bits)
    u32 sysnum = vector & 0xFFFu;
    return nt_syscall_name(sysnum);
}

} // namespace sentinel::syscall
