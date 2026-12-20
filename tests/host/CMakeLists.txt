# Host unit tests for the pure-C model (no ESP-IDF, any C11 compiler).
#   cmake -S tests/host -B build-host && cmake --build build-host --config Release
#   ctest --test-dir build-host -C Release --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(snap_defuse_host_tests LANGUAGES C)
enable_testing()
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(SNAP_LINK_DIR "${CMAKE_CURRENT_LIST_DIR}/../../components/snap_link")
add_executable(test_snap_link
    test_snap_link.c
    "${SNAP_LINK_DIR}/snap_link.c"
    "${SNAP_LINK_DIR}/snap_ping.c")
target_include_directories(test_snap_link PRIVATE "${SNAP_LINK_DIR}/include")
if(MSVC)
    target_compile_options(test_snap_link PRIVATE /W4 /WX)
else()
    target_compile_options(test_snap_link PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_snap_link COMMAND test_snap_link)

add_executable(test_wires test_wires.c ../../components/app_game/wires.c)
target_include_directories(test_wires PRIVATE ../../components/app_game/include)
if(MSVC)
    target_compile_options(test_wires PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_wires PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_wires COMMAND test_wires)

foreach(target test_radio test_progress test_operations)
    add_executable(${target} ${target}.c
        ../../components/app_game/firewall.c
        ../../components/app_game/app_game.c ../../components/app_game/operations.c ../../components/app_game/wires.c
        ../../components/app_game_sync/app_game_sync.c ../../components/app_game_sync/sd_radio.c
        ../../components/app_game_sync/progress.c ../../components/app_game/records.c
        "${SNAP_LINK_DIR}/snap_link.c")
    target_include_directories(${target} PRIVATE ../../components/app_game_sync/include)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -pedantic)
    endif()
    add_test(NAME ${target} COMMAND ${target})
endforeach()

add_executable(test_snap_game test_snap_game.c
    ../../components/app_game/firewall.c
    ../../components/app_game/app_game.c ../../components/app_game/operations.c
    ../../components/app_game/wires.c
    ../../components/app_game_sync/app_game_sync.c
    "${SNAP_LINK_DIR}/snap_link.c")
target_include_directories(test_snap_game PRIVATE ../../components/app_game_sync/include)
if(MSVC)
    target_compile_options(test_snap_game PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_snap_game PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_snap_game COMMAND test_snap_game)

add_executable(test_firewall test_firewall.c
    ../../components/app_game/app_game.c ../../components/app_game/operations.c ../../components/app_game/firewall.c
    ../../components/app_game/wires.c ../../components/app_game_sync/app_game_sync.c)
target_include_directories(test_firewall PRIVATE ../../components/app_game_sync/include)
if(MSVC)
    target_compile_options(test_firewall PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_firewall PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_firewall COMMAND test_firewall)

add_executable(test_runes test_runes.c
    ../../components/app_game/app_game.c ../../components/app_game/operations.c ../../components/app_game/firewall.c
    ../../components/app_game/wires.c ../../components/app_game_sync/app_game_sync.c)
target_include_directories(test_runes PRIVATE ../../components/app_game_sync/include)
if(MSVC)
    target_compile_options(test_runes PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_runes PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_runes COMMAND test_runes)

add_executable(test_tactile test_tactile.c
    ../../components/app_play/motion.c
    ../../components/app_game/app_game.c ../../components/app_game/operations.c ../../components/app_game/firewall.c
    ../../components/app_game/wires.c ../../components/app_game_sync/app_game_sync.c)
target_include_directories(test_tactile PRIVATE ../../components/app_game_sync/include)
if(MSVC)
    target_compile_options(test_tactile PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_tactile PRIVATE -Wall -Wextra -Werror -pedantic)
    target_link_libraries(test_tactile PRIVATE m)
endif()
add_test(NAME test_tactile COMMAND test_tactile)

add_executable(test_sync_lock test_sync_lock.c
    ../../components/app_game/app_game.c ../../components/app_game/operations.c ../../components/app_game/firewall.c
    ../../components/app_game/wires.c ../../components/app_game_sync/app_game_sync.c)
target_include_directories(test_sync_lock PRIVATE ../../components/app_game_sync/include)
if(MSVC)
    target_compile_options(test_sync_lock PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_sync_lock PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_sync_lock COMMAND test_sync_lock)

add_executable(test_maze test_maze.c ../../components/app_game/maze.c ../../components/app_game/maze_maps.c)
if(MSVC)
    target_compile_options(test_maze PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_maze PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_maze COMMAND test_maze)

