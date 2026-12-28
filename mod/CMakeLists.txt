cmake_minimum_required(VERSION 3.20)
project(EnderLiliesMod LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "EnderLiliesMod must be built for Windows x64 (64-bit).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Locate Microsoft Detours: prefer an explicit DETOURS_LIB or local reference checkout,
# otherwise build Detours from source via FetchContent.
set(DETOURS_LIB "" CACHE FILEPATH "Path to prebuilt x64 detours.lib (optional)")
set(_local_detours "${CMAKE_CURRENT_SOURCE_DIR}/../local/reference/EnderLilies.Randomizer/EnderLilies.Game/lib/detours.lib")

if(DETOURS_LIB AND EXISTS "${DETOURS_LIB}")
    set(_detours_target "${DETOURS_LIB}")
elseif(EXISTS "${_local_detours}")
    set(_detours_target "${_local_detours}")
else()
    include(FetchContent)
    FetchContent_Declare(
        detours
        GIT_REPOSITORY https://github.com/microsoft/Detours.git
        GIT_TAG v4.0.1
    )
    FetchContent_MakeAvailable(detours)
    add_library(detours_static STATIC
        "${detours_SOURCE_DIR}/src/detours.cpp"
        "${detours_SOURCE_DIR}/src/modules.cpp"
        "${detours_SOURCE_DIR}/src/disasm.cpp"
        "${detours_SOURCE_DIR}/src/image.cpp"
        "${detours_SOURCE_DIR}/src/creatwth.cpp"
    )
    target_include_directories(detours_static PUBLIC "${detours_SOURCE_DIR}/src")
    target_compile_definitions(detours_static PRIVATE WIN32_LEAN_AND_MEAN)
    set(_detours_target detours_static)
endif()

set(MOD_SOURCES
    ApClient.cpp
    dllmain.cpp
    Overlay.cpp
    PatternScan.cpp
    pch.cpp
    Randomizer.cpp
    SaveManager.cpp
    UnrealFunctions.cpp
    xinput1_3.def
    SDK/BasicHelper.cpp
    SDK/AssetRegistry_functions.cpp
    SDK/BP_Breakable_Base_functions.cpp
    SDK/BP_Character_Boss_Base_functions.cpp
    SDK/BP_EnemySpawnPoint_Boss_functions.cpp
    SDK/BP_EnemySpawnPoint_functions.cpp
    SDK/BP_Interactable_Event_functions.cpp
    SDK/BP_Interactable_Item_functions.cpp
    SDK/BP_Interactable_RestingPoint_functions.cpp
    SDK/BP_Interactable_Treasure_functions.cpp
    SDK/BP_WorldTravelVolume_functions.cpp
    SDK/CoreUObject_functions.cpp
    SDK/Engine_functions.cpp
    SDK/GameplayTasks_functions.cpp
    SDK/UMG_functions.cpp
    SDK/WBP_AchievementNotification_functions.cpp
    SDK/WBP_RestMenu_functions.cpp
    SDK/WBP_TipNotification_functions.cpp
    SDK/Zenith_functions.cpp
)

add_library(xinput1_3 SHARED ${MOD_SOURCES})

target_include_directories(xinput1_3 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/SDK"
    "${CMAKE_CURRENT_SOURCE_DIR}/lib"
)

target_compile_definitions(xinput1_3 PRIVATE
    UNICODE
    _UNICODE
    INTERNAL_EXPORTS
    _WINDOWS
    _USRDLL
)

target_precompile_headers(xinput1_3 PRIVATE pch.h)

if(MSVC)
    target_compile_options(xinput1_3 PRIVATE /W3 /bigobj /MP)
    target_link_options(xinput1_3 PRIVATE /NOIMPLIB /NOEXP)
endif()

target_link_libraries(xinput1_3 PRIVATE
    ${_detours_target}
    winhttp
    d3d11
    dxgi
    d3dcompiler
    shell32
    ole32
)
