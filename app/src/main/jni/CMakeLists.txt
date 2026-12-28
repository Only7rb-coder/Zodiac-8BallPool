# CMakeLists.txt — Zodiac 8 Ball Pool native library (Zygisk module)
# Replaces the legacy Android.mk / ndkBuild build.

cmake_minimum_required(VERSION 3.22.1)
project(zodiac C CXX ASM)

option(ZODIAC_ENABLE_LEGACY_GAME_CODE
    "Enable unverified legacy offsets, object layouts, input hooks, and automation (requires a separately validated game profile)"
    OFF)
option(ZODIAC_DIAGNOSTIC_LOGGING
    "Emit explicit Zygisk lifecycle diagnostics even when NDEBUG disables normal logging"
    OFF)

# Stage B read-only gates. Each gate also has an independent runtime menu
# switch that defaults OFF. Object gates do not supply or validate offsets.
option(ZODIAC_ENABLE_INSPECTION_BASE
    "Compile the checked runtime-ELF/base inspection probe" OFF)
option(ZODIAC_ENABLE_INSPECTION_GAME_MANAGER
    "Compile the GameManager pointer-readability probe (no field layout)" OFF)
option(ZODIAC_ENABLE_INSPECTION_TABLE
    "Compile the Table inspection gate (requires a future validated profile)" OFF)
option(ZODIAC_ENABLE_INSPECTION_BALLS
    "Compile the ball-list inspection gate (requires a future validated profile)" OFF)
