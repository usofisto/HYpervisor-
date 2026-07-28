// SentinelHv — Type-1 Hypervisor WDM Driver
//
// DriverEntry: creates device, starts VMX on ALL cores via KeGenericCallDpc.
// Unload: VMXOFF on all cores, frees per-core state, deletes device.
// IOCTL: user-mode queries VMX info, starts/stops VMX, issues hypercalls.

#include "ioctl.hpp"
#include "runtime_state.hpp"
#include "event_log.hpp"

#ifdef _KERNEL_MODE

extern "C" {
    DRIVER_INITIALIZE DriverEntry;
    static DRIVER_UNLOAD SentinelUnload;
    static NTSTATUS SentinelCreateClose(PDEVICE_OBJECT, PIRP);
    static NTSTATUS SentinelDeviceControl(PDEVICE_OBJECT, PIRP);
}

static PDEVICE_OBJECT g_DeviceObject = NULL;
static BOOLEAN        g_DriverActive = FALSE;
static UINT32         g_BuildVersion = 0x00010000u;

// ── DriverEntry ────────────────────────────────────────────────────

extern "C" NTSTATUS DriverEntry(
    _In_ PDRIVER_OBJECT  DriverObject,
    _In_ PUNICODE_STRING RegistryPath
) {
    UNREFERENCED_PARAMETER(RegistryPath);

    NTSTATUS status;
    UNICODE_STRING deviceName;
    UNICODE_STRING symlink;
    RtlInitUnicodeString(&deviceName, sentinel::driver::SENTINEL_DEVICE_NAME);
    RtlInitUnicodeString(&symlink,  sentinel::driver::SENTINEL_SYMLINK_NAME);

    status = IoCreateDevice(DriverObject, 0, &deviceName, FILE_DEVICE_UNKNOWN,
                            FILE_DEVICE_SECURE_OPEN, FALSE, &g_DeviceObject);
    if (!NT_SUCCESS(status)) return status;

    status = IoCreateSymbolicLink(&symlink, &deviceName);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(g_DeviceObject);
        return status;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE]         = SentinelCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]          = SentinelCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = SentinelDeviceControl;
    DriverObject->DriverUnload                          = SentinelUnload;

    // Start VMX on ALL active cores.
    // KeGenericCallDpc fires init_core_dpc on each processor, which:
    //   - allocates VMXON/VMCS regions with physical addresses
    //   - sets up EPT identity map and MSR bitmap
    //   - executes VMXON on the owning core
    status = sentinel::driver::event_log_init();
    if (!NT_SUCCESS(status)) {
        IoDeleteSymbolicLink(&symlink);
        IoDeleteDevice(g_DeviceObject);
        return status;
    }

    status = sentinel::runtime::init_all_cores();
    if (!NT_SUCCESS(status)) {
        sentinel::driver::event_log_destroy();
        IoDeleteSymbolicLink(&symlink);
        IoDeleteDevice(g_DeviceObject);
        return status;
    }

    g_DriverActive = TRUE;
    return STATUS_SUCCESS;
}

// ── Unload ──────────────────────────────────────────────────────────

static void SentinelUnload(_In_ PDRIVER_OBJECT DriverObject) {
    UNREFERENCED_PARAMETER(DriverObject);

    // VMXOFF on every core, free per-core state
    sentinel::runtime::teardown_all_cores();
    sentinel::driver::event_log_destroy();

    UNICODE_STRING symlink;
    RtlInitUnicodeString(&symlink, sentinel::driver::SENTINEL_SYMLINK_NAME);
    IoDeleteSymbolicLink(&symlink);

    if (g_DeviceObject)
        IoDeleteDevice(g_DeviceObject);

    g_DriverActive = FALSE;
}

// ── Create / Close ──────────────────────────────────────────────────

