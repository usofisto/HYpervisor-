# SentinelHv Architecture

SentinelHv is a Type-1 (bare-metal) hypervisor designed to virtualize an already running Windows OS on-the-fly. It leverages Intel VT-x technologies to establish a VMM (Virtual Machine Monitor) below the OS ring-0.

```mermaid
graph TD
    A[Hardware CPU] -->|Root Mode| B(SentinelHv VMM)
    B -->|Non-Root Mode| C[Windows Kernel]
    C --> D[User Applications]
```

## 1. On-The-Fly Virtualization

Instead of booting the hypervisor first and then loading the OS, SentinelHv uses a technique known as "Blue Pilling" (or late launch).

1. **Driver Entry**: The OS loads SentinelHv.sys.
2. **DPC Broadcast**: The driver uses `KeGenericCallDpc` to interrupt all CPU cores simultaneously at `HIGH_LEVEL`.
3. **VMXON**: Each core executes `VMXON` to enter VMX Root operation.
4. **VMCS Setup**: A Virtual Machine Control Structure (VMCS) is populated with the exact live state of the core (CR0, CR3, CR4, Segment Registers, MSRs).
5. **VMLAUNCH**: The core executes `VMLAUNCH`, seamlessly transitioning the current execution context into VMX Non-Root operation. The OS resumes execution exactly where it was interrupted, unaware it is now a guest.

## 2. EPT Multi-Hook System

SentinelHv implements Extended Page Tables (EPT) to maintain control over physical memory access. 
By default, an identity map (1:1 mapping) of the first 4GB is built using 2MB large pages for efficiency.

When a memory hook is requested:
1. The 2MB page containing the target physical address is dynamically split into 512 `4KB` pages.
2. The specific `4KB` PTE is located.
3. The original PTE is saved in the `EptHook` table (supporting up to 64 concurrent hooks).
4. The permissions of the PTE are modified (e.g., clearing Read/Write, setting Execute-Only).
5. Any read or write to that page by the guest OS triggers an **EPT Violation VM-Exit**.

## 3. Syscall Interception

Windows x64 uses the `syscall` instruction to transition from user mode to kernel mode. The CPU determines the destination RIP by reading the `IA32_LSTAR` Model-Specific Register (MSR).

1. **MSR Bitmap**: SentinelHv configures the VMCS MSR Bitmap to intercept writes to `IA32_LSTAR`.
2. **Syscall VM-Exit**: If PatchGuard (or any rootkit) attempts to modify `IA32_LSTAR`, a VM-Exit occurs.
3. **Tracing**: By deliberately hooking `IA32_LSTAR` via EPT or tracking entries, we can inspect `RCX`, `RDX`, `R8`, `R9` arguments. 
4. **Fast Lookup**: A built-in flat array maps syscall numbers (0 to 512) directly to their Windows NT internal names (e.g., `NtCreateFile`, `NtAllocateVirtualMemory`).

## 4. Lock-Free Event Ring Buffer

To stream hypervisor events (like intercepted syscalls or EPT violations) from the hypervisor (which runs in an extremely restricted context) to a user-mode application, a high-performance ring buffer is used.

- **Storage**: A fixed-size array (`4096` slots) allocated in Non-Paged Pool.
- **Producer (Kernel)**: Uses `InterlockedIncrement64` on the `head` pointer. This allows multiple cores to push events concurrently without spinlocks (which are illegal during a VM-Exit).
- **Consumer (User Mode)**: An IOCTL (`IOCTL_SENTINEL_READ_EVENTS`) drains events from the `tail` pointer up to the current `head`, minimizing context switches.
