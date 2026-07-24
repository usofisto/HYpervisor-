# SentinelHv
**Type-1 Hypervisor Engine | Intel VT-x + EPT**
C++20 / x86-64 Assembly | Windows x64

---

## Описание

SentinelHv — это аппаратно-ассистированный гипервизор типа 1, разработанный с нуля на C++20 и x86-64 ассемблере. Он ориентирован на процессоры Intel с поддержкой VT-x и Extended Page Tables (EPT), предназначен для динамического анализа ядер операционных систем и перехвата системных вызовов на уровне процессора.

## Особенности

- Полный жизненный цикл VMX (VMXON, VMCLEAR, VMPTRLD, VMLAUNCH, VMRESUME, VMXOFF)
- Расширенные таблицы страниц (EPT): 4-уровневая иерархия, разделение 2МБ больших страниц на 512 страниц по 4КБ
- Перехват системных вызовов через MSR-битмап (IA32_LSTAR)
- Обработчики VM-Exit для CPUID, HLT, VMCALL, доступа к CR регистрам, RDMSR/WRMSR и нарушений EPT
- Пользовательский режим CLI для получения информации и установки драйвера
- Ядерный драйвер (требует WDK + Visual Studio 2022 для сборки)
- Модульная структура: core, vmx, ept, vmexit, syscall, service, cli, tests
- Сборка через MinGW-w64 (g++) или CMake
- Юнит-тесты (67/67 проходят)

## Сборка

### Требования
- MinGW-w64 g++ (x86-64) для пользовательского режима
- Windows 10/11
- Для сборки драйвера: Windows Driver Kit (WDK) + Visual Studio 2022

### Сборка пользовательских инструментов (CLI и тесты)
```bash
git clone git@github.com:usofisto/HYpervisor-.git
cd HYpervisor-
mingw32-make
```

Результат:
- `build/bin/sentinel-cli.exe` (утилита для информации и установки)
- `build/bin/sentinel-test.exe` (юнит-тесты)

### Запуск тестов
```bash
mingw32-make test
```
Пример вывода:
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
Пример вывода:
```
CPU       : Intel
VMX       : supported
EPT       : supported
UGuest    : yes
Region    : 4096 bytes
Revision  : 0x00000001
EPT caps  : 0x0000000000064141
```

### Установка драйвера
```bash
sentinel-cli install
```
Драйвер устанавливается как служба ядра и запускается. Для удаления:
```bash
sentinel-cli uninstall
```

## Принцип работы

### Жизненный цикл VMX
1. Проверка поддержки VT-x через CPUID
2. Установка бита CR4.VMXE
3. VMXON — включение режима VMX на текущем процессоре
4. VMCLEAR и VMPTRLD — инициализация текущей VMCS (Virtual Machine Control Structure)
5. VMWRITE — заполнение полей состояния гостя и хоста (сегментные регистры, CR0/CR3/CR4, RIP, RSP и т.д.)
6. VMLAUNCH — переход в гостя (первый вход) или VMRESUME — продолжение выполнения гостя
7. Цикл VM-exit: при определенных событиях (CPUID, HLT, запись в MSR и т.д.) процессор переходит из гостя в гипервизор
   - Чтение причины выхода из VMCS
   - Обработка события (эмуляция, логирование, модификация состояния)
   - Продвижение RIP гостя на длину инструкции, вызвавшей выход
   - VMRESUME — возвращение к выполнению гостя
8. VMXOFF — выход из режима VMX

### Хуки EPT
- Разбиение 2МБ большой страницы на 512 страниц по 4КБ
- Пометка целевой страницы как execute-only (NX) — любая попытка записи вызывает VM-exit из-за нарушения EPT
- Обработчик EPT Violation восстанавливает оригинальные права доступа после логирования попытки записи

### Перехват системных вызовов
- MSR-битмап настроен на перехват записи в IA32_LSTAR (адрес системного вызова в ядре)
- Каждая инструкция `syscall` приводит к VM-exit
- Обработчик сохраняет номер системного вызова (из RAX) и аргументы (из RDI, RSI, RDX, R8, R9)

## Обработчики VM-Exit

| Выход | Причина                     | Обработчик                                  |
|-------|-----------------------------|---------------------------------------------|
| 10    | CPUID                       | Проброс к реальному CPUID, скрытие флага VMX |
| 12    | HLT                         | Продвижение RIP на 1                        |
| 18    | VMCALL                      | Диспетчер гипервызовов                      |
| 28    | CR Access                   | Эмуляция чтения/записи CR0/3/4              |
| 31    | RDMSR                       | Чтение реального MSR или возврат 0          |
| 32    | WRMSR                       | Запись реального MSR или сброс              |
| 48    | EPT Violation               | Заглушка для хуков страниц (логирование)    |

## Известные ограничения

- Сборка ядерного драйвера (.sys) требует WDK + Visual Studio 2022
- Ассемблерные стабы VT-x предназначены для кольца 0 (драйвера) и вызывают исключение в кольце 3
- Поддержка только одного ядра (для многоядерности требуется per-core VMCS и координация через IPI)
- Нет полноценного гостя (реализован только движок гипервизора без загрузки ОС)

## Ссылки

- Intel® 64 and IA-32 Architectures Software Developer’s Manual, Volume 3C: Chapters 23-33 (VMX)
- Intel® 64 and IA-32 Architectures Software Developer’s Manual, Volume 3C: Appendix B (Field Encoding in VMCS)
- Intel® 64 and IA-32 Architectures Software Developer’s Manual, Volume 3: Section 24.6.9 (MSR Bitmaps)
- Intel® 64 and IA-32 Architectures Software Developer’s Manual, Volume 3: Section 28.2 (EPT Translation)

## Лицензия

Проект предоставлен как есть, в образовательных и исследовательских целях.
Лицензия: MIT (см. файл LICENSE).