option(ZODIAC_ENABLE_INSPECTION_VISUAL_CUE
    "Compile the VisualCue inspection gate (requires a future validated profile)" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -funwind-tables -fno-omit-frame-pointer")
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -ffunction-sections -fdata-sections -funwind-tables")
set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,--gc-sections -Wl,--strip-all")
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif ()

# Version / app-id defines passed from Gradle.
# module.prop is the single source of truth; Gradle reads it and forwards both
# the version name and version code to CMake so native code, module.prop and
# packaged artifacts can never drift apart.
if (DEFINED APP_VERSION)
    add_definitions(-DQP_LOCAL_APP_VERSION="${APP_VERSION}")
    add_definitions(-DZODIAC_MODULE_VERSION="${APP_VERSION}")
endif ()
if (DEFINED APP_VERSION_CODE)
    add_definitions(-DQP_LOCAL_APP_VERSION_CODE=${APP_VERSION_CODE})
    add_definitions(-DZODIAC_MODULE_VERSION_CODE=${APP_VERSION_CODE})
endif ()
if (DEFINED REMOTE_APP_ID)
    add_definitions(-DQP_REMOTE_APP_ID="${REMOTE_APP_ID}")
endif ()

# Suppress noisy third-party warnings only (not our own code)
set(THIRD_PARTY_WARN_OFF -Wno-format-security -Wno-c++11-narrowing -Wno-deprecated-declarations -Wno-unused-parameter)

# ----------------------------------------------------------------
# Include paths
# ----------------------------------------------------------------
set(JNI_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(EXTERNAL_DIR "${JNI_INCLUDE_DIR}/external")
set(MOD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/mod")
set(INCLUDE_DIR "${JNI_INCLUDE_DIR}")

include_directories(
    ${JNI_INCLUDE_DIR}
    ${EXTERNAL_DIR}
    ${EXTERNAL_DIR}/imgui
    ${EXTERNAL_DIR}/imgui/src
    ${EXTERNAL_DIR}/imgui/src/backends
    ${EXTERNAL_DIR}/Vector
    ${EXTERNAL_DIR}/Substrate
    ${EXTERNAL_DIR}/And64InlineHook
    ${EXTERNAL_DIR}/xhook/src
    ${EXTERNAL_DIR}/oxorany
    ${EXTERNAL_DIR}/dlfcn
    ${EXTERNAL_DIR}/libzip
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/game
    ${CMAKE_CURRENT_SOURCE_DIR}/game/inc
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/synthetic
    ${CMAKE_CURRENT_SOURCE_DIR}/mod
    ${MOD_DIR}
    ${ANDROID_NDK}/sources/android
    ${ANDROID_NDK}/sources/cxx-stl/llvm-libc++/include
    ${ANDROID_NDK}/sources/cxx-stl/llvm-libc++abi/include
)

# ----------------------------------------------------------------
# Source files
# ----------------------------------------------------------------
set(ZODIAC_SRCS
    main.cpp
    mod/remote_panel.cpp
    menu/icons.cpp
    menu/persistence.cpp
    menu/safe_input.cpp
    menu/staged_inspection.cpp
    include/zodiac/diagnostic.cpp
    zodiac/synthetic_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/synthetic/billiards_math.cpp

    # Image UI (Dear ImGui).
    # root imgui.cpp is a unity TU that pulls in custom_theme.cpp + stb_image,
    # but imgui_draw.cpp, imgui_tables.cpp, imgui_widgets.cpp and the
    # Android/OpenGL3 backends are separate translation units and must be
    # listed explicitly (the changelog in src/imgui.cpp notes they were split
    # out of imgui.cpp). custom_theme.cpp is #include"d by root imgui.cpp, so
    # it is NOT listed here to avoid duplicate symbols.
    ${EXTERNAL_DIR}/imgui/imgui.cpp
    ${EXTERNAL_DIR}/imgui/src/imgui_draw.cpp
    ${EXTERNAL_DIR}/imgui/src/imgui_tables.cpp
    ${EXTERNAL_DIR}/imgui/src/imgui_widgets.cpp
    ${EXTERNAL_DIR}/imgui/src/backends/imgui_impl_android.cpp
    ${EXTERNAL_DIR}/imgui/src/backends/imgui_impl_opengl3.cpp

    # Dynamic linking helpers
    ${EXTERNAL_DIR}/dlfcn/dlfcn.cpp
    ${EXTERNAL_DIR}/xhook/src/xhook.c
    ${EXTERNAL_DIR}/xhook/src/xh_core.c
    ${EXTERNAL_DIR}/xhook/src/xh_elf.c
    ${EXTERNAL_DIR}/xhook/src/xh_jni.c
    ${EXTERNAL_DIR}/xhook/src/xh_log.c
    ${EXTERNAL_DIR}/xhook/src/xh_util.c
    ${EXTERNAL_DIR}/xhook/src/xh_version.c

    # String obfuscation helpers (kept for compatibility)
    ${EXTERNAL_DIR}/oxorany/oxorany.cpp
)

# Inline hooking (architecture-specific). CMake commands must remain outside
# the source-list declaration; otherwise "if" is interpreted as a source file.
if (ANDROID_ABI STREQUAL "arm64-v8a")
    list(APPEND ZODIAC_SRCS "${EXTERNAL_DIR}/And64InlineHook/And64InlineHook.cpp")
elseif (ANDROID_ABI STREQUAL "armeabi-v7a")
    list(APPEND ZODIAC_SRCS "${EXTERNAL_DIR}/Substrate/SubstrateHook.cpp")
    list(APPEND ZODIAC_SRCS "${EXTERNAL_DIR}/Substrate/SymbolFinder.cpp")
    list(APPEND ZODIAC_SRCS "${EXTERNAL_DIR}/Substrate/SubstratePosixMemory.cpp")
    list(APPEND ZODIAC_SRCS "${EXTERNAL_DIR}/Substrate/SubstrateDebug.cpp")
endif ()

# ----------------------------------------------------------------
# Prebuilt static libs (curl + openssl) — arm64-v8a only in this tree;
# armeabi-v7a prebuilts are also present but curl is only linked when
# the remote panel / keylogin is enabled.
# ----------------------------------------------------------------
if (EXISTS "${EXTERNAL_DIR}/curl/curl-android-${ANDROID_ABI}/lib/libcurl.a")
    add_library(curl STATIC IMPORTED)
    set_target_properties(curl PROPERTIES IMPORTED_LOCATION "${EXTERNAL_DIR}/curl/curl-android-${ANDROID_ABI}/lib/libcurl.a")
    target_include_directories(curl INTERFACE "${EXTERNAL_DIR}/curl/curl-android-${ANDROID_ABI}/include")
    list(APPEND ZODIAC_SRCS "") # placeholder; curl is linked via target_libraries below
endif ()

if (EXISTS "${EXTERNAL_DIR}/curl/openssl-android-${ANDROID_ABI}/lib/libssl.a")
    add_library(ssl STATIC IMPORTED)
    set_target_properties(ssl PROPERTIES IMPORTED_LOCATION "${EXTERNAL_DIR}/curl/openssl-android-${ANDROID_ABI}/lib/libssl.a")
    target_include_directories(ssl INTERFACE "${EXTERNAL_DIR}/curl/openssl-android-${ANDROID_ABI}/include")
endif ()

if (EXISTS "${EXTERNAL_DIR}/curl/openssl-android-${ANDROID_ABI}/lib/libcrypto.a")
    add_library(crypto STATIC IMPORTED)
    set_target_properties(crypto PROPERTIES IMPORTED_LOCATION "${EXTERNAL_DIR}/curl/openssl-android-${ANDROID_ABI}/lib/libcrypto.a")
    target_include_directories(crypto INTERFACE "${EXTERNAL_DIR}/curl/openssl-android-${ANDROID_ABI}/include")
endif ()

# ----------------------------------------------------------------
# Target: zodiac (shared library = the Zygisk module)
# ----------------------------------------------------------------
add_library(zodiac SHARED ${ZODIAC_SRCS})

target_compile_options(zodiac PRIVATE
    -fvisibility=hidden
    -fno-exceptions
    -fno-rtti
    ${THIRD_PARTY_WARN_OFF}
)

target_compile_features(zodiac PRIVATE cxx_std_20)
if (ZODIAC_ENABLE_LEGACY_GAME_CODE)
    target_compile_definitions(zodiac PRIVATE ZODIAC_ENABLE_LEGACY_GAME_CODE=1)
else ()
    target_compile_definitions(zodiac PRIVATE ZODIAC_ENABLE_LEGACY_GAME_CODE=0)
endif ()
if (ZODIAC_DIAGNOSTIC_LOGGING)
    target_compile_definitions(zodiac PRIVATE ZODIAC_DIAGNOSTIC_LOGGING=1)
else ()
    target_compile_definitions(zodiac PRIVATE ZODIAC_DIAGNOSTIC_LOGGING=0)
endif ()

foreach (STAGED_FLAG
        ZODIAC_ENABLE_INSPECTION_BASE
        ZODIAC_ENABLE_INSPECTION_GAME_MANAGER
        ZODIAC_ENABLE_INSPECTION_TABLE
        ZODIAC_ENABLE_INSPECTION_BALLS
        ZODIAC_ENABLE_INSPECTION_VISUAL_CUE)
    if (${STAGED_FLAG})
        target_compile_definitions(zodiac PRIVATE ${STAGED_FLAG}=1)
    else ()
        target_compile_definitions(zodiac PRIVATE ${STAGED_FLAG}=0)
    endif ()
endforeach ()

target_link_libraries(zodiac PRIVATE
    android
    log
    dl
    GLESv3
    EGL
    z
    ${CMAKE_DL_LIBS}
)

if (TARGET curl AND TARGET ssl AND TARGET crypto)
    target_link_libraries(zodiac PRIVATE curl ssl crypto)
endif ()

# Hide all symbols by default; only exported entry points are visible
set_target_properties(zodiac PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

# Build one native library for the companion APK and the Zygisk module ZIP.
# The packaging script renames the release copies to zygisk/<abi>.so.
set_target_properties(zodiac PROPERTIES
    OUTPUT_NAME zodiac
    PREFIX "lib"
)
