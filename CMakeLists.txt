cmake_minimum_required(VERSION 3.16)
project(Utils)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SR_COMMON_BUILD_SCRIPT_PATH ${PROJECT_SOURCE_DIR}/py/BuildGenerator.py CACHE INTERNAL "" FORCE)
set(SR_COMMON_PCH_HEADER_PATH ${PROJECT_SOURCE_DIR}/inc/Utils/pch.h CACHE INTERNAL "" FORCE)

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND NOT MSVC AND NOT ANDROID_NDK)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -stdlib=libc++ -std=c++20")
endif()

set(SR_COMMON_USE_CLANG_EMULATION OFF CACHE INTERNAL "" FORCE)

if (MSVC)
    if (CMAKE_CXX_COMPILER MATCHES "clang-cl")
        set(SR_COMMON_USE_CLANG_EMULATION ON CACHE INTERNAL "" FORCE)

        add_definitions(-DSR_COMMON_USE_CLANG_EMULATION=1)
        add_compile_definitions(SR_COMMON_USE_CLANG_EMULATION)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DSR_COMMON_USE_CLANG_EMULATION")

        message(STATUS "[SpaRcle Engine] Using Clang compiler emulation for MSVC")
    endif()
endif()

set(BUILD_SHARED_LIBS OFF CACHE INTERNAL "" FORCE)
set(SKIP_INSTALL_ALL ON)

if (SR_EMSCRIPTEN OR WIN32)
    set(ZLIB_ONLY_STATIC ON CACHE INTERNAL "" FORCE)
endif()

option(SR_COMMON_ASSIMP "" ON)

option(SR_COMMON_ZLIB "" ON)
option(SR_COMMON_LIBPNG "" OFF)
option(SR_COMMON_OPENSSL "" OFF)
option(SR_COMMON_SDL "" OFF)
option(SR_COMMON_CURL "" OFF)
option(SR_COMMON_MYHTML "" OFF)
option(SR_COMMON_LITEHTML "" OFF)
option(SR_COMMON_ASIO "" OFF)
option(SR_COMMON_GNS "" OFF)
option(SR_COMMON_MESHOPTIMIZER "" ON)

option(SR_COMMON_DLL_EXPORTS "" ON)
option(SR_COMMON_GIT_METADATA "" ON)
option(SR_COMMON_STATIC_LIBRARY "" ON)
option(SR_COMMON_EMBED_RESOURCES "" OFF)
option(SR_COMMON_CI_BUILD "" OFF)
option(SR_COMMON_USE_MINHOOK "" OFF)
option(SR_TRACY_ALLOCATION_DIAGNOSTICS "Enable allocation tracking, diagnostic logs, and breakpoints for Tracy" OFF)
option(SR_COMMON_USE_NATIVE_WAYLAND "" ON)
option(SR_COMMON_GLFW "" OFF)

option(SR_USE_PCH "" ON)

if (NOT ANDROID_NDK AND UNIX AND NOT APPLE AND NOT SR_EMSCRIPTEN AND NOT WIN32)
    if (SR_COMMON_USE_NATIVE_WAYLAND)
        include(cmake/wayland-protocols.cmake)

        set(SR_COMMON_USE_NATIVE_WAYLAND_SUPPORTED OFF)
        if (SR_WAYLAND_HAS_XDG_SHELL AND SR_WAYLAND_HAS_FRACTIONAL_SCALE AND SR_WAYLAND_HAS_XDG_DECORATION)
            set(SR_COMMON_USE_NATIVE_WAYLAND_SUPPORTED ON CACHE INTERNAL "" FORCE)
            message(STATUS "[SpaRcle Engine] Native Wayland support is available and the backend is turned on.")
        else()
            message(WARNING "[SpaRcle Engine] Native Wayland support is not fully available. Falling back to GLFW.")
        endif()
    endif()

    if (NOT SR_COMMON_USE_NATIVE_WAYLAND_SUPPORTED)
        set(SR_COMMON_USE_NATIVE_WAYLAND OFF)
        set(SR_COMMON_GLFW ON)
    endif()
else()
    set(SR_COMMON_USE_NATIVE_WAYLAND OFF)
endif()


if (SR_COMMON_GNS AND WIN32)
    include(cmake/InstallProtobuf.cmake)
endif()

include(cmake/Linker.cmake)
include(cmake/CopyDLLToExeFolder.cmake)
include(cmake/UseAssimp.cmake)

