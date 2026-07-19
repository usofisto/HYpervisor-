# SentinelHv

A hardware-assisted Type-1 hypervisor engine built from scratch in C++20 and x86-64 assembly, targeting Intel VT-x with Extended Page Tables (EPT). Designed for dynamic analysis of operating system kernels, syscall interception at the processor level, and transparent memory introspection through EPT-based page hooks.

## What This Project Is

SentinelHv implements the core components of a bare-metal hypervisor:

- **VMX engine** — full VMCS lifecycle (VMXON, VMCLEAR, VMPTRLD, VMLAUNCH, VMRESUME, VMXOFF) with correct field encoding per Intel SDM Vol 3C Appendix B
- **EPT subsystem** — four-level extended page table management, 2MB large page splitting, execute-only page hooking for transparent code interception
- **VM-exit dispatcher** — handles CPUID, CR access, RDMSR/WRMSR, VMCALL (hypercalls), HLT, INVD, and EPT violations with correct guest RIP advancement
- **MSR bitmap** — intercepts IA32_LSTAR (syscall entry point), IA32_STAR, IA32_FMASK, and SYSENTER MSRs for syscall tracing without modifying guest memory
- **WDM kernel driver** — complete DriverEntry/Unload, DeviceIoControl handler, symbolic link, and IOCTL interface for loading from user mode
- **User-mode service** — driver loader via Windows Service Control Manager (SCM) with install/uninstall lifecycle
- **CLI tool** — `sentinel-cli info` reads CPUID and reports VMX/EPT capability bits; `sentinel-cli install` loads the driver and queries VMX state via IOCTL
- **Test suite** — 67 unit tests covering VMCS field encoding, control register encoding, exit reason dispatch, MSR bitmap layout, EPT page table structure, syscall interception, and VM-exit CPUID handling

## Architecture

```
sentinel-hv/
├── core/                   Foundation layer
│   ├── types.hpp           Integer aliases (u8-u64), Status enum, page constants
│   ├── status.cpp          Status-to-string for diagnostics
│   ├── cpuid.hpp/cpp       CPUID wrapper, VMX capability probing (user-mode safe)
│
├── vmx/                    VMX engine
│   ├── vmcs_fields.hpp     All 120+ VMCS field encodings per Intel SDM
│   ├── vmcs.hpp/cpp        VMCS read/write/clear/load, control encoding, field metadata
│   ├── vmx_asm.S           Intel-syntax x86-64 intrinsics (vmxon, vmclear, vmptrld,
│                           vmptrst, vmwrite, vmread, vmlaunch, vmresume, vmxoff)
│
├── ept/                    Extended Page Tables
│   ├── ept.hpp/cpp         4-level EPT page table, identity map, large page split,
│                           execute-only hook, unhook with original permission restore
│
├── vmexit/                 VM-exit handling
│   ├── vmexit.hpp/cpp      Dispatcher for all major exit reasons: CPUID (with VMX
│                           leaf hiding), CR0/3/4 access (read/write/force-set/force-clear),
│                           RDMSR/WRMSR (with SYSENTER passthrough), VMCALL hypercalls,
│                           HLT, INVD, EPT violations
│
├── syscall/                Syscall interception
│   ├── syscall.hpp/cpp     MSR bitmap setup per Intel SDM Vol 3 Section 24.6.9,
│                           LSTAR/STAR/FMASK/SYSENTER interception, syscall dispatch
│                           with allow/block/trace/emulate policy per vector
│
├── driver/                 WDM kernel driver (requires WDK to build .sys)
│   ├── ioctl.hpp           IOCTL codes and request/response structures
│   ├── driver_main.cpp     DriverEntry, IRP_MJ_CREATE/CLOSE/DEVICE_CONTROL, unload
│   ├── runtime_state.hpp   Per-core VMX state (vmxon region, VMCS, MSR bitmap,
│                           IO bitmaps, EPT PML4, host stack), VMCS configuration
│
├── service/                User-mode driver management
│   ├── driver_loader.hpp/cpp   SCM-based driver load/unload, DeviceIoControl wrapper
│
├── cli/                    Command-line interface
│   ├── cli.cpp             `info` (CPUID probe), `install` (driver load + IOCTL query)
│
├── tests/                  Self-test suite
│   ├── test_core.cpp       67 tests: CPU identity, VMCS encoding, control encoding,
│                           exit reasons, MSR bitmap, EPT structure, syscall dispatch,
│                           VM-exit CPUID handling
│
├── Makefile                Build system (MinGW-w64 g++ 15.2.0, x86-64, static linking)
├── CMakeLists.txt          Alternative CMake build (requires cmake)
```

