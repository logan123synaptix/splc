cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME RS485_IO_RF_V2)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Test build only: hardware HASH + TRNG self-test on LPUART1 (Core/Src/secure_selftest.c). Default OFF.
# Turn ON with:  cmake -DSPLC_SECURE_SELFTEST=ON ...   Never ship a build made with it ON.
option(SPLC_SECURE_SELFTEST "Add the HASH/TRNG board self-test task (test builds only)" OFF)

# Self-test build only: micro-ecc timing mode. Build once ON and once OFF to compare.
option(SPLC_UECC_CONSTANT_TIME "micro-ecc uECC_CONSTANT_TIME in the self-test build" ON)

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# SPLC
add_subdirectory(simple_plc)

# Zigbee-IO product port (USART2 + DRF module glue), outside the library
add_subdirectory(Zigbee_IO)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    $<TARGET_OBJECTS:splc_zigbee_port>   # Zigbee-IO product port (OBJECT library, see Zigbee_IO/CMakeLists.txt)
    $<TARGET_OBJECTS:splc_indicators_port> # Zigbee-IO connection-indicator LEDs (OBJECT library, see Zigbee_IO/CMakeLists.txt)
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Self-test build: extra source, symbol and library (splc_secure carries plc_secure_kdf.h and, through
# splc_components, sx_hash.h / sx_trng.h).
if(SPLC_SECURE_SELFTEST)
    message(WARNING "SPLC_SECURE_SELFTEST is ON: test build, not for production")
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/secure_selftest.c)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE SPLC_SECURE_SELFTEST=1)
    target_link_libraries(${CMAKE_PROJECT_NAME} splc_secure)

    # micro-ecc: P-256 only, always -O2 (also in Debug).
    set(_UECC ${CMAKE_CURRENT_SOURCE_DIR}/simple_plc/libs/micro_ecc)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/secure_ecc_bench.c
        ${_UECC}/uECC.c)
    set_source_files_properties(${_UECC}/uECC.c PROPERTIES COMPILE_OPTIONS "-O2")
    target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${_UECC})
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        uECC_CONSTANT_TIME=$<BOOL:${SPLC_UECC_CONSTANT_TIME}>
        uECC_OPTIMIZATION_LEVEL=2
        uECC_SUPPORTS_secp160r1=0
        uECC_SUPPORTS_secp192r1=0
        uECC_SUPPORTS_secp224r1=0
        uECC_SUPPORTS_secp256k1=0)
endif()

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)