macro(SR_UTILS_INCLUDE_DIRECTORIES_APPEND var)
    set_property(GLOBAL APPEND PROPERTY SR_UTILS_INCLUDE_DIRECTORIES "${var}")
endmacro(SR_UTILS_INCLUDE_DIRECTORIES_APPEND)

if (WIN32)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DNOMINMAX")
endif()

if (UNIX)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fPIC")
endif()

if (SR_COMMON_ZLIB)
    message(STATUS "[SpaRcle Engine] SRCommon will be using zlib")

    add_compile_definitions(SR_COMMON_ZLIB)
    set(ZLIB_BUILD_EXAMPLES OFF)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DASSIMP_BUILD_ZLIB=OFF")
    set(ASSIMP_BUILD_ZLIB OFF CACHE INTERNAL "" FORCE)
    set(ZLIB_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/zlib ${CMAKE_CURRENT_BINARY_DIR}/libs/zlib)
    set(SR_ZLIB_INCLUDE_DIRS ${ZLIB_INCLUDE_DIR})
    add_subdirectory(libs/zlib)

    if (ZLIB_ONLY_STATIC)
        message(STATUS "[SpaRcle Engine] Zlib will be built as a static library")
    else()
        message(STATUS "[SpaRcle Engine] Zlib will be built as a shared library")
    endif()
endif()

SRUseAssimpIfPossible(SRCommon)

if (SR_COMMON_ASSIMP)
    include(cmake/AssimpConfigure.cmake)
    add_subdirectory(libs/assimp)

    target_compile_definitions(assimp PUBLIC ${SR_ASSIMP_DISABLED_IMPORTERS})
    # Complete Assimp's stb_image symbol prefixing for thread-local PNG options.
    target_compile_definitions(assimp PRIVATE
        stbi_set_unpremultiply_on_load_thread=assimp_stbi_set_unpremultiply_on_load_thread
        stbi_convert_iphone_png_to_rgb_thread=assimp_stbi_convert_iphone_png_to_rgb_thread)

    if (SR_COMMON_USE_CLANG_EMULATION)
        target_compile_options(assimp PRIVATE -Wno-deprecated-copy)
        target_compile_options(assimp PRIVATE -Wno-unused-function)
    endif()
endif()

