cmake_minimum_required(VERSION 3.16)
project(VeloUI LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Built on its own, VeloUI builds its examples and tests too; added to another
# project with add_subdirectory(), just the library
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(VELO_TOP_LEVEL ON)
else()
    set(VELO_TOP_LEVEL OFF)
endif()

option(VELO_BUILD_EXAMPLES "Build the example applications" ${VELO_TOP_LEVEL})
option(VELO_BUILD_TESTS "Build the headless test suites" ${VELO_TOP_LEVEL})
option(VELO_BUILD_BENCHMARKS "Build the velo_bench micro-benchmarks" OFF)

# All of VeloUI's executables land in one folder so they share the runtime DLLs
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${VeloUI_BINARY_DIR}/bin)

# Bake the GCC runtime into MinGW binaries. Otherwise they load whichever
# libstdc++-6.dll comes first on PATH (e.g. Git for Windows ships an
# incompatible one) and fail with "entry point not found". Programs of other
# projects that link velo get the same options from it (velo/CMakeLists.txt).
if(MINGW)
    add_link_options(-static-libgcc -static-libstdc++)
endif()

# On MinGW, download the official SDL3/SDL3_ttf MinGW dev packages into
# external/ (git-ignored) on first configure, verified against pinned hashes,
# unless a project that adds VeloUI has found SDL3 already.
if(MINGW AND NOT TARGET SDL3::SDL3)
    set(VELO_FETCH_SDL_DEFAULT ON)
else()
    set(VELO_FETCH_SDL_DEFAULT OFF)
endif()
option(VELO_FETCH_SDL "Download SDL3/SDL3_ttf MinGW dev packages into external/" ${VELO_FETCH_SDL_DEFAULT})

function(velo_fetch_mingw_package dirname url sha256)
    set(dir "${VeloUI_SOURCE_DIR}/external/${dirname}")
    if(NOT EXISTS "${dir}")
        get_filename_component(archiveName "${url}" NAME)
        set(archive "${VeloUI_BINARY_DIR}/${archiveName}")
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
        file(MAKE_DIRECTORY "${VeloUI_SOURCE_DIR}/external")
        execute_process(
            COMMAND ${CMAKE_COMMAND} -E tar xzf "${archive}"
            WORKING_DIRECTORY "${VeloUI_SOURCE_DIR}/external"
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

# Copy SDL runtime DLLs next to an executable on Windows. CMake 3.21 finds
# them from what the target links, also for a program of a project that
# added VeloUI, where SDL's targets aren't visible; before 3.21 they are
# named, which works for VeloUI's own programs.
function(velo_copy_runtime_dlls target)
    if(NOT WIN32)
        return()
    endif()
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.21)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:${target}> $<TARGET_FILE_DIR:${target}>
            COMMAND_EXPAND_LISTS)
    else()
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
