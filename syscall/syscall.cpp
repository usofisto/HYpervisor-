#include "syscall.hpp"
#include "../vmx/vmcs.hpp"

#include <cstring>

namespace sentinel::syscall {

using namespace sentinel::vmx;

void set_msr_bitmap_bit(u8* bitmap_4k, u32 msr, bool intercept_read, bool intercept_write) noexcept {
    if (!bitmap_4k) return;

    // Intel SDM Vol 3, Section 24.6.9 — MSR Bitmap Layout
    // 4 regions, each 1024 bytes (8192 bits = 8192 MSRs), 1 bit per MSR:
    //   Region 0 (offset 0x0000): Read intercept  for MSR 0x00000000-0x00001FFF
    //   Region 1 (offset 0x0400): Write intercept for MSR 0x00000000-0x00001FFF
    //   Region 2 (offset 0x0800): Read intercept  for MSR 0xC0000000-0xC0001FFF
    //   Region 3 (offset 0x0C00): Write intercept for MSR 0xC0000000-0xC0001FFF

    u32 msr_index = 0;
    u32 read_base = 0, write_base = 0;

    if (msr <= 0x1FFFu) {
        msr_index = msr;
        read_base  = 0x0000;
        write_base = 0x0400;
    } else if (msr >= 0xC0000000u && msr <= 0xC0001FFFu) {
        msr_index = msr - 0xC0000000u;
        read_base  = 0x0800;
        write_base = 0x0C00;
    } else {
        return; // MSR not covered by bitmap
    }

    if (intercept_read)
        bitmap_4k[read_base + msr_index / 8] |=  (1u << (msr_index % 8));
    else
        bitmap_4k[read_base + msr_index / 8] &= ~(1u << (msr_index % 8));

    if (intercept_write)
        bitmap_4k[write_base + msr_index / 8] |=  (1u << (msr_index % 8));
    else
        bitmap_4k[write_base + msr_index / 8] &= ~(1u << (msr_index % 8));
}

void set_lstar_intercept(u8* bitmap_4k, bool intercept) noexcept {
    set_msr_bitmap_bit(bitmap_4k, 0xC0000082u, false, intercept);
}

core::Status install_msr_bitmap(u8* bitmap_4k) noexcept {
    if (!bitmap_4k) return core::Status::InvalidParam;
    std::memset(bitmap_4k, 0, 4096);
    set_lstar_intercept(bitmap_4k, true);
    set_msr_bitmap_bit(bitmap_4k, 0xC0000080u, true,  true);
    set_msr_bitmap_bit(bitmap_4k, 0xC0000081u, true,  true);
    set_msr_bitmap_bit(bitmap_4k, 0xC0000082u, true,  true);
    set_msr_bitmap_bit(bitmap_4k, 0xC0000083u, true,  true);
    set_msr_bitmap_bit(bitmap_4k, 0xC0000084u, true,  true);
    set_msr_bitmap_bit(bitmap_4k, 0x174u,       true,  true);
    set_msr_bitmap_bit(bitmap_4k, 0x175u,       true,  true);
    set_msr_bitmap_bit(bitmap_4k, 0x176u,       true,  true);
    return core::Status::Ok;
}

core::Status dispatch_syscall(u32, u64 rax, u64 rdi, u64 rsi, u64 rdx, u64 r10, u64 r8, u64 r9,
                              SyscallEvent& ev) noexcept {
    ev.rax = rax;
    ev.rdi = rdi;
    ev.rsi = rsi;
    ev.rdx = rdx;
    ev.r10 = r10;
    ev.r8  = r8;
    ev.r9  = r9;
    ev.action = SyscallAction::Allow;

    switch (static_cast<u32>(rax)) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 9:
        case 10:
        case 11:
        case 12:
        case 21:
        case 35:
        case 59:
        case 231:
            ev.action = SyscallAction::Trace;
            break;
        default:
            ev.action = SyscallAction::Allow;
    }
    return core::Status::Ok;
}

const char* syscall_name(u32 vector) noexcept {
    switch (vector) {
        case 0:   return "read";
        case 1:   return "write";
        case 2:   return "open";
        case 3:   return "close";
        case 9:   return "mmap";
        case 10:  return "mprotect";
        case 11:  return "munmap";
        case 12:  return "brk";
        case 21:  return "access";
        case 35:  return "nanosleep";
        case 59:  return "execve";
        case 60:  return "exit";
        case 231: return "exit_group";
        case 322: return "execveat";
        default:  return "unknown";
    }
}

}