if (SR_COMMON_ZLIB)
    set(SR_COMMON_ZLIB_INCLUDE_DIRS ${ZLIB_INCLUDE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/libs/zlib ${CMAKE_CURRENT_BINARY_DIR}/libs/zlib CACHE INTERNAL "" FORCE)
    message(STATUS "[SpaRcle Engine] SRCommon ZLib include directories: ${SR_COMMON_ZLIB_INCLUDE_DIRS}")
endif()

if (SR_COMMON_LIBPNG AND SR_COMMON_ZLIB)
    message(STATUS "[SpaRcle Engine] SRCommon will be using libpng")

    add_compile_definitions(SR_COMMON_LIBPNG)
    set(PNG_STATIC ON CACHE INTERNAL "" FORCE)
    set(PNG_TESTS OFF CACHE INTERNAL "" FORCE)
    set(PNG_TOOLS OFF CACHE INTERNAL "" FORCE)
    set(PNG_SHARED OFF CACHE INTERNAL "" FORCE)
    set(PNG_USE_BUNDLED_ZLIB OFF CACHE INTERNAL "" FORCE)
    set(ZLIB_ROOT ${SR_COMMON_ZLIB_INCLUDE_DIRS})

    add_subdirectory(libs/libpng)

    set(PNG_LIBRARY png_static CACHE INTERNAL "" FORCE)
    set(PNG_PNG_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/libpng CACHE INTERNAL "" FORCE)
endif()

if (NOT ANDROID_NDK AND NOT SR_EMSCRIPTEN)
    if (UNIX AND NOT APPLE)
        find_package(X11 REQUIRED)
    endif()
    set(SR_EFSW_USE ON CACHE INTERNAL "" FORCE)
else()
    set(SR_EFSW_USE OFF CACHE INTERNAL "" FORCE)
endif()

if (SR_COMMON_SDL)
    add_subdirectory(libs/SDL)
endif()

add_subdirectory(libs/yyjson)
set_target_properties(yyjson PROPERTIES POSITION_INDEPENDENT_CODE ON)

if (SR_COMMON_GIT_METADATA)
    add_subdirectory(libs/cmake-git-version-tracking)
endif()

set(SR_COMMON_CPPTRACE_ENABLED OFF)
if (NOT ANDROID_NDK AND UNIX AND NOT SR_EMSCRIPTEN)
    set(SR_COMMON_CPPTRACE_ENABLED ON)

    if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(WARNING "[SpaRcle Engine] Clang compiler is used. Stack tracing will not work.")
        set(CPPTRACE_UNWIND_WITH_NOTHING ON)
    endif()

    add_subdirectory(libs/cpptrace)
endif()

if (SR_COMMON_CURL)
    set(BUILD_LIBCURL_DOCS OFF CACHE INTERNAL "" FORCE)
    set(ENABLE_CURL_MANUAL OFF CACHE INTERNAL "" FORCE)
    set(BUILD_MISC_DOCS OFF CACHE INTERNAL "" FORCE)
    set(USE_MANUAL OFF CACHE INTERNAL "" FORCE)
    set(BUILD_CURL_EXE OFF CACHE INTERNAL "" FORCE)
    set(BUILD_TESTING OFF CACHE INTERNAL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE INTERNAL "" FORCE)
    set(USE_OPENSSL ${SR_COMMON_OPENSSL} CACHE INTERNAL "" FORCE)
    set(CURL_USE_OPENSSL ${SR_COMMON_OPENSSL} CACHE INTERNAL "" FORCE)
    set(BUILD_STATIC_CURL ON CACHE INTERNAL "" FORCE)

    if(WIN32)
        add_definitions("-DCURL_STATICLIB")
    endif()

    add_subdirectory(libs/curl)
endif()

set(ICU_PREBUILT_VERSION "69.1")

if (NOT ANDROID_NDK AND NOT SR_EMSCRIPTEN)
    add_subdirectory(libs/nativefiledialog)
    add_subdirectory(libs/tinyfiledialogs)
else()
    #set(ASSIMP_ANDROID_JNIIOSYSTEM ON CACHE INTERNAL "" FORCE)
    #set(ASSIMP_BUILD_ALL_EXPORTERS_BY_DEFAULT OFF CACHE INTERNAL "" FORCE)
    #set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF CACHE INTERNAL "" FORCE)
endif()

if (SR_COMMON_MESHOPTIMIZER)
    message(STATUS "[SpaRcle Engine] SRCommon will be using meshoptimizer")

    add_compile_definitions(SR_COMMON_MESHOPTIMIZER)

    set(MESHOPT_BUILD_DEMO OFF CACHE INTERNAL "" FORCE)
    set(MESHOPT_BUILD_GLTFPACK OFF CACHE INTERNAL "" FORCE)
    set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE INTERNAL "" FORCE)
    set(MESHOPT_INSTALL OFF CACHE INTERNAL "" FORCE)

    add_subdirectory(libs/meshoptimizer)
endif()

if (SR_UTILS_FMT_HEADER_ONLY)
    add_definitions(
        -DFMT_HEADER_ONLY
    )
endif()

if (SR_EMSCRIPTEN)
    #add_definitions(-DFMT_USE_CONSTEXPR=0)
endif()

add_subdirectory(libs/fmt)

if (SR_TRACY_ENABLE)
    add_definitions(-DTRACY_DELAYED_INIT)
    add_definitions(-DTRACY_MANUAL_LIFETIME)
    #add_subdirectory(libs/tracy)
    list(APPEND SR_UTILS_LINK_LIBRARIES libs/tracy/public/TracyClient.cpp)
endif()

add_subdirectory(libs/rapidyaml)

include("${PROJECT_SOURCE_DIR}/cmake/BuildGenerator.cmake")
SR_COMMON_GENERATE_BUILD_SOURCES(${PROJECT_SOURCE_DIR})
SR_COMMON_GET_SOURCES(Utils)

list(APPEND SR_UTILS_LINK_LIBRARIES ${Utils_SOURCES})

