#pragma once

#include "../core/types.hpp"
#include "../vmx/vmcs_fields.hpp"

namespace sentinel::syscall {

using core::u8;
using core::u16;
using core::u32;
using core::u64;

enum class SyscallAction : u32 {
    Allow    = 0,
    Block    = 1,
    Trace    = 2,
    Emulate  = 3,
};

struct SyscallEvent {
    u32           vector;
    u64           rax;
    u64           rdi;
    u64           rsi;
    u64           rdx;
    u64           r10;
    u64           r8;
    u64           r9;
    u64           r11;
    u64           rip;
    u64           cr3;
    u64           guest_phys_rip;
    SyscallAction action;
};

core::Status install_msr_bitmap(u8* bitmap_4k) noexcept;
void        set_lstar_intercept(u8* bitmap_4k, bool intercept) noexcept;
void        set_msr_bitmap_bit(u8* bitmap_4k, u32 msr, bool intercept_read, bool intercept_write) noexcept;

core::Status dispatch_syscall(u32 vector, u64 rax, u64 rdi, u64 rsi, u64 rdx, u64 r10, u64 r8, u64 r9,
                              SyscallEvent& ev) noexcept;
const char*  syscall_name(u32 vector) noexcept;

}
