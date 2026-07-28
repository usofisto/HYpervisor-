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

// ── Per-hook entry ───────────────────────────────────────────────────
// Tracks one EPT page hook: the 4KB-aligned guest physical address,
// the PTE that was modified, and the original permissions/PFN so that
// unhooking can restore the mapping exactly.

struct EptHook {
    EptPte* pte;            // pointer to the 4KB PTE that was modified
    u64     guest_phys;     // 4KB-aligned GPA of the hooked page
    u64     original_pte;   // saved raw value before the hook was applied
    bool    active;         // true when this slot is occupied
};

constexpr u32 EPT_MAX_HOOKS = 64;

struct EptState {
    EptPageTable* pml4;
    u64           pml4_phys;
    bool          ready;

    // Multi-hook table (replaces single hook_pte / hook_guest_phys fields)
    EptHook  hooks[EPT_MAX_HOOKS];
    u32      hook_count;
};

core::Status init(EptState& s, u64 ept_pml4_phys) noexcept;
core::Status build_identity_map(EptState& s) noexcept;
core::Status split_large_page(EptState& s, u64 gpa) noexcept;

// Legacy single-hook API (kept for compatibility with existing IOCTL)
core::Status hook_page_execute_only(EptState& s, u64 gpa) noexcept;
core::Status unhook_page(EptState& s) noexcept;

// Extended multi-hook API
core::Status hook_page_execute_only_ex(EptState& s, u64 gpa) noexcept;
core::Status unhook_page_by_gpa(EptState& s, u64 gpa) noexcept;
void         unhook_all(EptState& s) noexcept;
bool         is_hooked(const EptState& s, u64 gpa) noexcept;

u64   pointer_to_pml4(const EptState& s) noexcept;
u32   ept_mt_for(u8 pat_value) noexcept;
void  set_ept_pml4(EptState& s, u64 pml4_phys) noexcept;

}