if (SR_COMMON_ZLIB)
    # Keep the C minizip implementation in its own target. Adding .c files to
    # the C++ Utils target makes CMake generate the precompiled header as C.
    set(SR_UTILS_MINIZIP_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/zlib/contrib/minizip/zip.c
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/zlib/contrib/minizip/ioapi.c
    )
    if (NOT SR_COMMON_ASSIMP)
        list(APPEND SR_UTILS_MINIZIP_SOURCES
            ${CMAKE_CURRENT_SOURCE_DIR}/libs/zlib/contrib/minizip/unzip.c
        )
    endif()
    add_library(SRUtilsMinizip STATIC
        ${SR_UTILS_MINIZIP_SOURCES}
    )
    # Assimp's minizip uses incompatible file function structures.
    target_compile_definitions(SRUtilsMinizip PRIVATE
        call_zopen64=SRUtilsMinizip_call_zopen64
        call_zseek64=SRUtilsMinizip_call_zseek64
        call_ztell64=SRUtilsMinizip_call_ztell64
        fill_zlib_filefunc64_32_def_from_filefunc32=SRUtilsMinizip_fill_zlib_filefunc64_32_def_from_filefunc32
        fill_fopen_filefunc=SRUtilsMinizip_fill_fopen_filefunc
        fill_fopen64_filefunc=SRUtilsMinizip_fill_fopen64_filefunc
    )
    target_include_directories(SRUtilsMinizip PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/zlib
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/zlib/contrib/minizip
    )
    target_link_libraries(SRUtilsMinizip PRIVATE zlibstatic)
endif()

define_property(GLOBAL PROPERTY SR_UTILS_INCLUDE_DIRECTORIES
    BRIEF_DOCS "Contains linkable libraries"
    FULL_DOCS "Contains paths to libraries for linking"
)

set_property(GLOBAL PROPERTY SR_UTILS_INCLUDE_DIRECTORIES "")

include(cmake/SRCommonIncludes.cmake)

if (SR_COMMON_ASIO)
    add_library(asio INTERFACE)
    target_include_directories(asio INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/libs/asio/asio/include)
    target_include_directories(asio INTERFACE ${CMAKE_CURRENT_BINARY_DIR}/libs/asio/asio/include)
endif()

if (SR_COMMON_GNS)
    message(STATUS "GameNetworkingSockets will be included in the build.")

    add_compile_definitions(SR_COMMON_GNS)
    set(BUILD_SHARED_LIB OFF CACHE INTERNAL "" FORCE)
    set(BUILD_STATIC_LIB ON CACHE INTERNAL "" FORCE)
    set(BUILD_EXAMPLES OFF CACHE INTERNAL "" FORCE)
    set(BUILD_TESTS OFF CACHE INTERNAL "" FORCE)
    set(BUILD_TOOLS OFF CACHE INTERNAL "" FORCE)
    set(ENABLE_ICE OFF CACHE INTERNAL "" FORCE)
    set(USE_STEAMWEBRTC OFF CACHE INTERNAL "" FORCE)
    set(LTO OFF CACHE INTERNAL "" FORCE)

    if (WIN32)
        set(USE_CRYPTO "BCrypt" CACHE STRING "" FORCE)
    else()
        set(USE_CRYPTO "OpenSSL" CACHE STRING "" FORCE)
    endif()

    add_subdirectory(libs/GameNetworkingSockets)
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_SOURCE_DIR}/libs/GameNetworkingSockets/include)
endif()

if (SR_EFSW_USE)
    set(BUILD_SHARED_LIBS OFF CACHE INTERNAL "" FORCE)
    add_subdirectory(libs/efsw)
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_SOURCE_DIR}/libs/efsw/include)
    add_compile_definitions(SR_EFSW_USE)
endif()

if (SR_COMMON_STATIC_LIBRARY)
    add_library(Utils STATIC ${SR_UTILS_LINK_LIBRARIES})
else()
    add_library(Utils SHARED ${SR_UTILS_LINK_LIBRARIES})
    add_library(Utils::lib ALIAS Utils)

    if (UNIX)
        target_compile_options(Utils PRIVATE -fPIC)
    endif()

    SR_COPY_SHARED_MODULE_TO_EXECUTABLE_FOLDER(Utils)
endif()

if (UNIX AND NOT APPLE AND NOT SR_EMSCRIPTEN)
    target_link_libraries(Utils PUBLIC atomic)
endif()

if (SR_COMMON_ZLIB)
    target_link_libraries(Utils PUBLIC SRUtilsMinizip)
endif()

SR_COPY_STATIC_LIBRARY_TO_LIBRARY_FOLDER(Utils)

if (SR_TRACY_ALLOCATION_DIAGNOSTICS)
    if (NOT SR_TRACY_ENABLE)
        message(FATAL_ERROR "SR_TRACY_ALLOCATION_DIAGNOSTICS requires SR_TRACY_ENABLE")
    endif()
    target_compile_definitions(Utils PUBLIC SR_TRACY_ALLOCATION_DIAGNOSTICS)
