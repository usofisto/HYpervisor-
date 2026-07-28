#include "ept.hpp"
#include "../core/types.hpp"

#include <cstring>
#include <new>

#if defined(_KERNEL_MODE)
#include <ntddk.h>
#endif

namespace sentinel::ept {

// ── Page table walkers (private) ────────────────────────────────────────

static EptPte* pml4_entry(EptPageTable* pml4, u64 gpa) noexcept {
    return &pml4->entries[(gpa >> 39) & 0x1FF];
}
static EptPte* pdpt_entry(EptPageTable* pml4, u64 gpa) noexcept {
    EptPte* pml4e = pml4_entry(pml4, gpa);
    if (!(pml4e->raw & 1u)) return nullptr;
    auto* pdpt = reinterpret_cast<EptPageTable*>(pml4e->raw & ~0xFFFull);
    return &pdpt->entries[(gpa >> 30) & 0x1FF];
}
static EptPte* pd_entry(EptPageTable* pml4, u64 gpa) noexcept {
    EptPte* pdpte = pdpt_entry(pml4, gpa);
    if (!pdpte || !(pdpte->raw & 1u)) return nullptr;
    auto* pd = reinterpret_cast<EptPageTable*>(pdpte->raw & ~0xFFFull);
    return &pd->entries[(gpa >> 21) & 0x1FF];
}
static EptPte* pt_entry(EptPageTable* pml4, u64 gpa) noexcept {
    EptPte* pde = pd_entry(pml4, gpa);
    if (!pde || !(pde->raw & 1u)) return nullptr;
    auto* pt = reinterpret_cast<EptPageTable*>(pde->raw & ~0xFFFull);
    return &pt->entries[(gpa >> 12) & 0x1FF];
}

// ── Init ─────────────────────────────────────────────────────────────────

core::Status init(EptState& s, u64 ept_pml4_phys) noexcept {
    s.pml4       = reinterpret_cast<EptPageTable*>(ept_pml4_phys);
    s.pml4_phys  = ept_pml4_phys;
    s.hook_count = 0;
    s.ready      = false;
    std::memset(s.hooks, 0, sizeof(s.hooks));
    return core::Status::Ok;
}

// ── Identity map: maps physical 0..4 GB as RWX using 2 MB large pages ─────
//
// A real production driver should walk E820 / MmGetPhysicalMemoryRanges to
// only map actual RAM.  For research and educational purposes we map the full
// 4 GB range; any access to a non-existent frame will trigger a machine-check
// on real hardware but is safe in a VM or on a developer machine.
//
// Structure: PML4[0] -> PDPT (4 entries for 0, 1, 2, 3 GB) ->
//            PD[512 entries per PDPT entry] -> each PD entry is a 2 MB large page.
//
// Memory is allocated from non-paged pool so it is always resident and has
// a known virtual->physical mapping via MmGetPhysicalAddress.

core::Status build_identity_map(EptState& s) noexcept {
    if (!s.pml4) return core::Status::EptBuildFailed;
    std::memset(s.pml4, 0, sizeof(EptPageTable));

#if defined(_KERNEL_MODE)
    // Allocate PDPT (4 GB needs 1 PDPT with 4 entries)
    PHYSICAL_ADDRESS maxPhys;
    maxPhys.QuadPart = 0xFFFFFFFFFFFFFFFFLL;

    auto* pdpt = static_cast<EptPageTable*>(
        MmAllocateContiguousMemory(sizeof(EptPageTable), maxPhys));
    if (!pdpt) return core::Status::NoMemory;
    std::memset(pdpt, 0, sizeof(EptPageTable));

    u64 pdpt_phys = MmGetPhysicalAddress(pdpt).QuadPart;

    // PML4[0] -> PDPT
    s.pml4->entries[0].raw = pdpt_phys | EptPte::Read | EptPte::Write | EptPte::Execute;

    // Each of the 4 PDPT entries covers 1 GB -> 512 × 2 MB pages
    for (u32 pdpt_i = 0; pdpt_i < 4; ++pdpt_i) {
        auto* pd = static_cast<EptPageTable*>(
            MmAllocateContiguousMemory(sizeof(EptPageTable), maxPhys));
        if (!pd) return core::Status::NoMemory;
        std::memset(pd, 0, sizeof(EptPageTable));

        u64 pd_phys = MmGetPhysicalAddress(pd).QuadPart;
        pdpt->entries[pdpt_i].raw = pd_phys | EptPte::Read | EptPte::Write | EptPte::Execute;

        for (u32 pd_i = 0; pd_i < 512; ++pd_i) {
            // Physical address of this 2 MB frame
            u64 phys_base = (static_cast<u64>(pdpt_i) << 30) |
                            (static_cast<u64>(pd_i)   << 21);
            // Large page: bit 7 set, RWX, WB memory type (bits 5:3 = 6)
            pd->entries[pd_i].raw = phys_base
                                  | EptPte::Large
                                  | EptPte::Read | EptPte::Write | EptPte::Execute
                                  | EptPte::MemTypeWB;
        }
    }
#else
    // Non-kernel build (unit test): just zero the PML4 — tests use mock walkers
    (void)s;
#endif

    s.ready = true;
    return core::Status::Ok;
}

// ── Large-page split: replace a 2 MB PDE with a PT of 4 KB PTEs ─────────

core::Status split_large_page(EptState& s, u64 gpa) noexcept {
    if (!s.ready) return core::Status::EptBuildFailed;
    EptPte* pde = pd_entry(s.pml4, gpa);
    if (!pde) return core::Status::EptBuildFailed;
    if (!(pde->raw & EptPte::Large)) return core::Status::Ok; // already 4 KB

    u64 original_phys = pde->raw & ~0x1FFFFFull; // 2 MB-aligned base
    u64 original_perm = pde->raw &  0x7u;         // RWX bits

#if defined(_KERNEL_MODE)
    PHYSICAL_ADDRESS maxPhys;
    maxPhys.QuadPart = 0xFFFFFFFFFFFFFFFFLL;
    auto* new_pt = static_cast<EptPageTable*>(
        MmAllocateContiguousMemory(sizeof(EptPageTable), maxPhys));
#else
    auto* new_pt = new (std::nothrow) EptPageTable;
#endif
    if (!new_pt) return core::Status::NoMemory;
    std::memset(new_pt, 0, sizeof(EptPageTable));

    for (u32 i = 0; i < 512; ++i) {
        new_pt->entries[i].raw = (original_phys + i * 0x1000ull)
                               | original_perm
                               | EptPte::MemTypeWB;
    }

#if defined(_KERNEL_MODE)
    u64 new_pt_phys = MmGetPhysicalAddress(new_pt).QuadPart;
    pde->raw = new_pt_phys | EptPte::Read | EptPte::Write | EptPte::Execute;
#else
    pde->raw = reinterpret_cast<u64>(new_pt) | 1u;
#endif
    return core::Status::Ok;
}

// ── Internal: allocate a free hook slot ─────────────────────────────────

static EptHook* alloc_hook_slot(EptState& s) noexcept {
    for (u32 i = 0; i < EPT_MAX_HOOKS; ++i) {
        if (!s.hooks[i].active)
            return &s.hooks[i];
    }
    return nullptr; // hook table full
}

// ── Extended multi-hook API ──────────────────────────────────────────────

core::Status hook_page_execute_only_ex(EptState& s, u64 gpa) noexcept {
    if (!s.ready) return core::Status::EptBuildFailed;
    gpa &= ~0xFFFull; // align to 4 KB

    if (is_hooked(s, gpa)) return core::Status::AlreadyEnabled;

    EptHook* slot = alloc_hook_slot(s);
    if (!slot) return core::Status::NoMemory;

    if (auto st = split_large_page(s, gpa); st != core::Status::Ok) return st;

    EptPte* pte = pt_entry(s.pml4, gpa);
    if (!pte) return core::Status::EptBuildFailed;

    slot->pte          = pte;
    slot->guest_phys   = gpa;
    slot->original_pte = pte->raw;   // save full PTE before modification
    slot->active       = true;
    ++s.hook_count;

    // Apply execute-only: read=1, write=0, execute=1 (NX write triggers EPT violation)
    pte->raw = (pte->raw & ~(EptPte::Write | 0xFFFull))
             | (slot->original_pte & ~0xFFFull)  // preserve PFN
             | EptPte::Read | EptPte::Execute | EptPte::MemTypeWB;

    return core::Status::Ok;
}

core::Status unhook_page_by_gpa(EptState& s, u64 gpa) noexcept {
    gpa &= ~0xFFFull;
    for (u32 i = 0; i < EPT_MAX_HOOKS; ++i) {
        if (s.hooks[i].active && s.hooks[i].guest_phys == gpa) {
            s.hooks[i].pte->raw = s.hooks[i].original_pte;
            s.hooks[i]          = {};  // zero the slot
            --s.hook_count;
            return core::Status::Ok;
        }
    }
    return core::Status::NotEnabled;
}

void unhook_all(EptState& s) noexcept {
    for (u32 i = 0; i < EPT_MAX_HOOKS; ++i) {
        if (s.hooks[i].active) {
            s.hooks[i].pte->raw = s.hooks[i].original_pte;
            s.hooks[i]          = {};
        }
    }
    s.hook_count = 0;
}

bool is_hooked(const EptState& s, u64 gpa) noexcept {
    gpa &= ~0xFFFull;
    for (u32 i = 0; i < EPT_MAX_HOOKS; ++i) {
        if (s.hooks[i].active && s.hooks[i].guest_phys == gpa)
            return true;
    }
    return false;
}

// ── Legacy single-hook API (delegates to multi-hook, uses slot 0) ────────

core::Status hook_page_execute_only(EptState& s, u64 gpa) noexcept {
    return hook_page_execute_only_ex(s, gpa);
}

core::Status unhook_page(EptState& s) noexcept {
    // Legacy: remove the first active hook
    for (u32 i = 0; i < EPT_MAX_HOOKS; ++i) {
        if (s.hooks[i].active)
            return unhook_page_by_gpa(s, s.hooks[i].guest_phys);
    }
    return core::Status::Ok;
}

// ── Utilities ─────────────────────────────────────────────────────────────

u64 pointer_to_pml4(const EptState& s) noexcept {
    return s.pml4_phys;
}

u32 ept_mt_for(u8 pat_value) noexcept {
    // Intel SDM: IA32_PAT memory types -> EPT memory types
    switch (pat_value & 0x7u) {
        case 0: return 0; // UC
        case 1: return 4; // WC
        case 2: return 5; // WT (mapped to EPT WT)
        case 3: return 6; // WP (mapped to EPT WB as closest)
        case 4: return 4; // WB-aliased as WC in PAT (unusual)
        case 5: return 5; // WT
        case 6: return 0; // UC- (strong uncacheable)
        case 7: return 6; // WB
    }
    return 6; // default WB
}

void set_ept_pml4(EptState& s, u64 pml4_phys) noexcept {
    s.pml4      = reinterpret_cast<EptPageTable*>(pml4_phys);
    s.pml4_phys = pml4_phys;
}

} // namespace sentinel::ept
