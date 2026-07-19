#pragma once

#include "../core/types.hpp"

namespace sentinel::ept {

using core::u8;
using core::u16;
using core::u32;
using core::u64;

struct EptPte {
    u64 raw;
    static constexpr u64 Read       = 1u << 0;
    static constexpr u64 Write      = 1u << 1;
    static constexpr u64 Execute    = 1u << 2;
    static constexpr u64 IgnorePAT  = 1u << 6;
    static constexpr u64 Large      = 1u << 7;
    static constexpr u64 Accessed   = 1u << 8;
    static constexpr u64 Dirty      = 1u << 9;
    static constexpr u64 MemTypeUC  = 0u << 3;
    static constexpr u64 MemTypeWC  = 1u << 3;
    static constexpr u64 MemTypeWT  = 4u << 3;
    static constexpr u64 MemTypeWP  = 5u << 3;
    static constexpr u64 MemTypeWB  = 6u << 3;
    static constexpr u64 DefaultRWX = Read | Write | Execute;
    static constexpr u64 DefaultRead = Read | Execute;
};

struct EptPageTable {
    EptPte entries[512];
};

struct EptState {
    EptPageTable* pml4;
    u64           pml4_phys;
    EptPte*       hook_pte;          // when we split a 2MB mapping, the page-level PTE that was originally large
    u64           hook_guest_phys;   // 4KB-aligned guest physical address that is "hooked" (EXEC-only / NX)
    u64           hook_real_pfn;     // the original (read-only) frame hidden behind the hook
    bool          ready;
};

core::Status init(EptState& s, u64 ept_pml4_phys) noexcept;
core::Status build_identity_map(EptState& s) noexcept;
core::Status split_large_page(EptState& s, u64 gpa) noexcept;
core::Status hook_page_execute_only(EptState& s, u64 gpa) noexcept;
core::Status unhook_page(EptState& s) noexcept;

u64   pointer_to_pml4(const EptState& s) noexcept;
u32   ept_mt_for(u8 pat_value) noexcept;
void  set_ept_pml4(EptState& s, u64 pml4_phys) noexcept;

}