endif()

if (SR_COMMON_USE_MINHOOK AND MSVC AND NOT SR_COMMON_USE_CLANG_EMULATION)
    message(STATUS "MinHook will be included in the build.")
    add_subdirectory(libs/minhook)
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_SOURCE_DIR}/libs/MinHook/include)
    target_link_libraries(Utils PUBLIC minhook)
    target_compile_definitions(Utils PUBLIC SR_COMMON_USE_MINHOOK)
endif()

if (SR_COMMON_USE_CLANG_EMULATION)
    target_compile_options(Utils PUBLIC "-Wno-microsoft-include")
    target_compile_options(Utils PUBLIC "-Wno-deprecated-declarations")
    target_compile_options(Utils PUBLIC "-Wno-delete-incomplete")
endif()

if (SR_USE_PCH)
    target_compile_definitions(Utils PUBLIC SR_USE_PCH)
    target_precompile_headers(Utils PUBLIC ${SR_COMMON_PCH_HEADER_PATH})
else()
    target_compile_definitions(Utils PUBLIC SR_ENGINE_COMMON_PCH_FOR_BASE_CODE)
endif()

if (SR_TRACY_ENABLE)
    if (NOT SR_COMMON_STATIC_LIBRARY)
        target_compile_definitions(Utils PRIVATE TRACY_EXPORTS)
        target_compile_definitions(Utils INTERFACE TRACY_IMPORTS)
    endif()
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_SOURCE_DIR}/libs/tracy/public)
endif()

if (UNIX AND NOT APPLE AND NOT SR_EMSCRIPTEN AND NOT ANDROID_NDK)
    find_package(TBB REQUIRED)
    target_link_libraries(Utils PUBLIC TBB::tbb)
endif()

if (NOT ANDROID_NDK AND UNIX AND NOT APPLE AND NOT SR_EMSCRIPTEN)
    if (SR_COMMON_USE_NATIVE_WAYLAND)
        find_library(SR_WAYLAND_CLIENT_LIBRARY wayland-client REQUIRED)
        target_link_libraries(Utils PUBLIC ${SR_WAYLAND_CLIENT_LIBRARY})
    endif()

    target_link_libraries(Utils PUBLIC ${X11_LIBRARIES})
    target_link_libraries(Utils PUBLIC ${X11_Xrandr_LIB})
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${X11_Xrandr_INCLUDE_PATH})

    target_link_libraries(Utils PUBLIC ${X11_Xfixes_LIB})
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${X11_Xfixes_INCLUDE_PATH})

    if (X11_xcb_randr_FOUND)
        target_link_libraries(Utils PUBLIC ${X11_xcb_randr_LIB})
        SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${X11_xcb_randr_INCLUDE_PATH})
    endif()

    target_link_libraries(Utils PUBLIC bfd)
endif()

if (WIN32)
    target_link_libraries(Utils PUBLIC wininet ws2_32 shell32)
endif()

if (SR_COMMON_MYHTML)
    set(MyHTML_BUILD_WITHOUT_THREADS ON CACHE INTERNAL "" FORCE)
    set(MyCORE_BUILD_WITHOUT_THREADS ON CACHE INTERNAL "" FORCE)
    set(MyHTML_BUILD_SHARED OFF CACHE INTERNAL "" FORCE)
    set(PROJECT_OPTIMIZATION_LEVEL "" CACHE INTERNAL "" FORCE)

    add_compile_definitions(SR_COMMON_MYHTML)

    add_subdirectory(libs/myhtml)
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_SOURCE_DIR}/libs/myhtml/include)
    target_link_libraries(Utils PUBLIC myhtml_static)
endif()

if (SR_COMMON_LITEHTML)
    add_subdirectory(libs/litehtml)
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_SOURCE_DIR}/libs/litehtml/include)
    target_link_libraries(Utils PUBLIC litehtml)
endif()

SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_BINARY_DIR}/include)
SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_BINARY_DIR}/libs)
SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_BINARY_DIR}/libs/cssparser)

if (SR_COMMON_ZLIB)
    SR_UTILS_INCLUDE_DIRECTORIES_APPEND(${CMAKE_CURRENT_BINARY_DIR}/libs/zlib)