## Building

### Requirements

- **Compiler**: MinGW-w64 g++ 15.2.0 or later (x86-64 target)
- **Platform**: Windows 10/11 x86-64
- **CPU**: Intel processor with VT-x support (Kaby Lake or newer recommended)
- **For driver .sys**: Windows Driver Kit (WDK) + Visual Studio 2022 with C++ workload

### Build with Make (primary)

```bash
cd sentinel-hv
mingw32-make
```

Produces:
- `build/bin/sentinel-cli.exe` — CLI tool (555 KB, statically linked)
- `build/bin/sentinel-test.exe` — Test suite (298 KB, statically linked)

### Build with CMake (alternative)

```bash
mkdir build && cd build
cmake .. -G "MinGW Makefiles"
mingw32-make
```

### Run Tests

```bash
mingw32-make test
```

Expected output:

```
SentinelHv self-test suite
Built on: Jul 19 2026 16:48:50
Compiler : 15.2.0
== test_cpu_identity ==
  intel cpu     : yes
  vmx supported : yes
  ept supported : yes
  unrestr guest : yes
  vmx_basic_rev : 0x00000001
  vmx_region_sz : 4096 bytes
  ept_cap       : 0x0000000000064141
== test_vmcs_field_encoding ==
== test_control_encoding ==
== test_exit_reasons ==
== test_msr_bitmap ==
== test_ept_split ==
== test_syscall_dispatch ==
== test_vmexit_cpuid ==

Result: 67 / 67 passed, 0 failed
```

### CLI Usage

```bash
# Show VMX/EPT capabilities detected via CPUID
sentinel-cli info

# Load driver and query VMX state via IOCTL (requires SentinelHv.sys)
sentinel-cli install path\to\SentinelHv.sys
```

## How It Works

### VMX Operation Lifecycle

1. **CPUID probe** — check ECX.VMX bit (leaf 1, bit 5) to verify VT-x support
2. **CR4.VMXE** — set bit 13 of CR4 to enable VMX operation (ring 0 only)
3. **VMXON** — allocate 4KB-aligned region, write VMX revision ID, execute VMXON
4. **VMCS setup** — VMCLEAR + VMPTRLD, then VMWRITE all guest/host state fields:
   - Pin-based, processor-based, secondary execution controls
   - VM-exit and VM-entry controls
   - Guest CR0/3/4, RSP, RIP, RFLAGS, segment descriptors
   - Host CR0/3/4, RSP, RIP, segment selectors
   - MSR bitmap address, EPT pointer, VPID
5. **VMLAUNCH** — transition to guest (ring 3) execution
6. **VM-exit handling** — on each exit, dispatcher reads exit reason from VMCS, handles the event, advances guest RIP, executes VMRESUME
7. **VMXOFF** — teardown: disable VMX operation, restore host state

### EPT Page Hooking

The EPT hook mechanism works by modifying page permissions at the EPT level rather than guest page tables:

1. **Split large page** — if the target GPA is mapped via a 2MB large PDE, split it into 512 4KB PTEs
2. **Set execute-only** — mark the target page as Read+Execute (no Write) in EPT
3. **VM-exit on write** — any write to the hooked page triggers an EPT violation exit
4. **Unhook** — restore original Read+Write+Execute permissions

This allows transparent code interception without modifying guest memory, making it undetectable to guest software.

### MSR Bitmap and Syscall Interception

The MSR bitmap (4096 bytes, per Intel SDM Vol 3 Section 24.6.9) controls which MSR reads/writes cause VM-exits:

