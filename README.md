<div align="center">
  <h1>SentinelHv</h1>
  <p><b>A Research-Grade Type-1 Hypervisor for Windows x64</b></p>
  
  [![Build Status](https://github.com/usofisto/sentinel-hv/actions/workflows/build.yml/badge.svg)](https://github.com/usofisto/sentinel-hv/actions)
  [![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
  [![Platform](https://img.shields.io/badge/platform-Windows%20x64-lightgrey.svg)]()
</div>

---

**SentinelHv** is a lightweight, bare-metal hypervisor (Type-1) that I built from scratch for Windows 10/11 x64 systems. It leverages Intel VT-x and Extended Page Tables (EPT) to virtualize the currently running operating system on-the-fly. This allows for advanced introspection and analysis capabilities without needing to modify the host OS kernel.

I started this project as a personal challenge and a portfolio piece to deepen my understanding of modern C++ kernel development, CPU architecture, and low-level system programming.

## ✨ Features

- **On-the-fly Virtualization**: Transparently elevates the running Windows OS into a virtual machine without rebooting.
- **Extended Page Tables (EPT)**: Implements a full 1:1 identity map with support for up to 64 concurrent physical page hooks (execute-only/NX).
- **System Call Tracing**: Intercepts Windows NT system calls via `IA32_LSTAR` MSR hooking. Includes a built-in fast-lookup table for 500+ Win10/11 system calls.
- **Event Ring-Buffer**: A lock-free, high-performance event log that safely streams hypervisor events (syscalls, EPT violations, VM exits) from kernel mode to user space.
- **Interactive CLI Dashboard**: Real-time live streaming of intercepted events with ANSI coloring, directly in the terminal.
- **Modern C++**: Written in clean, modern C++ (C++17/20) utilizing strict aliasing, type safety, and constexpr where applicable.

## 🛠️ Architecture

See the [Architecture Documentation](docs/architecture.md) for a deep dive into:
- The VMX Lifecycle (VMXON, VMCS configuration, VM-Exit handling)
- The EPT Multi-Hook Implementation
- The Lock-Free Event Ring-Buffer
- Syscall Interception via MSRs

## 🚀 Getting Started

### Prerequisites
- **OS**: Windows 10 or 11 (x64)
- **CPU**: Intel processor with VT-x and EPT support
- **Compiler**: MinGW-w64 (GCC 11+) or MSVC (WDK installed)
- Windows Test Mode must be enabled to load the unsigned driver (`bcdedit /set testsigning on`).

### Building

The project uses a standard Makefile system. 

```cmd
# Build the kernel driver and user-mode CLI
mingw32-make

# Run the in-process unit test suite
mingw32-make test
```

### Usage

Use the provided CLI tool to interact with the hypervisor:

```cmd
# 1. Check CPU capabilities
sentinel-cli.exe info

# 2. Load the driver and virtualize the system
sentinel-cli.exe install .\SentinelHv.sys

# 3. Start the live event monitor (syscalls & EPT violations)
sentinel-cli.exe monitor

# 4. Install an EPT execute-only hook on a specific Guest Physical Address
sentinel-cli.exe hook 0x1A2B3C000
```

## ⚠️ Disclaimer

This project is intended for **educational and research purposes only**. Running a custom hypervisor can lead to system instability, bug checks (BSODs), or data loss. Do not run this on a production machine. Always use a Virtual Machine (e.g., VMware with nested virtualization enabled) for testing.

## 📄 License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.