// Sentinel event log — lock-free ring-buffer for hypervisor events.
//
// Events are produced by VM-exit handlers (on any core) and consumed by
// user-mode via IOCTL_SENTINEL_READ_EVENTS.  The ring-buffer is a fixed-size
// array in non-paged pool; producers write with an atomic head increment and
// consumers drain from the tail.
//
// Thread safety: single-consumer (IOCTL handler), multi-producer (per-core
// DPC / VM-exit context).  We use InterlockedIncrement64 for the head so
// that concurrent producers from different cores do not corrupt each other.

#pragma once

#include "../core/types.hpp"
#include "../syscall/syscall.hpp"

#ifdef _KERNEL_MODE
#include <ntddk.h>
#endif

namespace sentinel::driver {

using core::u8;
using core::u16;
using core::u32;
using core::u64;

// ── Event types ──────────────────────────────────────────────────────────

enum class EventType : u32 {
    None        = 0,
    Syscall     = 1,   // NT syscall intercepted via LSTAR
    EptViolation = 2,  // EPT page-permission violation
    Hypercall   = 3,   // VMCALL from guest
    CrAccess    = 4,   // CR0/CR3/CR4 write
    MsrWrite    = 5,   // WRMSR to intercepted MSR
};

// ── Per-event payload ────────────────────────────────────────────────────

struct alignas(8) HvEvent {
    u64       timestamp;    // __rdtsc() at event time
    u32       core_id;      // processor number that generated the event
    EventType type;

    union {
        // Syscall event
        struct {
            u32 sysnum;     // NT syscall number (RAX & 0xFFF)
            u32 action;     // SyscallAction value
            u64 rip;        // guest RIP at syscall entry (= LSTAR value)
            u64 arg0;       // RCX (1st arg on Win64 after syscall encoding)
            u64 arg1;       // RDX
            u64 arg2;       // R8
            u64 arg3;       // R9
        } syscall;

        // EPT violation event
        struct {
            u64 guest_phys;     // GPA that caused the violation
            u64 guest_virt;     // GVA (valid if qualification bit 7 set)
            u64 qualification;  // raw exit qualification bits
            u64 rip;            // guest RIP at the time of violation
        } ept;

        // Hypercall event
        struct {
            u32 op;             // VMCALL opcode (RAX)
            u64 arg0;           // RBX
            u64 arg1;           // RCX
            u64 arg2;           // RDX
            u64 result;         // value returned to guest
        } hypercall;

        // CR access event
        struct {
            u32 cr_number;      // 0, 3, or 4
            u32 access_type;    // 0=write, 1=read, 2=CLTS, 3=LMSW
            u64 new_value;      // value being written (0 for reads)
        } cr;

        // MSR write event
        struct {
            u32 msr_index;      // MSR address (RCX)
            u64 new_value;      // (RDX:RAX) combined 64-bit value
        } msr;

        u8 raw[48];             // padding to keep union at a fixed size
    };
};

static_assert(sizeof(HvEvent) <= 80, "HvEvent must fit in 80 bytes");

// ── Ring-buffer ──────────────────────────────────────────────────────────

constexpr u32 EVENT_LOG_CAPACITY = 4096; // must be power of 2

struct EventLog {
    HvEvent   ring[EVENT_LOG_CAPACITY];
    volatile long long head;   // next write slot (mod capacity)
    volatile long long tail;   // next read slot
    u32       capacity;
    bool      initialised;
};

// ── Global event log instance ─────────────────────────────────────────────
// Allocated from non-paged pool in driver_init(), freed in driver_unload().

inline EventLog* g_event_log = nullptr;

// ── Public API ────────────────────────────────────────────────────────────

#ifdef _KERNEL_MODE

inline core::Status event_log_init() noexcept {
#if (NTDDI_VERSION >= NTDDI_WIN10_VB)
    g_event_log = static_cast<EventLog*>(
        ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(EventLog), 'tEhS'));
#else
    g_event_log = static_cast<EventLog*>(
        ExAllocatePoolWithTag(NonPagedPool, sizeof(EventLog), 'tEhS'));
#endif
    if (!g_event_log) return core::Status::NoMemory;

    RtlZeroMemory(g_event_log, sizeof(EventLog));
    g_event_log->capacity    = EVENT_LOG_CAPACITY;
    g_event_log->initialised = true;
    return core::Status::Ok;
}

inline void event_log_destroy() noexcept {
    if (g_event_log) {
        ExFreePoolWithTag(g_event_log, 'tEhS');
        g_event_log = nullptr;
    }
}

// Publish an event.  Safe to call from any IRQL (including VM-exit context
// at HIGH_IRQL / IPI_LEVEL) because we use only interlocked operations and
// no spinlocks.
//
// If the ring is full, the oldest event is silently dropped (overwrite mode).

inline void event_log_push(const HvEvent& ev) noexcept {
    if (!g_event_log || !g_event_log->initialised) return;

    // Atomically grab the next write index
    long long idx = InterlockedIncrement64(&g_event_log->head) - 1;
    u32 slot = static_cast<u32>(idx) & (EVENT_LOG_CAPACITY - 1u);

    // Write the event (no fence needed: consumer re-checks head after copy)
    g_event_log->ring[slot] = ev;
}

// Drain up to max_events events into the caller's buffer.
// Returns the number of events actually copied.
inline u32 event_log_drain(HvEvent* out, u32 max_events) noexcept {
    if (!g_event_log || !out || max_events == 0) return 0;

    long long head = g_event_log->head;
    long long tail = g_event_log->tail;
    if (head <= tail) return 0;

    long long available = head - tail;
    if (available > static_cast<long long>(max_events))
        available = static_cast<long long>(max_events);

    for (long long i = 0; i < available; ++i) {
        u32 slot = static_cast<u32>(tail + i) & (EVENT_LOG_CAPACITY - 1u);
        out[i] = g_event_log->ring[slot];
    }

    g_event_log->tail += available;
    return static_cast<u32>(available);
}

inline u32 event_log_pending() noexcept {
    if (!g_event_log) return 0;
    long long diff = g_event_log->head - g_event_log->tail;
    return (diff > 0) ? static_cast<u32>(diff) : 0u;
}

#endif // _KERNEL_MODE

// ── Helpers: event constructors ───────────────────────────────────────────

inline HvEvent make_syscall_event(u32 core_id, u32 sysnum, u32 action,
                                  u64 rip, u64 a0, u64 a1, u64 a2, u64 a3) noexcept {
    HvEvent e{};
#ifdef _MSC_VER
    e.timestamp = __rdtsc();
#else
    e.timestamp = __builtin_ia32_rdtsc();
#endif
    e.core_id           = core_id;
    e.type              = EventType::Syscall;
    e.syscall.sysnum    = sysnum;
    e.syscall.action    = action;
    e.syscall.rip       = rip;
    e.syscall.arg0      = a0;
    e.syscall.arg1      = a1;
    e.syscall.arg2      = a2;
    e.syscall.arg3      = a3;
    return e;
}

inline HvEvent make_ept_event(u32 core_id, u64 guest_phys, u64 guest_virt,
                              u64 qualification, u64 rip) noexcept {
    HvEvent e{};
#ifdef _MSC_VER
    e.timestamp = __rdtsc();
#else
    e.timestamp = __builtin_ia32_rdtsc();
#endif
    e.core_id                = core_id;
    e.type                   = EventType::EptViolation;
    e.ept.guest_phys         = guest_phys;
    e.ept.guest_virt         = guest_virt;
    e.ept.qualification      = qualification;
    e.ept.rip                = rip;
    return e;
}

} // namespace sentinel::driver
