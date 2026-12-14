cmake_minimum_required(VERSION 3.29)
# Ludus project setup supplies the C++ driver and its libc++ flags. Use the same
# toolchain for the small Cocoa adapter in a fresh build.
if(DEFINED CMAKE_CXX_COMPILER AND NOT DEFINED CMAKE_OBJCXX_COMPILER)
    set(CMAKE_OBJCXX_COMPILER "${CMAKE_CXX_COMPILER}")
endif()
set(CMAKE_OBJCXX_FLAGS_INIT "${CMAKE_CXX_FLAGS}")
project(DolomitesSurvival LANGUAGES CXX OBJCXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OBJCXX_STANDARD 23)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_EXTENSIONS OFF)

find_package(Ludus 0.1.0 EXACT CONFIG REQUIRED COMPONENTS
    FoundationParsingJson FoundationStrings FoundationTime GameplayCamera GameplayWorld GraphicsRenderer GraphicsText Input PhysicsCollision Platform Resources SceneCook Text)
# The engine revision is the CI pin, so the Editor's Move CI pin (or
# `ludus project ci pin`) moves this check with it.
set(dolomites_ludus_pin "${CMAKE_CURRENT_SOURCE_DIR}/config/ludus-tools-revision.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${dolomites_ludus_pin}")
file(READ "${dolomites_ludus_pin}" dolomites_ludus_revision LIMIT 128)
string(STRIP "${dolomites_ludus_revision}" dolomites_ludus_revision)
if(NOT Ludus_SOURCE_REVISION STREQUAL dolomites_ludus_revision
   OR NOT Ludus_BUILD_FLAVOR STREQUAL "Development"
   OR NOT Ludus_TARGET_TRIPLE STREQUAL "arm64-apple-darwin")
    message(FATAL_ERROR
        "Select the arm64 macOS Development Ludus SDK at ${dolomites_ludus_revision} "
        "(config/ludus-tools-revision.txt). Found ${Ludus_SOURCE_REVISION} "
        "(${Ludus_TARGET_TRIPLE}, ${Ludus_BUILD_FLAVOR}). To build with the found engine, move the pin: "
        "ludus project ci pin . --tools-ref ${Ludus_SOURCE_REVISION}")
endif()

add_library(dolomites_room STATIC src/room.cpp src/terrain.cpp src/trail.cpp src/girl.cpp src/recovery.cpp src/chapter_report.cpp src/trail_world.cpp)
target_link_libraries(dolomites_room PUBLIC Ludus::FoundationStrings Ludus::GameplayCamera Ludus::GraphicsRenderer Ludus::PhysicsCollision
    PRIVATE Ludus::FoundationParsingJson Ludus::GameplayWorld Ludus::Resources Ludus::SceneCook)
target_compile_options(dolomites_room PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions)

