<div align="center">

# SentinelHv

**Type-1 Hypervisor Engine | Intel VT-x + EPT**

C++20 / x86-64 Assembly | Windows x64

---

[English](#english) | [Русский](#русский)

</div>

---

<a name="english"></a>

## English

### Overview

SentinelHv is a hardware-assisted Type-1 hypervisor engine built from scratch in C++20 and x86-64 assembly. It targets Intel VT-x processors with Extended Page Tables (EPT) support, designed for dynamic analysis of operating system kernels and syscall interception at the processor level.

### Features

- VMX engine with full VMCS lifecycle (VMXON, VMCLEAR, VMPTRLD, VMLAUNCH, VMRESUME, VMXOFF)
- Extended Page Tables: 4-level hierarchy, 2MB large page splitting, execute-only page hooks
- VM-exit dispatcher: CPUID, CR0/3/4 access, RDMSR/WRMSR, VMCALL hypercalls, HLT, INVD, EPT violations
- MSR bitmap: IA32_LSTAR/STAR/FMASK/SYSENTER interception for syscall tracing
- WDM kernel driver skeleton with IOCTL interface
- User-mode CLI for CPUID probing and driver management via SCM
- 67 unit tests (all passing)

### Project Structure

```
sentinel-hv/
├── core/              Types, status codes, CPUID wrapper
├── vmx/               VMCS fields, VMCS operations, VT-x asm intrinsics
├── ept/               EPT page tables, large page split, page hooking
├── vmexit/            VM-exit handlers (CPUID, CR, MSR, VMCALL, HLT, EPT)
├── syscall/           MSR bitmap, LSTAR interception, syscall dispatch
├── driver/            WDM driver (DriverEntry, IOCTL, per-core VMX state)
├── service/           User-mode driver loader (SCM)
├── cli/               CLI tool (info, install)
├── tests/             Self-test suite
├── Makefile           MinGW-w64 build
├── CMakeLists.txt     CMake alternative
└── README.md
```

### Build

Requirements: MinGW-w64 g++ (x86-64), Windows 10/11

```bash
git clone git@github.com:usofisto/HYpervisor-.git
cd HYpervisor-
mingw32-make
```

Output:
- `build/bin/sentinel-cli.exe` (555 KB)
- `build/bin/sentinel-test.exe` (298 KB)

### Test

```bash
mingw32-make test
```

```
SentinelHv self-test suite
== test_cpu_identity ==
  intel cpu     : yes
  vmx supported : yes
  ept supported : yes
== test_vmcs_field_encoding ==
== test_control_encoding ==
== test_exit_reasons ==
== test_msr_bitmap ==
== test_ept_split ==
== test_syscall_dispatch ==
== test_vmexit_cpuid ==

Result: 67 / 67 passed, 0 failed
```

### CLI

```bash
sentinel-cli info
```

```
CPU       : Intel
VMX       : supported
EPT       : supported
UGuest    : yes
Region    : 4096 bytes
Revision  : 0x00000001
EPT caps  : 0x0000000000064141
```

### How It Works

**VMX lifecycle:** CPUID probe -> CR4.VMXE -> VMXON -> VMCLEAR/VMPTRLD -> VMWRITE guest/host state -> VMLAUNCH -> VM-exit loop (read reason, dispatch, advance RIP, VMRESUME) -> VMXOFF

**EPT hooking:** Split 2MB large page into 512x 4KB pages -> mark target page as execute-only (NX) -> any write triggers EPT violation VM-exit -> unhook restores original permissions

**Syscall interception:** MSR bitmap intercepts IA32_LSTAR writes -> every `syscall` instruction triggers VM-exit -> handler records syscall number (RAX) and arguments (RDI, RSI, RDX, R10, R8, R9)

### VM-Exit Handlers

| Exit | Reason | Handler |
|------|--------|---------|
| 10 | CPUID | Forward to real CPUID, hide VMX leaf |
| 12 | HLT | Advance RIP by 1 |
| 18 | VMCALL | Hypercall dispatch |
| 28 | CR Access | Emulate CR0/CR0/3/CR0 | 31 | RDMSR | Read real MSR or return 0 |
| 32 | WRMSR | Write real MSR or drop |
| 48 | EPT Violation | Stub for page hooks |

### Known Limitations

- Kernel driver (.sys) requires WDK + VS2022 to CR4 access |
| 31 | RDMSR | Read real MSR or return 0 |
| 32 | WRMSR | Write real MSR or drop |
| 48 | EPT Violation | Stub for page hooks |

### Known Limitations

- Kernel driver (.sys) requires WDK + VS2022 to build
- VMX assembly stubs fault in ring 3 (designed for ring 0 driver)
- Single-core only (multi-core needs per-core VMCS + IPI coordination)
- No guest payload (hypervisor engine only)

### References

- Intel SDM Vol 3C, Chapters 23-33 (VMX)
- Intel SDM Vol 3C, Appendix B (VMCS Field Encoding)
- Intel SDM Vol 3, Section 24.6.9 (MSR Bitmaps)
- Intel SDM Vol 3, Section 28.2 (EPT Translation)

### License

Project provided as-is for educational and research purposes.
MIT License (see LICENSE file).

---

<a name="русский"></a>

## Русский

### Обзор

SentinelHv — аппаратный гипервизор первого типа (Type-1), написанный с нуля на C++20 и x86-64 ассемблере. Работает на процессорах Intel с поддержкой VT-x и расширенных таблиц страниц (EPT). Предназначен для динамического анализа ядра ОС и перехвата системных вызовов на уровне процессора.

### Возможности

- VMX-движок с полным жизненным циклом VMCS (VMXON, VMCLEAR, VMPTRLD, VMLAUNCH, VMRESUME, VMXOFF)
- Расширенные таблицы страниц (EPT): 4-уровневая иерархия, разбиение 2МБ страниц, execute-only хуки
- Диспетчер VM-exit: CPUID, доступ к CR0/3/4, RDMSR/WRMSR, VMCALL гипервызовы, HLT, INVD, EPT-нарушения
- MSR-битмап: перехват IA32_LSTAR/STAR/FMASK/SYSENTER для трассировки системных вызовов
- WDM-драйвер ядра с IOCTL-интерфейсом
- CLI-утилита для проверки CPUID и управления драйвером через SCM
- 67 модульных тестов (все проходят)

### Структура проекта

```
sentinel-hv/
├── core/              Типы, коды статусов, обёртка CPUID
├── vmx/               Поля VMCS, операции VMCS, VT-x ассемблерные интринсики
├── ept/               EPT таблицы страниц, разбиение large page, хуки страниц
├── vmexit/            Обработчики VM-exit (CPUID, CR, MSR, VMCALL, HLT, EPT)
├── syscall/           MSR-битмап, перехват LSTAR, диспетчер системных вызовов
├── driver/            WDM-драйвер (DriverEntry, IOCTL, per-core VMX состояние)
├── service/           Загрузчик драйвера из user-mode (SCM)
├── cli/               CLI-утилита (info, install)
├── tests/             Набор тестов
├── Makefile           Сборка MinGW-w64
├── CMakeLists.txt     Альтернатива CMake
└── README.md
```

### Сборка

Требования: MinGW-w64 g++ (x86-64), Windows 10/11

```bash
git clone git@github.com:usofisto/HYpervisor-.git
cd HYpervisor-
mingw32-make
```

Результат:
- `build/bin/sentinel-cli.exe` (555 КБ)
- `build/bin/sentinel-test.exe` (298 КБ)

### Тесты

```bash
mingw32-make test
```

```
SentinelHv self-test suite
== test_cpu_identity ==
  intel cpu     : yes
  vmx supported : yes
  ept supported : yes
== test_vmcs_field_encoding ==
== test_control_encoding ==
== test_exit_reasons ==
== test_msr_bitmap ==
== test_ept_split ==
== test_syscall_dispatch ==
== test_vmexit_cpuid ==

Result: 67 / 67 passed, 0 failed
```

### CLI

```bash
sentinel-cli info
```

```
CPU       : Intel
VMX       : supported
EPT       : supported
UGuest    : yes
Region    : 4096 bytes
Revision  : 0x00000001
EPT caps  : 0x0000000000064141
```

### Принцип работы

**Жизненный цикл VMX:** Проверка CPUID -> CR4.VMXE -> VMXON -> VMCLEAR/VMPTRLD -> VMWRITE состояния guest/host -> VMLAUNCH -> цикл VM-exit (чтение причины, обработка, продвижение RIP, VMRESUME) -> VMXOFF

**Хуки EPT:** Разбиение 2МБ large page на  large pages -> пометить целевую страницу как execute-only (NX) -> любая запись вызывает VM-exit EPT violation -> unhook восстанавливает оригинальные права

**Перехват системных вызовов:** MSR-битмап перехватывает запись в IA32_LSTAR -> каждая инструкция `syscall` вызывает VM-exit -> обработчик записывает номер вызова (RAX) и аргументы (RDI, RSI, RDX, R10, R8, R9)

### Обработчики VM-Exit

| Выход | Причина | Обработчик |
|-------|---------|------------|
| 10 | CPUID | Проброс к реальному CPUID, скрытие VMX leaf |
| 12 | HLT | Продвижение RIP на 1 |
| 18 | VMCALL | Диспетчер гипервызовов |
| 28 | CR Access | Эмуляция чтения/записи CR0/3/4 |
| 31 | RDMSR | Чтение реального MSR или возврат 0 |
| 32 | WRMSR | Запись реального MSR или сброс |
| 48 | EPT Violation | Заглушка для хуков страниц |

### Известные ограничения

- Сборка ядерного драйвера (.sys) требует WDK + VS2022
- Ассемблерные VT-x стабы падают в ring 3 (предназначены для ring 0 драйвера)
- Только одно ядро (мультиядерность требует per-core VMCS + IPI координацию)
- Нет гипервизируемого гостя (только движок гипервизора)

### Ссылки

- Intel SDM Vol 3C, Главы 23-33 (VMX)
- Intel SDM Vol 3C, Приложение B (Кодировка полей VMCS)
- Intel SDM Vol 3, Раздел 24.6.9 (MSR-битмапы)
- Intel SDM Vol 3, Раздел 28.2 (EPT трансляция)

### Лицензия

Проект предоставлен как есть, в образовательных и исследовательских целях.