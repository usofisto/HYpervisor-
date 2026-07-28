#pragma once

#ifdef _KERNEL_MODE
#include <ntddk.h>
#else
#include <windows.h>
#include <winioctl.h>
#endif

namespace sentinel::driver {

#define SENTINEL_DEVICE_NAME  L"\\Device\\SentinelHv0"
#define SENTINEL_SYMLINK_NAME L"\\DosDevices\\SentinelHv0"

#define IOCTL_SENTINEL_GET_INFO      CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_SENTINEL_VMX_START     CTL_CODE(FILE_DEVICE_UNKNOWN, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_SENTINEL_VMX_STOP      CTL_CODE(FILE_DEVICE_UNKNOWN, 0x802, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_SENTINEL_HYPERCALL     CTL_CODE(FILE_DEVICE_UNKNOWN, 0x803, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_SENTINEL_EPT_HOOK      CTL_CODE(FILE_DEVICE_UNKNOWN, 0x804, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_SENTINEL_READ_EVENTS   CTL_CODE(FILE_DEVICE_UNKNOWN, 0x805, METHOD_BUFFERED, FILE_ANY_ACCESS)

struct VmxInfoRequest {
    UINT32 size;
    UINT32 vmx_supported;
    UINT32 ept_supported;
    UINT32 unrestricted_guest;
    UINT32 vmx_basic_revision;
    UINT32 vmx_basic_region_size;
    UINT64 ept_capabilities;
    UINT32 num_cores;
    UINT32 per_core_state_size;
    UINT32 build_version;
};

struct VmxStartRequest {
    UINT64 guest_rsp;
    UINT64 guest_rip;
    UINT64 host_stack;
    UINT32 cpu_index;
};

struct HypercallRequest {
    UINT64 rax;
    UINT64 rbx;
    UINT64 rcx;
    UINT64 rdx;
    UINT64 rsi;
    UINT64 rdi;
    UINT64 r8;
    UINT64 r9;
    UINT64 r10;
    UINT64 r11;
    UINT64 result;
    UINT32 status;
    UINT32 reserved;
};

struct EptHookRequest {
    UINT64 guest_phys;
    UINT32 hook_read;
    UINT32 hook_write;
    UINT32 hook_exec;
    UINT32 reserved;
};

// IOCTL_SENTINEL_READ_EVENTS passes this header followed by an array of HvEvent structs.
struct EventBufferRequest {
    UINT32 events_read;      // Output: number of events written to buffer
    UINT32 events_pending;   // Output: number of events still in the queue
    UINT32 max_events;       // Input: max number of events to read
};

}
