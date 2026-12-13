cmake_minimum_required(VERSION 3.22)
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Build the Apple Silicon extension")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment target")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" rollback_version)
string(STRIP "${rollback_version}" rollback_version)
if(NOT rollback_version MATCHES "^([0-9]+[.][0-9]+[.][0-9]+)(-[0-9A-Za-z]+([.-][0-9A-Za-z]+)*)?$")
    message(FATAL_ERROR "VERSION must be MAJOR.MINOR.PATCH with an optional prerelease suffix.")
endif()
project(rollback_core VERSION "${CMAKE_MATCH_1}" LANGUAGES CXX)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    if(NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64" OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
        message(FATAL_ERROR "macOS builds require an Apple Silicon host and arm64 target.")
    endif()
elseif(NOT (CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "Windows")
       OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    message(FATAL_ERROR "Rollback Core supports Apple Silicon macOS and x86_64 Linux and Windows.")
endif()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/godot-cpp/CMakeLists.txt")
    message(FATAL_ERROR "Run git submodule update --init before configuring.")
endif()

set(GODOTCPP_TARGET "template_debug" CACHE STRING "Godot build target")
set_property(CACHE GODOTCPP_TARGET PROPERTY STRINGS template_debug template_release)
if(NOT GODOTCPP_TARGET MATCHES "^template_(debug|release)$")
    message(FATAL_ERROR "Use GODOTCPP_TARGET=template_debug or template_release.")
endif()
set(GODOTCPP_BUILD_PROFILE "${CMAKE_CURRENT_SOURCE_DIR}/build_profile.json"
    CACHE FILEPATH "Godot binding profile")
add_subdirectory(godot-cpp EXCLUDE_FROM_ALL)

add_library(rollback_core SHARED
    src/register_types.cpp
    src/rollback_session.cpp
)
target_compile_features(rollback_core PRIVATE cxx_std_17)
target_compile_definitions(rollback_core PRIVATE ROLLBACK_RELEASE_VERSION="${rollback_version}")
target_link_libraries(rollback_core PRIVATE godot::cpp)
get_target_property(godot_suffix godot-cpp GODOTCPP_SUFFIX)
get_target_property(godot_platform godot-cpp GODOTCPP_PLATFORM)
get_target_property(godot_arch godot-cpp GODOTCPP_ARCH)
set_target_properties(rollback_core PROPERTIES
    CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    PREFIX "lib"
    OUTPUT_NAME "rollback_core${godot_suffix}"
)
option(ROLLBACK_UBSAN "Check undefined behavior in the extension" OFF)
if(ROLLBACK_UBSAN)
    if(NOT (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang"))
        message(FATAL_ERROR "ROLLBACK_UBSAN requires GCC or Clang on Linux.")
    endif()
    target_compile_options(rollback_core PRIVATE -fsanitize=undefined -fno-sanitize-recover=undefined)
    target_link_options(rollback_core PRIVATE -fsanitize=undefined)
endif()

install(TARGETS rollback_core
    LIBRARY DESTINATION addons/rollback_core/bin
    RUNTIME DESTINATION addons/rollback_core/bin
)
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION .)
configure_file(cmake/install_manifest.cmake.in install_manifest.cmake @ONLY)
install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/install_manifest.cmake")

include(CTest)
if(BUILD_TESTING)
    include(cmake/godot_distribution.cmake)
    set(ROLLBACK_GODOT_EXECUTABLE "${rollback_godot_executable}" CACHE FILEPATH "Godot test executable")
    add_test(NAME godot_rollback_core COMMAND "${CMAKE_COMMAND}"
        "-Dsource_dir=${CMAKE_CURRENT_SOURCE_DIR}"
        "-Dtest_dir=${CMAKE_CURRENT_BINARY_DIR}/test-project"
        "-Dgodot_executable=${ROLLBACK_GODOT_EXECUTABLE}"
        "-Dplatform=${godot_platform}"
        "-Darch=${godot_arch}"
        "-Dlibrary=$<TARGET_FILE:rollback_core>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/test_godot.cmake"
    )
    set_tests_properties(godot_rollback_core PROPERTIES TIMEOUT 60)
endif()
