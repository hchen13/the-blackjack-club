cmake_minimum_required(VERSION 3.22)
project(TheBlackjackClub VERSION 0.1.8 LANGUAGES CXX)
enable_language(RC)
configure_file(resources/version.rc.in generated/version.rc @ONLY)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(SCRIPHOOK_SDK_ROOT "$ENV{SCRIPHOOK_SDK_ROOT}" CACHE PATH "Alexander Blade ScriptHookRDR2 SDK")
if(NOT EXISTS "${SCRIPHOOK_SDK_ROOT}/inc/main.h" OR
   NOT EXISTS "${SCRIPHOOK_SDK_ROOT}/lib/ScriptHookRDR2.lib")
    message(FATAL_ERROR "Set -DSCRIPHOOK_SDK_ROOT to the ScriptHookRDR2 SDK containing inc/ and lib/")
endif()
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Build for Windows x64")
endif()
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN BJ_VERSION="${PROJECT_VERSION}")
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/utf-8;/EHsc;/Zc:__cplusplus>")
endif()
add_library(blackjack_core STATIC
    src/core/rules.cpp src/core/round.cpp src/core/skip.cpp
    src/core/files.cpp src/core/config.cpp src/core/table.cpp
    src/game/cash/loot_claims.cpp src/game/vm_layout.cpp src/game/pattern_scan.cpp
    src/game/native_registry.cpp src/game/skip/continuation.cpp src/game/skip/presentation.cpp
    src/game/performance.cpp)
target_include_directories(blackjack_core PUBLIC src)
target_link_libraries(blackjack_core PUBLIC Psapi)
add_library(TheBlackjackClub SHARED
    "${CMAKE_CURRENT_BINARY_DIR}/generated/version.rc"
    src/game/plugin.cpp src/game/activity.cpp src/game/bindings.cpp
    src/game/portraits/card_capture.cpp src/game/portraits/portrait_cache.cpp
    src/game/portraits/card_portraits.cpp src/game/portraits/router.cpp src/game/portraits/poker_camera.cpp
    src/game/monitor.cpp src/game/cash/wallet.cpp
    src/game/skip/table_skip.cpp src/game/skip/table_input.cpp src/game/skip/table_scene.cpp)
target_include_directories(TheBlackjackClub SYSTEM PRIVATE "${SCRIPHOOK_SDK_ROOT}/inc")
target_link_libraries(TheBlackjackClub PRIVATE blackjack_core bcrypt "${SCRIPHOOK_SDK_ROOT}/lib/ScriptHookRDR2.lib")
if(MSVC)
    target_compile_options(TheBlackjackClub PRIVATE /wd4201 /wd4324)
endif()
set_target_properties(TheBlackjackClub PROPERTIES PREFIX "" SUFFIX ".asi")
enable_testing()
add_executable(blackjack_tests tests/main.cpp tests/table_test.cpp tests/round_test.cpp tests/skip_test.cpp
    tests/cash_test.cpp src/game/cash/wallet.cpp)
target_link_libraries(blackjack_tests PRIVATE blackjack_core)
add_test(NAME blackjack_tests COMMAND blackjack_tests)
add_executable(skip_vm_tests tests/skip_vm_test.cpp)
target_link_libraries(skip_vm_tests PRIVATE blackjack_core)
add_test(NAME skip_vm_tests COMMAND skip_vm_tests)
if(MSVC)
    enable_language(ASM_MASM)
    add_subdirectory(tests/host)
endif()
install(TARGETS TheBlackjackClub RUNTIME DESTINATION .)
install(FILES config/TheBlackjackClub.ini DESTINATION TheBlackjackClub/config)
install(FILES README.md DESTINATION TheBlackjackClub/docs)
