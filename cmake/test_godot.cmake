cmake_minimum_required(VERSION 3.22)
if(NOT EXISTS "${godot_executable}")
    message(FATAL_ERROR "Run cmake -P cmake/fetch_godot.cmake or set ROLLBACK_GODOT_EXECUTABLE.")
endif()
if(NOT EXISTS "${library}")
    message(FATAL_ERROR "Build rollback_core before testing.")
endif()
get_filename_component(library_name "${library}" NAME)
file(MAKE_DIRECTORY "${test_dir}/addons/rollback_core/bin" "${test_dir}/.godot" "${test_dir}/tests")
file(COPY_FILE "${source_dir}/project.godot" "${test_dir}/project.godot" ONLY_IF_DIFFERENT)
file(COPY_FILE "${source_dir}/tests/rollback_core_test.gd"
    "${test_dir}/tests/rollback_core_test.gd" ONLY_IF_DIFFERENT)
file(COPY_FILE "${library}" "${test_dir}/addons/rollback_core/bin/${library_name}" ONLY_IF_DIFFERENT)
file(WRITE "${test_dir}/.godot/extension_list.cfg" "res://addons/rollback_core/rollback_core.gdextension\n")
file(WRITE "${test_dir}/addons/rollback_core/rollback_core.gdextension"
    "[configuration]\nentry_symbol = \"rollback_core_init\"\ncompatibility_minimum = \"4.5\"\n\n"
    "[libraries]\n${platform}.${arch} = \"res://addons/rollback_core/bin/${library_name}\"\n"
)

file(READ "${source_dir}/VERSION" expected_version)
string(STRIP "${expected_version}" expected_version)
execute_process(
    COMMAND "${godot_executable}" --headless --path "${test_dir}"
        --script res://tests/rollback_core_test.gd -- "${expected_version}"
    TIMEOUT 45 RESULT_VARIABLE exit_code OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr
)
set(output "${stdout}\n${stderr}")
message("${output}")
if(NOT exit_code STREQUAL "0" OR NOT output MATCHES "Rollback Core tests passed")
    message(FATAL_ERROR "Godot rollback tests did not pass (exit ${exit_code}).")
endif()
if(output MATCHES "ERROR:|leaked at exit|resources still in use at exit|runtime error:")
    message(FATAL_ERROR "Unexpected Godot or sanitizer diagnostic.")
endif()