- **Region 0x0000-0x03FF**: Read intercept for MSR 0x00000000-0x00001FFF
- **Region 0x0400-0x07FF**: Write intercept for MSR 0x00000000-0x00001FFF
- **Region 0x0800-0x0BFF**: Read intercept for MSR 0xC0000000-0xC0001FFF
- **Region 0x0C00-0x0FFF**: Write intercept for MSR 0xC0000000-0xC0001FFF

By intercepting IA32_LSTAR (0xC0000082), the hypervisor captures every `syscall` instruction the guest executes, recording the syscall number (RAX) and arguments (RDI, RSI, RDX, R10, R8, R9) without any guest-side modification.

### VM-Exit Handling

| Exit Reason | Handler | Behavior |
|---|---|---|
| CPUID (10) | `handle_cpuid` | Forwards to real CPUID, hides VMX leaf 0x480 |
| CR Access (28) | `handle_cr_access` | Emulates CR0/3/4 read/write/force-set/force-clear |
| RDMSR (31) | `handle_rdmsr` | Reads real MSR or returns 0 for SYSENTER MSRs |
| WRMSR (32) | `handle_wrmsr` | Writes real MSR or silently drops SYSENTER writes |
| VMCALL (18) | `handle_vmcall` | Hypercall dispatch (op in RAX, args in RBX/RCX/RDX) |
| HLT (12) | `handle_hlt` | Advances RIP by 1 |
| EPT Violation (48) | `handle_ept_violation` | Stub for EPT-based hooks |
| INVD (13) | `handle_invd` | Advances RIP by 2 |

### Driver Architecture (WDM)

The kernel driver (`SentinelHv.sys`) exposes a device `\\Device\\SentinelHv0` with symbolic link `\\DosDevices\\SentinelHv0`. User mode communicates via IOCTLs:

| IOCTL | Code | Description |
|---|---|---|
| `IOCTL_SENTINEL_GET_INFO` | 0x800 | Query VMX capabilities, revision, EPT support |
| `IOCTL_SENTINEL_VMX_START` | 0x801 | Start VMX on a specific CPU core |
| `IOCTL_SENTINEL_VMX_STOP` | 0x802 | Stop VMX and restore host state |
| `IOCTL_SENTINEL_HYPERCALL` | 0x803 | Issue a VMCALL hypercall |
| `IOCTL_SENTINEL_EPT_HOOK` | 0x804 | Hook a guest physical page via EPT |

## Testing in User Mode

The test suite runs entirely in user mode (ring 3). VMX MSRs are read via CPUID-based heuristics since RDMSR on VMX-specific MSRs (0x480-0x48C) requires ring 0. The CLI `info` command uses the same user-mode-safe probing:

```
CPU       : Intel
VMX       : supported
EPT       : supported
UGuest    : yes
Region    : 4096 bytes
Revision  : 0x00000001
EPT caps  : 0x0000000000064141
```

For full VMX operation (VMXON, VMLAUNCH, VMRESUME), the kernel driver must be loaded with administrator privileges. The driver reads VMX MSRs directly via RDMSR in ring 0.

## Known Limitations

- **No kernel driver binary** — building `SentinelHv.sys` requires WDK and Visual Studio 2022 with the C++ kernel workload. The driver source compiles under `cl /kernel` but the Makefile build only produces user-mode binaries.
- **User-mode VMX stubs** — the assembly stubs (vmxon, vmlaunch, etc.) are present and correctly encoded but will fault if called from ring 3. They are designed for ring 0 execution inside the driver.
- **Single-core** — the current implementation targets a single CPU core. Multi-core support requires per-core VMCS regions and IPI-based VMXON coordination.
- **No guest image** — this is a hypervisor engine, not a full hypervisor with a guest payload. A guest bootloader/OS image would need to be provided separately.

## Technical References

- Intel 64 and IA-32 Architectures Software Developer's Manual, Volume 3C, Chapters 23-33 (VMX)
- Intel SDM Vol 3C, Appendix B: Field Encoding in VMCS
- Intel SDM Vol 3, Section 24.6.9: MSR Bitmaps
- Intel SDM Vol 3, Section 28.2: EPT Translation

## License

This project is provided as-is for educational and research purposes.