static NTSTATUS SentinelCreateClose(PDEVICE_OBJECT, PIRP Irp) {
    Irp->IoStatus.Status      = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

// ── IOCTL handler ──────────────────────────────────────────────────

static NTSTATUS SentinelDeviceControl(PDEVICE_OBJECT, PIRP Irp) {
    PIO_STACK_LOCATION irpSp = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS           status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG              bytes  = 0;

    ULONG code = irpSp->Parameters.DeviceIoControl.IoControlCode;

    switch (code) {

    // ── GET_INFO: report VMX capabilities for the current core ────
    case sentinel::driver::IOCTL_SENTINEL_GET_INFO: {
        auto* out = (sentinel::driver::VmxInfoRequest*)Irp->AssociatedIrp.SystemBuffer;
        if (!out) { status = STATUS_BUFFER_TOO_SMALL; break; }
        RtlZeroMemory(out, sizeof(*out));
        out->size = sizeof(*out);

        auto caps = core::probe_vmx_capabilities();
        out->vmx_supported          = caps.supported ? 1 : 0;
        out->ept_supported          = caps.ept_supported ? 1 : 0;
        out->unrestricted_guest     = caps.unrestricted_guest ? 1 : 0;
        out->vmx_basic_revision     = caps.vmx_basic_revision;
        out->vmx_basic_region_size  = caps.vmx_basic_region_size;
        out->ept_capabilities       = caps.ept_capabilities;
        out->num_cores              = sentinel::runtime::active_core_count();
        out->build_version          = g_BuildVersion;

        bytes  = sizeof(*out);
        status = STATUS_SUCCESS;
        break;
    }

    // ── VMX_START: load VMCS and launch on a specific core ────────
    case sentinel::driver::IOCTL_SENTINEL_VMX_START: {
        auto* req = (sentinel::driver::VmxStartRequest*)Irp->AssociatedIrp.SystemBuffer;
        if (!req) { status = STATUS_BUFFER_TOO_SMALL; break; }

        if (req->cpu_index >= sentinel::runtime::active_core_count()) {
            status = STATUS_INVALID_PARAMETER;
            break;
        }

        auto* s = sentinel::runtime::get_core_state(req->cpu_index);
        if (!s || !s->vmxon_active) {
            status = STATUS_DEVICE_NOT_READY;
            break;
        }

        // Configure VMCS on this core (must be called on the target core
        // in a real implementation — here we do it from IOCTL context
        // for simplicity; a production driver would use KeSetTargetProcessorDpc)
        auto st = sentinel::runtime::configure_vmcs(*s, req->guest_rip, req->guest_rsp);
        status = (st == core::Status::Ok) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
        break;
    }

    // ── HYPERCALL: issue VMCALL from the current core ─────────────
    case sentinel::driver::IOCTL_SENTINEL_HYPERCALL: {
        auto* req = (sentinel::driver::HypercallRequest*)Irp->AssociatedIrp.SystemBuffer;
        if (!req) { status = STATUS_BUFFER_TOO_SMALL; break; }

        // VMCALL must execute on the core that has an active VMCS.
        // In a full implementation this would be dispatched to the
        // correct core via DPC.
        auto* s = sentinel::runtime::get_current_core_state();
        if (!s || !s->launched) {
            status = STATUS_DEVICE_NOT_READY;
            break;
        }

        req->result = 0xDEADCAFEull; // placeholder
        req->status = 0;
        bytes  = sizeof(*req);
        status = STATUS_SUCCESS;
        break;
    }

    // ── EPT_HOOK: hook a guest physical page on the current core ──
    case sentinel::driver::IOCTL_SENTINEL_EPT_HOOK: {
        auto* req = (sentinel::driver::EptHookRequest*)Irp->AssociatedIrp.SystemBuffer;
        if (!req) { status = STATUS_BUFFER_TOO_SMALL; break; }

        auto* s = sentinel::runtime::get_current_core_state();
        if (!s || !s->vmxon_active) {
            status = STATUS_DEVICE_NOT_READY;
            break;
        }

        core::Status st = core::Status::NotImplemented;
        if (req->hook_exec && !req->hook_write) {
            st = sentinel::ept::hook_page_execute_only_ex(s->ept, req->guest_phys);
        }
        status = (st == core::Status::Ok) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
        break;
    }

    // ── READ_EVENTS: fetch event log ──────────────────────────────
    case sentinel::driver::IOCTL_SENTINEL_READ_EVENTS: {
        auto* req = (sentinel::driver::EventBufferRequest*)Irp->AssociatedIrp.SystemBuffer;
        if (!req) { status = STATUS_BUFFER_TOO_SMALL; break; }

        ULONG in_len = irpSp->Parameters.DeviceIoControl.InputBufferLength;
        ULONG out_len = irpSp->Parameters.DeviceIoControl.OutputBufferLength;
        ULONG max_ev = req->max_events;
        
        if (in_len < sizeof(sentinel::driver::EventBufferRequest) || 
            out_len < sizeof(sentinel::driver::EventBufferRequest) + max_ev * sizeof(sentinel::driver::HvEvent)) {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        sentinel::driver::HvEvent* events = (sentinel::driver::HvEvent*)(req + 1);
        
        req->events_read = sentinel::driver::event_log_drain(events, max_ev);
        req->events_pending = sentinel::driver::event_log_pending();
        
        bytes = sizeof(sentinel::driver::EventBufferRequest) + req->events_read * sizeof(sentinel::driver::HvEvent);
        status = STATUS_SUCCESS;
        break;
    }

    default:
        status = STATUS_INVALID_DEVICE_REQUEST;
        break;
    }

    Irp->IoStatus.Status      = status;
    Irp->IoStatus.Information = bytes;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return status;
}

#endif // _KERNEL_MODE