endif()

include(cmake/SRCommonLinking.cmake)

if (MSVC)
    target_compile_options(Utils PUBLIC /openmp)
    target_link_options(Utils PUBLIC "/NATVIS:${CMAKE_CURRENT_SOURCE_DIR}/Utils.natvis")
    if (NOT SR_COMMON_USE_CLANG_EMULATION)
        set_target_properties(Utils PROPERTIES
            VS_DEBUGGER_NATVIS "Utils.natvis"
        )
    endif()
endif()

if (SR_UTILS_FMT_HEADER_ONLY)
else()
    target_link_libraries(Utils PUBLIC fmt::fmt)
endif()

target_link_libraries(Utils PUBLIC ryml::ryml)
target_include_directories(Utils PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/libs/yyjson/src")
target_link_libraries(Utils PUBLIC $<LINK_ONLY:yyjson>)

if (SR_COMMON_CPPTRACE_ENABLED)
    target_link_libraries(Utils PUBLIC cpptrace::cpptrace)
endif()

get_property(SR_UTILS_INCLUDE_DIRECTORIES_CONTENT GLOBAL PROPERTY SR_UTILS_INCLUDE_DIRECTORIES)
message("[SpaRcle Engine] SRCommon include directories: ${SR_UTILS_INCLUDE_DIRECTORIES_CONTENT}")
target_include_directories(Utils PUBLIC ${SR_UTILS_INCLUDE_DIRECTORIES_CONTENT})

set(SR_UTILS_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR} CACHE INTERNAL "" FORCE)
set(SR_UTILS_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR} CACHE INTERNAL "" FORCE)

if (SR_COMMON_DLL_EXPORTS)
    message("[SpaRcle Engine] SRCommon will be using DLL exports")
    target_compile_definitions(Utils PRIVATE SR_COMMON_DLL_EXPORTS)
endif()

if (SR_COMMON_CI_BUILD)
    message("[SpaRcle Engine] SRCommon is built as a part of CI build.")

    file(WRITE cmake/main.cpp "int main() { return 0; }")
    add_executable(SR_UTILS_CI cmake/main.cpp)
    target_link_libraries(SR_UTILS_CI Utils)
endif()

if (SR_COMMON_EMBED_RESOURCES)
    add_dependencies(${PROJECT_NAME} EmbedResourcesTarget)
endif()

set_target_properties(Utils PROPERTIES
    BUILD_RPATH "\$ORIGIN"
    INSTALL_RPATH "\$ORIGIN"
)

if (SR_COMMON_USE_NATIVE_WAYLAND)
    target_compile_definitions(Utils PUBLIC SR_COMMON_USE_NATIVE_WAYLAND)
endif()

if (MSVC AND NOT SR_COMMON_USE_CLANG_EMULATION)
    target_compile_options(Utils PUBLIC /WX)
    target_compile_options(Utils PUBLIC /W4)
    target_compile_options(Utils PUBLIC /permissive- /sdl)
    target_compile_options(Utils PUBLIC
        # Unfixable warnings

        /wd4251 # dll interface warning
        /wd4275 # inheritance dll warning

        # TODO: enable these warnings and fix the issues

        /wd4100 # unreferenced formal parameter
        /wd4099 # type name first seen using 'class' now seen using 'struct'
        /wd4996 # deprecated functions
        /wd4244 # possible loss of data
        /wd4245 # conversion from 'type1' to 'type2', signed/unsigned mismatch
        /wd4267 # conversion from 'size_t' to 'type', possible loss of data
        /wd4706 # assignment within conditional expression
        /wd4702 # unreachable code
        /wd4458 # declaration of 'identifier' hides class member
        /wd4127 # conditional expression is constant
        /wd4459 # declaration of 'identifier' hides global declaration
        /wd4456 # declaration of 'identifier' hides previous local declaration
        /wd4310 # cast truncates constant value
        /wd4457 # declaration of 'identifier' hides function parameter
        /wd4189 # local variable is initialized but not referenced
        /wd4389 # signed/unsigned mismatch
        /wd5054 # operator '+=': deprecated between enumerations of different types
        /wd4018 # signed/unsigned mismatch
        /wd4701 # potentially uninitialized variable
        /wd4305 # truncation from 'type1' to 'type2'
        /wd4324 # structure was padded due to alignment specifier
        /wd4201 # nonstandard extension used: nameless struct/union
    )
endif()