add_executable(Dolomites_Survival MACOSX_BUNDLE src/main.mm src/presentation.cpp)
set_target_properties(Dolomites_Survival PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Dolomites Survival"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.ludus.dolomites-survival")
set(trail_world_files authoring/trail.world.json authoring/trail.runtime.json)
set(trail_catalog assets/catalog.json)
set(terrain_credits assets/terrain/LICENSE.txt)
set_source_files_properties(${terrain_credits} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/assets/terrain")
set(shutter_gust assets/audio/shutter-gust.wav)
set_source_files_properties(${shutter_gust} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
file(GLOB trail_artifacts CONFIGURE_DEPENDS assets/objects/*.bin)
set_source_files_properties(${trail_world_files} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/authoring")
set_source_files_properties(${trail_catalog} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/assets")
set_source_files_properties(${trail_artifacts} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/assets/objects")
target_sources(Dolomites_Survival PRIVATE ${terrain_credits} ${trail_world_files} ${trail_catalog} ${trail_artifacts} ${shutter_gust})
target_link_libraries(Dolomites_Survival PRIVATE dolomites_room
    Ludus::FoundationTime Ludus::GraphicsRenderer Ludus::GraphicsText Ludus::Input Ludus::Platform Ludus::Text
    "-framework AppKit" "-framework CoreGraphics")
target_compile_options(Dolomites_Survival PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions
    "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
# The renderer recipes use ludus_compile_shader and need the pinned Slang compiler.
ludus_compile_renderer_shaders(TARGET Dolomites_Survival SHADERS
    renderer_flat renderer_composite renderer_overlay)
cmake_path(GET Ludus_SDK_MANIFEST PARENT_PATH ludus_content_directory)
set(ludus_default_graph "${ludus_content_directory}/render-graphs/default")
set(trail_graph_source "${CMAKE_CURRENT_BINARY_DIR}/trail-graph-source")
file(GLOB ludus_default_graph_shaders CONFIGURE_DEPENDS
    RELATIVE "${ludus_default_graph}" "${ludus_default_graph}/main_shaders/*")
foreach(asset IN ITEMS main.lushader.json rasterize.lurender.json ${ludus_default_graph_shaders})
    configure_file("${ludus_default_graph}/${asset}" "${trail_graph_source}/${asset}" COPYONLY)
endforeach()
# Keep the SDK graph and its shader recipes. Set the game's baseline display exposure for physical daylight.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ludus_default_graph}/main.lurender.json")
file(READ "${ludus_default_graph}/main.lurender.json" trail_graph)
string(JSON configuration GET "${trail_graph}" configurations 0 id)
string(JSON node_kind GET "${trail_graph}" configurations 0 nodes 5 kind)
if(NOT configuration STREQUAL "Default" OR NOT node_kind STREQUAL "ToneMap")
    message(FATAL_ERROR "Review the daylight exposure in the pinned SDK's default render graph.")
endif()
string(JSON trail_graph SET "${trail_graph}" configurations 0 nodes 5 exposure 0.01)
file(CONFIGURE OUTPUT "${trail_graph_source}/main.lurender.json" CONTENT "${trail_graph}\n" @ONLY)
ludus_compile_render_graph(TARGET Dolomites_Survival NAME trail_raster
    MANIFEST "${trail_graph_source}/main.lushader.json"
    RUNTIME_PACKAGE)
# Mark the generated package for copying into the app alongside the World it renders.
set_source_files_properties("${trail_raster_RUNTIME_PACKAGE}" PROPERTIES
    GENERATED TRUE MACOSX_PACKAGE_LOCATION "Resources")
target_sources(Dolomites_Survival PRIVATE "${trail_raster_RUNTIME_PACKAGE}")

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME dolomites_vegetation COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/vegetation_tests.py")
    add_executable(dolomites_room_tests tests/room_tests.cpp)
    target_link_libraries(dolomites_room_tests PRIVATE dolomites_room)
    target_compile_options(dolomites_room_tests PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions)
    add_test(NAME dolomites_room COMMAND dolomites_room_tests)
    add_executable(dolomites_trail_tests tests/trail_tests.cpp)
    target_link_libraries(dolomites_trail_tests PRIVATE dolomites_room)
    target_compile_options(dolomites_trail_tests PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions)
    add_test(NAME dolomites_trail COMMAND dolomites_trail_tests "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME dolomites_summit
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/summit.py"
            "$<TARGET_FILE:dolomites_trail_tests>")
    add_test(NAME dolomites_ledge_preview
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/prepare_blocked_ledge.py"
            "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/blocked-ledge-fixture"
            --test "$<TARGET_FILE:dolomites_trail_tests>")
    add_test(NAME dolomites_recovery COMMAND dolomites_trail_tests --recovery "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME dolomites_girl COMMAND dolomites_trail_tests --girl "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME dolomites_girl_reset COMMAND dolomites_trail_tests --girl-reset "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME dolomites_girl_blocked
        COMMAND "${CMAKE_COMMAND}"
            "-Dsource=${CMAKE_CURRENT_SOURCE_DIR}"
            "-Dfixture=${CMAKE_CURRENT_BINARY_DIR}/blocked-girl-fixture"
            "-Dtest=$<TARGET_FILE:dolomites_trail_tests>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/block_girl.cmake")
    add_test(NAME dolomites_world_ledge
        COMMAND "${CMAKE_COMMAND}"
            "-Dsource=${CMAKE_CURRENT_SOURCE_DIR}"
            "-Dfixture=${CMAKE_CURRENT_BINARY_DIR}/moved-trail-fixture"
            "-Dtest=$<TARGET_FILE:dolomites_trail_tests>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/move_ledge.cmake")
    add_test(NAME dolomites_world_chapter
        COMMAND "${CMAKE_COMMAND}"
            "-Dsource=${CMAKE_CURRENT_SOURCE_DIR}"
            "-Dfixture=${CMAKE_CURRENT_BINARY_DIR}/moved-chapter-fixture"
            "-Dtest=$<TARGET_FILE:dolomites_trail_tests>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/move_chapter.cmake")
    add_test(NAME dolomites_world_lighting
        COMMAND "${CMAKE_COMMAND}"
            "-Dsource=${CMAKE_CURRENT_SOURCE_DIR}"
            "-Dfixture=${CMAKE_CURRENT_BINARY_DIR}/night-trail-fixture"
            "-Dtest=$<TARGET_FILE:dolomites_trail_tests>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/change_lighting.cmake")
endif()
