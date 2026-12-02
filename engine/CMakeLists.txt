cmake_minimum_required(VERSION 3.20)

project(LASTDAYS VERSION 0.1.0 LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Shared settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

option(LD_WERROR "Treat warnings as errors (default ON for CI parity)" ON)
option(LD_SANITIZE "Enable ASan/UBSan on host builds" OFF)

function(ld_apply_common_flags target)
    target_compile_options(${target} PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
        -Wcast-qual -Wundef -Wnon-virtual-dtor -Wold-style-cast
    )
    if(LD_WERROR)
        target_compile_options(${target} PRIVATE -Werror)
    endif()
    if(LD_SANITIZE AND NOT ANDROID)
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

# ---------------------------------------------------------------------------
# engine_core: portable, engine-agnostic, headless-testable C++.
# Must never include Android headers. This is the module that runs on the
# host in CI so game logic can be verified without a device.
# ---------------------------------------------------------------------------
add_library(engine_core STATIC
    core/src/time.cpp
    core/src/bytes.cpp
    core/src/save.cpp
)
target_include_directories(engine_core PUBLIC core/include)
ld_apply_common_flags(engine_core)

# ---------------------------------------------------------------------------
# Tests (host only)
# ---------------------------------------------------------------------------
if(NOT ANDROID)
    include(CTest)
    enable_testing()

    add_executable(ld_tests
        tests/test_main.cpp
        tests/test_clock.cpp
        tests/test_save.cpp
    )
    target_link_libraries(ld_tests PRIVATE engine_core)
    ld_apply_common_flags(ld_tests)

    add_test(NAME ld_tests COMMAND ld_tests)
endif()
