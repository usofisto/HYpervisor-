// SentinelHv — Type-1 Hypervisor (WDM skeleton, Intel VT-x, EPT)
// NOTE: This is a real WDM driver entrypoint. Compile with Windows DDK (cl /kernel).
// In a host-only sandbox without WDK it will not link; the CMake build will produce
// a compile check and an user-mode simulator binary that runs the same C++ logic.

#include "ioctl.hpp"

#ifdef _KERNEL_MODE

extern "C" {
    DRIVER_INITIALIZE DriverEntry;
    static DRIVER_UNLOAD SentinelUnload;
    static NTSTATUS SentinelCreateClose(PDEVICE_OBJECT, PIRP);
    static NTSTATUS SentinelDeviceControl(PDEVICE_OBJECT, PIRP);

    // vm
    NTSTATUS VmxInitializeOnCurrentCore(void);
    void     VmxTeardownOnCurrentCore(void);
    BOOLEAN  VmxIsActiveOnCurrentCore(void);
    NTSTATUS VmxGetInfo(struct sentinel::driver::VmxInfoRequest* out);
    NTSTATUS VmxStartOnCurrentCore(struct sentinel::driver::VmxStartRequest* req);
    NTSTATUS VmxHypercallOnCurrentCore(struct sentinel::driver::HypercallRequest* req);
    NTSTATUS VmxEptHookOnCurrentCore(struct sentinel::driver::EptHookRequest* req);
}

static PDEVICE_OBJECT g_DeviceObject = NULL;
static BOOLEAN        g_DriverActive = FALSE;
static UINT32         g_BuildVersion = 0x00010000u;

extern "C" NTSTATUS DriverEntry(_In_ PDRIVER_OBJECT DriverObject,
                                _In_ PUNICODE_STRING RegistryPath) {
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

    g_DriverActive = TRUE;
    return STATUS_SUCCESS;
}

static void SentinelUnload(_In_ PDRIVER_OBJECT DriverObject) {
    UNICODE_STRING symlink;
    RtlInitUnicodeString(&symlink, sentinel::driver::SENTINEL_SYMLINK_NAME);
    IoDeleteSymbolicLink(&symlink);
    if (g_DeviceObject) IoDeleteDevice(g_DeviceObject);
    g_DriverActive = FALSE;
    (void)DriverObject;
}

static NTSTATUS SentinelCreateClose(PDEVICE_OBJECT, PIRP Irp) {
    Irp->IoStatus.Status      = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS SentinelDeviceControl(PDEVICE_OBJECT, PIRP Irp) {
    PIO_STACK_LOCATION irpSp = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS           status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG              bytes  = 0;

    switch (irpSp->Parameters.DeviceIoControl.IoControlCode) {
        case sentinel::driver::IOCTL_SENTINEL_GET_INFO: {
            auto* out = (sentinel::driver::VmxInfoRequest*)Irp->AssociatedIrp.SystemBuffer;
            if (!out) { status = STATUS_BUFFER_TOO_SMALL; break; }
            RtlZeroMemory(out, sizeof(*out));
            out->size = sizeof(*out);
            NTSTATUS s = VmxGetInfo(out);
            if (!NT_SUCCESS(s)) { status = s; break; }
            out->build_version = g_BuildVersion;
            bytes = sizeof(*out);
            status = STATUS_SUCCESS;
            break;
        }
        case sentinel::driver::IOCTL_SENTINEL_VMX_START: {
            auto* req = (sentinel::driver::VmxStartRequest*)Irp->AssociatedIrp.SystemBuffer;
            if (!req) { status = STATUS_BUFFER_TOO_SMALL; break; }
            NTSTATUS s = VmxStartOnCurrentCore(req);
            status = s;
            break;
        }
        case sentinel::driver::IOCTL_SENTINEL_HYPERCALL: {
            auto* req = (sentinel::driver::HypercallRequest*)Irp->AssociatedIrp.SystemBuffer;
            if (!req) { status = STATUS_BUFFER_TOO_SMALL; break; }
            NTSTATUS s = VmxHypercallOnCurrentCore(req);
            status = s;
            if (NT_SUCCESS(s)) bytes = sizeof(*req);
            break;
        }
        case sentinel::driver::IOCTL_SENTINEL_EPT_HOOK: {
            auto* req = (sentinel::driver::EptHookRequest*)Irp->AssociatedIrp.SystemBuffer;
            if (!req) { status = STATUS_BUFFER_TOO_SMALL; break; }
            NTSTATUS s = VmxEptHookOnCurrentCore(req);
            status = s;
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
