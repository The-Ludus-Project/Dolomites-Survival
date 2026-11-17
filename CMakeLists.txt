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
    FoundationParsingJson FoundationTime GameplayCamera GraphicsRenderer GraphicsText Input PhysicsCollision Platform Resources SceneCook Text)
set(dolomites_ludus_revision "cbd847a7cf90e3301be169186d75d43cba7572ec")
if(NOT Ludus_SOURCE_REVISION STREQUAL dolomites_ludus_revision
   OR NOT Ludus_BUILD_FLAVOR STREQUAL "Development"
   OR NOT Ludus_TARGET_TRIPLE STREQUAL "arm64-apple-darwin")
    message(FATAL_ERROR
        "Select the arm64 macOS Development Ludus SDK at ${dolomites_ludus_revision}. "
        "Found ${Ludus_SOURCE_REVISION} (${Ludus_TARGET_TRIPLE}, ${Ludus_BUILD_FLAVOR}).")
endif()

add_library(dolomites_room STATIC src/room.cpp src/terrain.cpp src/trail.cpp src/trail_world.cpp)
target_link_libraries(dolomites_room PUBLIC Ludus::GameplayCamera Ludus::PhysicsCollision
    PRIVATE Ludus::FoundationParsingJson Ludus::Resources Ludus::SceneCook)
target_compile_options(dolomites_room PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions)

add_executable(Dolomites_Survival MACOSX_BUNDLE src/main.mm src/presentation.cpp)
set_target_properties(Dolomites_Survival PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Dolomites Survival"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.ludus.dolomites-survival")
set(trail_world_files authoring/trail.world.json authoring/trail.runtime.json)
set(trail_catalog assets/catalog.json)
set(shutter_gust assets/audio/shutter-gust.wav)
set_source_files_properties(${shutter_gust} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
file(GLOB trail_artifacts CONFIGURE_DEPENDS assets/objects/*.bin)
set_source_files_properties(${trail_world_files} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/authoring")
set_source_files_properties(${trail_catalog} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/assets")
set_source_files_properties(${trail_artifacts} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/assets/objects")
target_sources(Dolomites_Survival PRIVATE ${trail_world_files} ${trail_catalog} ${trail_artifacts} ${shutter_gust})
target_link_libraries(Dolomites_Survival PRIVATE dolomites_room
    Ludus::FoundationTime Ludus::GraphicsRenderer Ludus::GraphicsText Ludus::Input Ludus::Platform Ludus::Text
    "-framework AppKit" "-framework CoreGraphics")
target_compile_options(Dolomites_Survival PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions
    "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
# The renderer recipes use ludus_compile_shader and need the pinned Slang compiler.
ludus_compile_renderer_shaders(TARGET Dolomites_Survival SHADERS
    renderer_flat renderer_composite renderer_material renderer_overlay)

include(CTest)
if(BUILD_TESTING)
    add_executable(dolomites_room_tests tests/room_tests.cpp)
    target_link_libraries(dolomites_room_tests PRIVATE dolomites_room)
    target_compile_options(dolomites_room_tests PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions)
    add_test(NAME dolomites_room COMMAND dolomites_room_tests)
    add_executable(dolomites_trail_tests tests/trail_tests.cpp)
    target_link_libraries(dolomites_trail_tests PRIVATE dolomites_room)
    target_compile_options(dolomites_trail_tests PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions)
    add_test(NAME dolomites_trail COMMAND dolomites_trail_tests "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME dolomites_world_ledge
        COMMAND "${CMAKE_COMMAND}"
            "-Dsource=${CMAKE_CURRENT_SOURCE_DIR}"
            "-Dfixture=${CMAKE_CURRENT_BINARY_DIR}/moved-trail-fixture"
            "-Dtest=$<TARGET_FILE:dolomites_trail_tests>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/move_ledge.cmake")
endif()
