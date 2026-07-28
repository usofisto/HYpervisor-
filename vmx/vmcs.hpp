#pragma once

#include "vmcs_fields.hpp"
#include "../core/types.hpp"

namespace sentinel::vmx {

using core::u8;
using core::u16;
using core::u32;
using core::u64;

class Vmcs {
public:
    static core::Status read(VmcsField f, u64& value) noexcept;
    static core::Status write(VmcsField f, u64 value) noexcept;
    static core::Status clear(u64 vmcs_phys) noexcept;
    static core::Status load_current(u64 vmcs_phys) noexcept;
    static core::Status launch() noexcept;
    static core::Status resume() noexcept;
    static u64           current() noexcept;

    static core::Status encode_control(u32 true_ctl,
                                        u32 mask_fixed0, u32 mask_fixed1,
                                        u32& encoded) noexcept;
    static const char*   exit_reason_name(u16 reason) noexcept;
    static const char*   field_name(VmcsField f) noexcept;
    static u16           field_width(VmcsField f) noexcept;
    static u16           field_class(VmcsField f) noexcept;
    static u16           field_type(VmcsField f) noexcept;
    static u16           field_index(VmcsField f) noexcept;
};

}
