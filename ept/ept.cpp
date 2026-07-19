#include "ept.hpp"
#include "../core/types.hpp"

#include <cstring>
#include <new>

namespace sentinel::ept {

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

core::Status init(EptState& s, u64 ept_pml4_phys) noexcept {
    auto* p = reinterpret_cast<EptPageTable*>(ept_pml4_phys);
    s.pml4 = p;
    s.pml4_phys = ept_pml4_phys;
    s.hook_pte = nullptr;
    s.hook_guest_phys = 0;
    s.hook_real_pfn = 0;
    s.ready = true;
    return core::Status::Ok;
}

core::Status build_identity_map(EptState& s) noexcept {
    if (!s.ready) return core::Status::EptBuildFailed;
    std::memset(s.pml4, 0, sizeof(EptPageTable));
    return core::Status::Ok;
}

core::Status split_large_page(EptState& s, u64 gpa) noexcept {
    if (!s.ready) return core::Status::EptBuildFailed;
    EptPte* pde = pd_entry(s.pml4, gpa);
    if (!pde) return core::Status::EptBuildFailed;
    if (!(pde->raw & EptPte::Large)) return core::Status::Ok;

    u64 original_phys = pde->raw & ~0x1FFFFFull;
    u64 original_perm = pde->raw & 0x7u;
    auto* new_pt = new (std::nothrow) EptPageTable;
    if (!new_pt) return core::Status::NoMemory;
    std::memset(new_pt, 0, sizeof(EptPageTable));
    for (u32 i = 0; i < 512; ++i) {
        new_pt->entries[i].raw = (original_phys + i * 0x1000ull) |
                                 original_perm |
                                 EptPte::Read | EptPte::Write | EptPte::Execute;
    }
    pde->raw = reinterpret_cast<u64>(new_pt) | 1u;
    return core::Status::Ok;
}

core::Status hook_page_execute_only(EptState& s, u64 gpa) noexcept {
    if (!s.ready) return core::Status::EptBuildFailed;
    gpa &= ~0xFFFull;
    if (auto st = split_large_page(s, gpa); st != core::Status::Ok) return st;

    EptPte* pte = pt_entry(s.pml4, gpa);
    if (!pte) return core::Status::EptBuildFailed;

    s.hook_pte = pte;
    s.hook_guest_phys = gpa;
    s.hook_real_pfn = pte->raw & ~0xFFFull;
    pte->raw = (s.hook_real_pfn) | EptPte::Read | EptPte::Execute;
    pte->raw &= ~(static_cast<u64>(EptPte::Write));
    return core::Status::Ok;
}

core::Status unhook_page(EptState& s) noexcept {
    if (!s.hook_pte) return core::Status::Ok;
    s.hook_pte->raw = s.hook_real_pfn | EptPte::Read | EptPte::Write | EptPte::Execute;
    s.hook_pte = nullptr;
    s.hook_guest_phys = 0;
    s.hook_real_pfn = 0;
    return core::Status::Ok;
}

u64 pointer_to_pml4(const EptState& s) noexcept {
    return s.pml4_phys;
}

u32 ept_mt_for(u8 pat_value) noexcept {
    switch (pat_value & 0x7u) {
        case 0: return 6;
        case 1: return 4;
        case 2: return 5;
        case 3: return 6;
        case 4: return 4;
        case 5: return 5;
        case 6: return 6;
        case 7: return 6;
    }
    return 6;
}

void set_ept_pml4(EptState& s, u64 pml4_phys) noexcept {
    s.pml4 = reinterpret_cast<EptPageTable*>(pml4_phys);
    s.pml4_phys = pml4_phys;
}

}
