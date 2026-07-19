#pragma once

#include <cstdint>
#include <cstddef>

namespace sentinel::core {

using u8  = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using usize = std::size_t;
using uptr = std::uintptr_t;

using i8  = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

enum class Status : u32 {
    Ok                 = 0,
    NotSupported       = 1,
    AlreadyEnabled     = 2,
    NotEnabled         = 3,
    InvalidParam       = 4,
    NoMemory           = 5,
    CpuidFailed        = 6,
    VmxonFailed        = 7,
    VmptrldFailed      = 8,
    VmclearFailed      = 9,
    VmwriteFailed      = 10,
    VmreadFailed       = 11,
    VmlaunchFailed     = 12,
    EptBuildFailed     = 13,
    AlignmentFault     = 14,
    NotAligned         = 15,
    DriverLoadFailed   = 16,
    IoctlFailed        = 17,
    NotImplemented     = 18,
};

constexpr u64 KiB(u64 n) { return n * 1024ull; }
constexpr u64 MiB(u64 n) { return n * 1024ull * 1024ull; }
constexpr u64 GiB(u64 n) { return n * 1024ull * 1024ull * 1024ull; }

constexpr u64 PageSize    = 0x1000;
constexpr u64 PageMask    = 0xFFF;
constexpr u64 PageShift   = 12;
constexpr u64 EptPteCount = 512;

constexpr u64 VmxRevisionId = 0x00000001u;

const char* status_to_string(Status s) noexcept;

}