add_executable(test_combo test_combo.c
    ../../components/app_game/app_game.c ../../components/app_game/operations.c ../../components/app_game/firewall.c
    ../../components/app_game/wires.c ../../components/app_game_sync/app_game_sync.c)
target_include_directories(test_combo PRIVATE ../../components/app_game_sync/include)
if(MSVC)
    target_compile_options(test_combo PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_combo PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_combo COMMAND test_combo)

add_executable(test_records test_records.c ../../components/app_game/records.c
    ../../components/app_game/app_game.c ../../components/app_game/operations.c ../../components/app_game/firewall.c
    ../../components/app_game/wires.c ../../components/app_game_sync/app_game_sync.c
    "${SNAP_LINK_DIR}/snap_link.c")
target_include_directories(test_records PRIVATE ../../components/app_game_sync/include)
if(MSVC)
    target_compile_options(test_records PRIVATE /W4 /WX /utf-8)
else()
    target_compile_options(test_records PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
add_test(NAME test_records COMMAND test_records)

target_sources(test_operations PRIVATE "${SNAP_LINK_DIR}/snap_wireless.c")
foreach(target test_records test_radio test_operations test_progress test_snap_game test_firewall test_runes test_tactile test_sync_lock test_combo)
    target_sources(${target} PRIVATE ../../components/app_game/runes.c ../../components/app_game/tactile.c
        ../../components/app_game/sync_lock.c ../../components/app_game/maze.c ../../components/app_game/maze_maps.c)
endforeach()

# The host renderer uses the same generated glyphs as the device.
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../build-host/type.inc")
    add_executable(test_render test_render.c "${SNAP_LINK_DIR}/snap_wireless.c" ../../tools/simulator/pair.c ../../components/app_game/records.c
        ../../components/app_game_sync/progress.c
        ../../components/app_game/sync_lock.c ../../components/app_game/maze.c ../../components/app_game/maze_maps.c
        ../../components/app_game_runtime/sync_view.c
        ../../components/app_game_runtime/maze_view.c
        ../../components/app_game/tactile.c
        ../../components/app_game_runtime/tactile_view.c
        ../../components/app_game/runes.c
        ../../components/app_game_runtime/rune_view.c
        ../../components/app_game/firewall.c
        ../../components/app_game_runtime/firewall_view.c
        ../../components/app_game_runtime/vent_view.c
        ../../components/app_game/app_game.c ../../components/app_game/operations.c ../../components/app_game/wires.c
        ../../components/app_game_sync/app_game_sync.c
        ../../components/app_game_runtime/paint.c
        ../../components/app_game_runtime/illustrations.c
        ../../components/app_game_runtime/screens.c
        ../../components/app_game_runtime/operations_view.c
        "${SNAP_LINK_DIR}/snap_link.c")
    if(MSVC)
        target_compile_options(test_render PRIVATE /utf-8)
    else()
        target_link_libraries(test_render PRIVATE m)
    endif()
    add_test(NAME test_render COMMAND test_render)
endif()

# Exercise the same BSP filter, presence tracker and sessions as the boards.
set(BSP_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../submodule/esp-mosaico-bsp/components")
set(APP_LINK_DIR "${CMAKE_CURRENT_LIST_DIR}/../../components/app_link")
set(SNAP_SENSOR_SOURCES
    "${APP_LINK_DIR}/snap_mag.c"
    "${BSP_DIR}/mosaico_interaction/mosaico_mag_classifier.c"
    "${BSP_DIR}/mosaico_interaction/mosaico_topology.c"
    "${BSP_DIR}/mosaico_peer_link/mosaico_peer_session.c")
add_executable(test_snap_mag test_snap_mag.c)
add_executable(test_snap_dock test_snap_dock.c "${SNAP_LINK_DIR}/snap_link.c"
    "${APP_LINK_DIR}/snap_dock.c")
foreach(target test_snap_mag test_snap_dock)
    target_sources(${target} PRIVATE ${SNAP_SENSOR_SOURCES})
    target_include_directories(${target} PRIVATE stubs "${APP_LINK_DIR}" "${SNAP_LINK_DIR}/include"
        "${BSP_DIR}/mosaico_interaction/include" "${BSP_DIR}/mosaico_peer_link/include")
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -pedantic)
    endif()
    add_test(NAME ${target} COMMAND ${target})
endforeach()
