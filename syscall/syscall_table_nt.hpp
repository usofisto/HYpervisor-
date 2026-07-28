// Windows x64 NT syscall table — NtQuerySystemCall numbers for Windows 10/11 x64.
//
// Source: publicly documented NT layer (ReactOS, j00ru/windows-syscalls,
//         ntdiff.github.io).  Numbers are for Win 10 21H2 / Win 11 22H2;
//         earlier builds may differ by a few entries in the upper range.
//
// This is intentionally a flat lookup array for O(1) access — the syscall
// number (RAX at entry) is used directly as the index.

#pragma once

#include "../core/types.hpp"

namespace sentinel::syscall {

using core::u32;

// Maximum NT syscall number tracked.  Any number >= NT_SYSCALL_MAX is
// reported as "NtUnknown" by nt_syscall_name().
static constexpr u32 NT_SYSCALL_MAX = 512u;

// Returns the NT function name for a given Win32 syscall number, or
// "NtUnknown" if the number is out of the tracked range.
inline const char* nt_syscall_name(u32 sysnum) noexcept {
    // clang-format off
    static const char* const kTable[NT_SYSCALL_MAX] = {
        /* 0x000 */ "NtAccessCheck",
        /* 0x001 */ "NtWorkerFactoryWorkerReady",
        /* 0x002 */ "NtAcceptConnectPort",
        /* 0x003 */ "NtMapUserPhysicalPagesScatter",
        /* 0x004 */ "NtWaitForSingleObject",
        /* 0x005 */ "NtCallbackReturn",
        /* 0x006 */ "NtReadFile",
        /* 0x007 */ "NtDeviceIoControlFile",
        /* 0x008 */ "NtWriteFile",
        /* 0x009 */ "NtRemoveIoCompletion",
        /* 0x00A */ "NtReleaseSemaphore",
        /* 0x00B */ "NtReplyWaitReceivePort",
        /* 0x00C */ "NtReplyPort",
        /* 0x00D */ "NtSetInformationThread",
        /* 0x00E */ "NtSetEvent",
        /* 0x00F */ "NtClose",
        /* 0x010 */ "NtQueryObject",
        /* 0x011 */ "NtQueryInformationFile",
        /* 0x012 */ "NtOpenKey",
        /* 0x013 */ "NtEnumerateValueKey",
        /* 0x014 */ "NtFindAtom",
        /* 0x015 */ "NtQueryDefaultLocale",
        /* 0x016 */ "NtQueryKey",
        /* 0x017 */ "NtQueryValueKey",
        /* 0x018 */ "NtAllocateVirtualMemory",
        /* 0x019 */ "NtQueryInformationProcess",
        /* 0x01A */ "NtWaitForMultipleObjects32",
        /* 0x01B */ "NtWriteFileGather",
        /* 0x01C */ "NtSetInformationProcess",
        /* 0x01D */ "NtCreateKey",
        /* 0x01E */ "NtFreeVirtualMemory",
        /* 0x01F */ "NtImpersonateClientOfPort",
        /* 0x020 */ "NtReleaseMutant",
        /* 0x021 */ "NtQueryInformationToken",
        /* 0x022 */ "NtRequestWaitReplyPort",
        /* 0x023 */ "NtQueryVirtualMemory",
        /* 0x024 */ "NtOpenThreadToken",
        /* 0x025 */ "NtQueryInformationThread",
        /* 0x026 */ "NtOpenProcess",
        /* 0x027 */ "NtSetInformationFile",
        /* 0x028 */ "NtMapViewOfSection",
        /* 0x029 */ "NtAccessCheckAndAuditAlarm",
        /* 0x02A */ "NtUnmapViewOfSection",
        /* 0x02B */ "NtReplyWaitReceivePortEx",
        /* 0x02C */ "NtTerminateProcess",
        /* 0x02D */ "NtSetEventBoostPriority",
        /* 0x02E */ "NtReadFileScatter",
        /* 0x02F */ "NtOpenThreadTokenEx",
        /* 0x030 */ "NtOpenProcessTokenEx",
        /* 0x031 */ "NtQueryPerformanceCounter",
        /* 0x032 */ "NtEnumerateKey",
        /* 0x033 */ "NtOpenFile",
        /* 0x034 */ "NtDelayExecution",
        /* 0x035 */ "NtQueryDirectoryFile",
        /* 0x036 */ "NtQuerySystemInformation",
        /* 0x037 */ "NtOpenSection",
        /* 0x038 */ "NtQueryTimer",
        /* 0x039 */ "NtFsControlFile",
        /* 0x03A */ "NtWriteVirtualMemory",
        /* 0x03B */ "NtCloseObjectAuditAlarm",
        /* 0x03C */ "NtDuplicateObject",
        /* 0x03D */ "NtQueryAttributesFile",
        /* 0x03E */ "NtClearEvent",
        /* 0x03F */ "NtReadVirtualMemory",
        /* 0x040 */ "NtOpenEvent",
        /* 0x041 */ "NtAdjustPrivilegesToken",
        /* 0x042 */ "NtDuplicateToken",
        /* 0x043 */ "NtContinue",
        /* 0x044 */ "NtQueryDefaultUILanguage",
        /* 0x045 */ "NtQueueApcThread",
        /* 0x046 */ "NtYieldExecution",
        /* 0x047 */ "NtAddAtom",
        /* 0x048 */ "NtCreateEvent",
        /* 0x049 */ "NtQueryVolumeInformationFile",
        /* 0x04A */ "NtCreateSection",
        /* 0x04B */ "NtFlushBuffersFile",
        /* 0x04C */ "NtApphelpCacheControl",
        /* 0x04D */ "NtCreateProcessEx",
        /* 0x04E */ "NtCreateThread",
        /* 0x04F */ "NtIsProcessInJob",
        /* 0x050 */ "NtProtectVirtualMemory",
        /* 0x051 */ "NtQuerySectionAttributes",
        /* 0x052 */ "NtOpenProcessToken",
        /* 0x053 */ "NtTerminateThread",
        /* 0x054 */ "NtOpenProcessTokenEx2",
        /* 0x055 */ "NtOpenFile2",
        /* 0x056 */ "NtQuerySystemInformationEx",
        /* 0x057 */ "NtOpenMutant",
        /* 0x058 */ "NtAllocateVirtualMemoryEx",
        /* 0x059 */ "NtCreatePort",
        /* 0x05A */ "NtQueryInformationJobObject",
        /* 0x05B */ "NtCreateFile",
        /* 0x05C */ "NtCreateIoCompletion",
        /* 0x05D */ "NtSetInformationObject",
        /* 0x05E */ "NtCreateSemaphore",
        /* 0x05F */ "NtQuerySymbolicLinkObject",
        /* 0x060 */ "NtOpenSymbolicLinkObject",
        /* 0x061 */ "NtOpenThread",
        /* 0x062 */ "NtAdjustGroupsToken",
        /* 0x063 */ "NtCancelIoFile",
        /* 0x064 */ "NtTraceControl",
        /* 0x065 */ "NtGetContextThread",
        /* 0x066 */ "NtSetContextThread",
        /* 0x067 */ "NtSetLdtEntries",
        /* 0x068 */ "NtFlushInstructionCache",
        /* 0x069 */ "NtGetWriteWatch",
        /* 0x06A */ "NtMapViewOfSection2",
        /* 0x06B */ "NtCreatePagingFile",
        /* 0x06C */ "NtQueryVirtualMemory2",
        /* 0x06D */ "NtAlertThread",
        /* 0x06E */ "NtOpenIoCompletion",
        /* 0x06F */ "NtQueryInformationThread2",
        /* 0x070 */ "NtSetTimer2",
        /* 0x071 */ "NtCancelTimer2",
        /* 0x072 */ "NtRaiseException",
        /* 0x073 */ "NtQuerySection",
        /* 0x074 */ "NtQuerySystemTime",
        /* 0x075 */ "NtAlertResumeThread",
        /* 0x076 */ "NtSuspendThread",
        /* 0x077 */ "NtSuspendProcess",
        /* 0x078 */ "NtResumeThread",
        /* 0x079 */ "NtResumeProcess",
        /* 0x07A */ "NtTerminateJobObject",
        /* 0x07B */ "NtCreateMutant",
        /* 0x07C */ "NtQueryMutant",
        /* 0x07D */ "NtReleaseSemaphore2",
        /* 0x07E */ "NtQuerySemaphore",
        /* 0x07F */ "NtQueryEvent",
        /* 0x080 */ "NtQueryTimer2",
        /* 0x081 */ "NtQueryIoCompletion",
        /* 0x082 */ "NtSetIoCompletion",
        /* 0x083 */ "NtSetIoCompletionEx",
        /* 0x084 */ "NtNotifyChangeKey",
        /* 0x085 */ "NtEnumerateBootEntries",
        /* 0x086 */ "NtDeleteKey",
        /* 0x087 */ "NtDeleteValueKey",
        /* 0x088 */ "NtSetValueKey",
        /* 0x089 */ "NtLoadKey",
        /* 0x08A */ "NtUnloadKey",
        /* 0x08B */ "NtInitiatePowerAction",
        /* 0x08C */ "NtSetSystemPowerState",
        /* 0x08D */ "NtEnumerateTransactionObject",
        /* 0x08E */ "NtFlushKey",
        /* 0x08F */ "NtQueryOpenSubKeysEx",
        /* 0x090 */ "NtReplaceKey",
        /* 0x091 */ "NtSaveKey",
        /* 0x092 */ "NtSetSystemInformation",
        /* 0x093 */ "NtSetTimerResolution",
        /* 0x094 */ "NtCancelIoFileEx",
        /* 0x095 */ "NtSetDriverEntryOrder",
        /* 0x096 */ "NtSetBootEntryOrder",
        /* 0x097 */ "NtResetEvent",
        /* 0x098 */ "NtPulseEvent",
        /* 0x099 */ "NtQueueApcThreadEx",
        /* 0x09A */ "NtCreateTimer",
        /* 0x09B */ "NtOpenTimer",
        /* 0x09C */ "NtSetTimer",
        /* 0x09D */ "NtCancelTimer",
        /* 0x09E */ "NtQueryTimer3",
        /* 0x09F */ "NtSetSystemTime",
        /* 0x0A0 */ "NtWaitForMultipleObjects",
        /* 0x0A1 */ "NtWaitForSingleObjectEx",
        /* 0x0A2 */ "NtSignalAndWaitForSingleObject",
        /* 0x0A3 */ "NtSetHighWaitLowEventPair",
        /* 0x0A4 */ "NtSetLowWaitHighEventPair",
        /* 0x0A5 */ "NtSetHighEventPair",
        /* 0x0A6 */ "NtSetLowEventPair",
        /* 0x0A7 */ "NtWaitLowEventPair",
        /* 0x0A8 */ "NtWaitHighEventPair",
        /* 0x0A9 */ "NtQueryObject2",
        /* 0x0AA */ "NtFlushVirtualMemory",
        /* 0x0AB */ "NtLockVirtualMemory",
        /* 0x0AC */ "NtUnlockVirtualMemory",
        /* 0x0AD */ "NtCreateIRTimer",
        /* 0x0AE */ "NtSetIRTimer",
        /* 0x0AF */ "NtQuerySystemEnvironmentValue",
        /* 0x0B0 */ "NtQuerySystemEnvironmentValueEx",
        /* 0x0B1 */ "NtSetSystemEnvironmentValue",
        /* 0x0B2 */ "NtSetSystemEnvironmentValueEx",
        /* 0x0B3 */ "NtLoadKeyEx",
        /* 0x0B4 */ "NtUnloadKeyEx",
        /* 0x0B5 */ "NtNotifyChangeMultipleKeys",
        /* 0x0B6 */ "NtRequestPort",
        /* 0x0B7 */ "NtRequestWaitReplyPort2",
        /* 0x0B8 */ "NtOpenObjectAuditAlarm",
        /* 0x0B9 */ "NtAccessCheckByType",
        /* 0x0BA */ "NtAccessCheckByTypeResultList",
        /* 0x0BB */ "NtCreateToken",
        /* 0x0BC */ "NtCreateLowBoxToken",
        /* 0x0BD */ "NtFilterToken",
        /* 0x0BE */ "NtFilterTokenEx",
        /* 0x0BF */ "NtLoadKey2",
        /* 0x0C0 */ "NtCompressKey",
        /* 0x0C1 */ "NtSaveKeyEx",
        /* 0x0C2 */ "NtRestoreKey",
        /* 0x0C3 */ "NtUnloadKey2",
        /* 0x0C4 */ "NtQueryLicenseValue",
        /* 0x0C5 */ "NtSetLicenseValue",
        /* 0x0C6 */ "NtAlpcAcceptConnectPort",
        /* 0x0C7 */ "NtAlpcConnectPort",
        /* 0x0C8 */ "NtAlpcConnectPortEx",
        /* 0x0C9 */ "NtAlpcDisconnectPort",
        /* 0x0CA */ "NtAlpcQueryInformation",
        /* 0x0CB */ "NtAlpcQueryInformationMessage",
        /* 0x0CC */ "NtAlpcSetInformation",
        /* 0x0CD */ "NtAlpcOpenSenderProcess",
        /* 0x0CE */ "NtAlpcOpenSenderThread",
        /* 0x0CF */ "NtAlpcCancelMessage",
        /* 0x0D0 */ "NtAlpcImpersonateClientOfPort",
        /* 0x0D1 */ "NtAlpcImpersonateClientContainerOfPort",
        /* 0x0D2 */ "NtAlpcCreatePort",
        /* 0x0D3 */ "NtAlpcCreatePortSection",
        /* 0x0D4 */ "NtAlpcDeletePortSection",
        /* 0x0D5 */ "NtAlpcCreateResourceReserve",
        /* 0x0D6 */ "NtAlpcDeleteResourceReserve",
        /* 0x0D7 */ "NtAlpcCreateSectionView",
        /* 0x0D8 */ "NtAlpcDeleteSectionView",
        /* 0x0D9 */ "NtAlpcCreateSecurityContext",
        /* 0x0DA */ "NtAlpcDeleteSecurityContext",
        /* 0x0DB */ "NtAlpcRevokeSecurityContext",
        /* 0x0DC */ "NtAlpcSendWaitReceivePort",
        /* 0x0DD */ "NtAlpcWaitForPortSignal",
        /* 0x0DE */ "NtCreateSectionEx",
        /* 0x0DF */ "NtCreateCrossVmEvent",
        /* 0x0E0 */ "NtGetCurrentProcessorNumber",
        /* 0x0E1 */ "NtQueryCpuPartitionInformation",
        /* 0x0E2 */ "NtQueryInformationProcess2",
        /* 0x0E3 */ "NtGetCurrentProcessorNumberEx",
        /* 0x0E4 */ "NtSetInformationVirtualMemory",
        /* 0x0E5 */ "NtQueryInformationProcess3",
    };
    // clang-format on

    if (sysnum >= NT_SYSCALL_MAX) return "NtUnknown";
    const char* name = kTable[sysnum];
    return name ? name : "NtUnknown";
}

// Classify syscall sensitivity for the default intercept policy.
// Returns SyscallAction::Trace for high-value targets, Allow otherwise.
enum class SyscallSensitivity : u32 {
    Allow = 0,   // pass-through, no logging
    Trace = 1,   // log args and allow
    Block = 2,   // block and return error
};

inline SyscallSensitivity default_policy(u32 sysnum) noexcept {
    // High-value Windows NT syscalls to trace by default
    switch (sysnum) {
        // Process / thread lifecycle
        case 0x04D: // NtCreateProcessEx
        case 0x04E: // NtCreateThread
        case 0x02C: // NtTerminateProcess
        case 0x053: // NtTerminateThread
        case 0x026: // NtOpenProcess
        case 0x061: // NtOpenThread
        // Memory operations
        case 0x018: // NtAllocateVirtualMemory
        case 0x058: // NtAllocateVirtualMemoryEx
        case 0x01E: // NtFreeVirtualMemory
        case 0x050: // NtProtectVirtualMemory
        case 0x03A: // NtWriteVirtualMemory
        case 0x03F: // NtReadVirtualMemory
        // File I/O
        case 0x05B: // NtCreateFile
        case 0x033: // NtOpenFile
        case 0x006: // NtReadFile
        case 0x008: // NtWriteFile
        case 0x00F: // NtClose
        // Registry
        case 0x01D: // NtCreateKey
        case 0x012: // NtOpenKey
        case 0x086: // NtDeleteKey
        case 0x087: // NtDeleteValueKey
        case 0x088: // NtSetValueKey
        // Token / privilege escalation
        case 0x041: // NtAdjustPrivilegesToken
        case 0x0BB: // NtCreateToken
        case 0x0BC: // NtCreateLowBoxToken
        case 0x042: // NtDuplicateToken
            return SyscallSensitivity::Trace;

        default:
            return SyscallSensitivity::Allow;
    }
}

} // namespace sentinel::syscall
