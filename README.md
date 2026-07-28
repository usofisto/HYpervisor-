<div align="center">
  <h1>SentinelHv</h1>
  <p><b>A Research-Grade Type-1 Hypervisor for Windows x64</b></p>
  
  [![Build Status](https://github.com/usofisto/sentinel-hv/actions/workflows/build.yml/badge.svg)](https://github.com/usofisto/sentinel-hv/actions)
  [![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
  [![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-lightgrey.svg)]()
  [![Language](https://img.shields.io/badge/language-C%2B%2B20-blue.svg)]()
  [![Architecture](https://img.shields.io/badge/architecture-x86__64-orange.svg)]()
  [![PRs Welcome](https://img.shields.io/badge/PRs-welcome-brightgreen.svg)]()

  <br>
  [English](#english) | [Русский](#русский)
</div>

---

<a name="english"></a>
## English

### Overview

**SentinelHv** is a lightweight, bare-metal hypervisor (Type-1) that I built from scratch for Windows 10/11 x64 systems. It leverages Intel VT-x and Extended Page Tables (EPT) to virtualize the currently running operating system on-the-fly. This allows for advanced introspection and analysis capabilities without needing to modify the host OS kernel.

I started this project as a personal challenge and a portfolio piece to deepen my understanding of modern C++ kernel development, CPU architecture, and low-level system programming.

### Features

- **On-the-fly Virtualization (Blue Pill)**: Transparently elevates the running Windows OS into a virtual machine without rebooting.
- **Extended Page Tables (EPT)**: Full 1:1 identity map with support for up to 64 concurrent physical page hooks (execute-only/NX). Dynamically splits 2MB pages into 4KB pages when a hook is applied.
- **System Call Tracing**: Intercepts Windows NT system calls via `IA32_LSTAR` MSR hooking. Includes a fast-lookup table for 500+ Win10/11 system calls and a customizable tracing policy.
- **Event Ring-Buffer**: A lock-free, high-performance event log that safely streams hypervisor events from kernel mode to user space.
- **Interactive CLI Dashboard**: Real-time live streaming of intercepted events with ANSI coloring directly in the terminal (`monitor` command).

### Project Structure

```
sentinel-hv/
├── core/              Types, status codes, CPUID wrapper
├── vmx/               VMCS fields, VMCS operations, VT-x asm intrinsics
├── ept/               EPT page tables, large page split, page hooking
├── vmexit/            VM-exit handlers (CPUID, CR, MSR, VMCALL, HLT, EPT)
├── syscall/           MSR bitmap, LSTAR interception, syscall dispatch
├── driver/            WDM driver (DriverEntry, IOCTL, event log, per-core state)
├── service/           User-mode driver loader (SCM)
├── cli/               CLI tool (info, install, monitor, hook)
├── tests/             Self-test suite (69 tests)
├── Makefile           MinGW-w64 build
└── README.md
```

### Build

Requirements: MinGW-w64 g++ (x86-64), Windows 10/11

```bash
git clone git@github.com:usofisto/sentinel-hv.git
cd sentinel-hv
mingw32-make
```

### Usage

Use the provided CLI tool to interact with the hypervisor:

```bash
# 1. Check CPU capabilities
sentinel-cli.exe info

# 2. Load the driver and virtualize the system
sentinel-cli.exe install .\SentinelHv.sys

# 3. Start the live event monitor (syscalls & EPT violations)
sentinel-cli.exe monitor

# 4. Install an EPT execute-only hook on a specific Guest Physical Address
sentinel-cli.exe hook 0x1A2B3C000
```

### Disclaimer

This project is intended for **educational and research purposes only**. Running a custom hypervisor can lead to system instability, bug checks (BSODs), or data loss. Do not run this on a production machine.

---

<a name="русский"></a>
## Русский

### Обзор

**SentinelHv** — это легковесный аппаратный гипервизор первого типа (Type-1), который я написал с нуля для систем Windows 10/11 x64. Он работает на базе технологий Intel VT-x и расширенных таблиц страниц (EPT) и способен виртуализировать уже запущенную операционную систему "на лету". Это дает огромные возможности для интроспекции и анализа без необходимости модифицировать ядро хостовой ОС.

Я начал этот проект как личный вызов и часть своего портфолио, чтобы углубить свои знания в разработке драйверов на современном C++, архитектуре процессоров и низкоуровневом системном программировании.

### Возможности

- **Виртуализация на лету (Blue Pill)**: Прозрачно превращает текущую ОС в виртуальную машину без перезагрузки системы.
- **Расширенные таблицы страниц (EPT)**: Честный Identity Map 1:1 с поддержкой до 64 одновременных хуков на физические страницы (execute-only/NX). При установке хука 2МБ страницы динамически разбиваются на 4КБ.
- **Трассировка системных вызовов**: Перехват Windows NT syscalls через хук MSR-регистра `IA32_LSTAR`. Встроена таблица на 500+ системных вызовов для быстрого определения имени по номеру, а также настраиваемые политики логирования.
- **Ring-Buffer событий**: Высокопроизводительный lock-free кольцевой буфер, который безопасно передает события (syscalls, EPT violations) из гипервизора в user-mode программу.
- **CLI Dashboard**: Консольная утилита с командой `monitor` для отрисовки живого лога перехваченных событий с красивой ANSI-раскраской прямо в терминале.

### Структура проекта

```
sentinel-hv/
├── core/              Типы, коды статусов, обёртка CPUID
├── vmx/               Поля VMCS, операции VMCS, VT-x ассемблерные интринсики
├── ept/               EPT таблицы страниц, разбиение large page, хуки страниц
├── vmexit/            Обработчики VM-exit (CPUID, CR, MSR, VMCALL, HLT, EPT)
├── syscall/           MSR-битмап, перехват LSTAR, диспетчер системных вызовов
├── driver/            WDM-драйвер (DriverEntry, IOCTL, event log, per-core VMX состояние)
├── service/           Загрузчик драйвера из user-mode (SCM)
├── cli/               CLI-утилита (info, install, monitor, hook)
├── tests/             Набор тестов (69 проверок)
├── Makefile           Сборка через MinGW-w64
└── README.md
```

### Сборка

Требования: MinGW-w64 g++ (x86-64), Windows 10/11

```bash
git clone git@github.com:usofisto/sentinel-hv.git
cd sentinel-hv
mingw32-make
```

### Использование

Используйте CLI утилиту для взаимодействия с гипервизором:

```bash
# 1. Проверить поддержку виртуализации процессором
sentinel-cli.exe info

# 2. Загрузить драйвер и виртуализировать ОС
sentinel-cli.exe install .\SentinelHv.sys

# 3. Запустить монитор событий (системные вызовы и EPT нарушения)
sentinel-cli.exe monitor

# 4. Установить EPT хук (execute-only) на физический адрес
sentinel-cli.exe hook 0x1A2B3C000
```

### Предупреждение

Проект предоставляется исключительно в **образовательных и исследовательских целях**. Использование кастомного гипервизора может привести к нестабильности системы, BSOD или потере данных. Не запускайте этот драйвер на вашей основной рабочей машине.