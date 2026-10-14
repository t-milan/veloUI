cmake_minimum_required(VERSION 3.16)
project(VeloUI LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VELO_BUILD_EXAMPLES "Build the example applications" ON)
option(VELO_BUILD_TESTS "Build the headless test suites" ON)
option(VELO_BUILD_BENCHMARKS "Build the velo_bench micro-benchmarks" OFF)

# All executables land in one folder so they share the runtime DLLs
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Bake the GCC runtime into MinGW binaries. Otherwise they load whichever
# libstdc++-6.dll comes first on PATH (e.g. Git for Windows ships an
# incompatible one) and fail with "entry point not found".
if(MINGW)
    add_link_options(-static-libgcc -static-libstdc++)
endif()

# On MinGW, download the official SDL3/SDL3_ttf MinGW dev packages into
# external/ (git-ignored) on first configure, verified against pinned hashes.
option(VELO_FETCH_SDL "Download SDL3/SDL3_ttf MinGW dev packages into external/" ${MINGW})

function(velo_fetch_mingw_package dirname url sha256)
    set(dir "${CMAKE_SOURCE_DIR}/external/${dirname}")
    if(NOT EXISTS "${dir}")
        get_filename_component(archiveName "${url}" NAME)
        set(archive "${CMAKE_BINARY_DIR}/${archiveName}")
        message(STATUS "Downloading ${archiveName}")
        file(DOWNLOAD "${url}" "${archive}" EXPECTED_HASH SHA256=${sha256} TLS_VERIFY ON STATUS status)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
            list(GET status 1 reason)
            file(REMOVE "${archive}")
            message(FATAL_ERROR "Failed to download ${url}: ${reason}\n"
                "Download it yourself, check its SHA-256 is ${sha256} and extract it "
                "into external/, or pass -DVELO_FETCH_SDL=OFF to use your own SDL3 install.")
        endif()
        file(MAKE_DIRECTORY "${CMAKE_SOURCE_DIR}/external")
        execute_process(
            COMMAND ${CMAKE_COMMAND} -E tar xzf "${archive}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/external"
            RESULT_VARIABLE result)
        file(REMOVE "${archive}")
        if(NOT result EQUAL 0 OR NOT EXISTS "${dir}")
            message(FATAL_ERROR "Failed to extract ${archiveName}")
        endif()
    endif()
    list(APPEND CMAKE_PREFIX_PATH "${dir}")
    set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" PARENT_SCOPE)
endfunction()

if(VELO_FETCH_SDL)
    velo_fetch_mingw_package(SDL3-3.4.18
        "https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-devel-3.4.18-mingw.tar.gz"
        049b9dd711e3fb3f8d84feb998dfec54a75e17cf539c4a80ff4d058d839771cf)
    velo_fetch_mingw_package(SDL3_ttf-3.2.2
        "https://github.com/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-devel-3.2.2-mingw.tar.gz"
        bb57f26787d6a2e108158562feb061fcdf6f68a110f9c8cf9af42ff343d4e41c)
endif()

find_package(SDL3 REQUIRED CONFIG)
find_package(SDL3_ttf REQUIRED CONFIG)

# Copy SDL runtime DLLs next to an executable on Windows
function(velo_copy_runtime_dlls target)
    if(WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE:SDL3_ttf::SDL3_ttf>
                $<TARGET_FILE_DIR:${target}>)
    endif()
endfunction()

add_subdirectory(velo)

if(VELO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(VELO_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(VELO_BUILD_BENCHMARKS)
    add_subdirectory(bench)
endif()
