cmake_minimum_required(VERSION 3.20)
project(sentinel-hv CXX C ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

if(MSVC)
    add_compile_options(/W4 /permissive- /Zc:__cplusplus /utf-8)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_definitions(NOMINMAX)
else()
    add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-unused-variable
                        -m64 -Wa,-noexecstack)
    add_compile_options(-masm=intel)
endif()

include_directories(${CMAKE_SOURCE_DIR})

set(SENTINEL_CORE
    core/types.hpp
    core/status.cpp
    core/cpuid.cpp
    core/cpuid.hpp
)

set(SENTINEL_VMX
    vmx/vmcs_fields.hpp
    vmx/vmcs.hpp
    vmx/vmcs.cpp
    vmx/vmx_asm.S
)

set(SENTINEL_EPT
    ept/ept.hpp
    ept/ept.cpp
)

set(SENTINEL_VMEXIT
    vmexit/vmexit.hpp
    vmexit/vmexit.cpp
)

set(SENTINEL_SYSCALL
    syscall/syscall.hpp
    syscall/syscall.cpp
)

set(SENTINEL_USER
    service/driver_loader.hpp
    service/driver_loader.cpp
)

set(SENTINEL_CLI_SRC cli/cli.cpp)
set(SENTINEL_TEST_SRC tests/test_core.cpp)

enable_language(C ASM)

add_library(sentinel_user STATIC
    ${SENTINEL_CORE}
    ${SENTINEL_VMX}
    ${SENTINEL_EPT}
    ${SENTINEL_VMEXIT}
    ${SENTINEL_SYSCALL}
    ${SENTINEL_USER}
)
target_compile_definitions(sentinel_user PUBLIC SENTINEL_USER_BUILD=1)

add_executable(sentinel-cli ${SENTINEL_CLI_SRC})
target_link_libraries(sentinel-cli PRIVATE sentinel_user)

add_executable(sentinel-test ${SENTINEL_TEST_SRC})
target_link_libraries(sentinel-test PRIVATE sentinel_user)

if(WIN32)
    set_target_properties(sentinel-test PROPERTIES OUTPUT_NAME "sentinel-test.exe")
    set_target_properties(sentinel-cli PROPERTIES OUTPUT_NAME "sentinel-cli.exe")
endif()

if(MSVC)
    add_library(sentinel_driver OBJECT
        driver/ioctl.hpp
        driver/driver_main.cpp
        driver/runtime_state.hpp
    )
    target_compile_definitions(sentinel_driver PRIVATE _KERNEL_MODE=1)
    set_target_properties(sentinel_driver PROPERTIES
        COMPILE_FLAGS "/kernel /GS- /Gz /W4")
    add_custom_target(driver_note
        COMMAND ${CMAKE_COMMAND} -E echo "Driver build requires full WDK (cl /kernel). Object files emitted; link with /SUBSYSTEM:NATIVE /ENTRY:DriverEntry using link.exe from WDK to produce SentinelHv.sys")
    add_dependencies(driver_note sentinel_driver)
else()
    add_custom_target(driver_note
        COMMAND ${CMAKE_COMMAND} -E echo "Driver requires WDK + cl.exe. To build the .sys you need Windows 11 WDK and Visual Studio 2022 with the C++ workload, then run: cl /kernel /W4 /GS- /Gz driver\\driver_main.cpp /link /SUBSYSTEM:NATIVE /ENTRY:DriverEntry /OUT:SentinelHv.sys"
    )
endif()
