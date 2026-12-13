cmake_minimum_required(VERSION 3.22)
include("${CMAKE_CURRENT_LIST_DIR}/godot_distribution.cmake")

set(archive "${rollback_godot_dir}/${rollback_godot_name}.zip")
set(base "https://github.com/godotengine/godot-builds/releases/download/${rollback_godot_version}-stable")
file(MAKE_DIRECTORY "${rollback_godot_dir}")
file(DOWNLOAD "${base}/${rollback_godot_name}.zip" "${archive}"
    EXPECTED_HASH "SHA256=${rollback_godot_digest}"
    TLS_VERIFY ON TIMEOUT 45
)
file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${rollback_godot_dir}")
if(NOT EXISTS "${rollback_godot_executable}")
    message(FATAL_ERROR "Godot executable not present in the verified archive.")
endif()
if(NOT CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
    file(CHMOD "${rollback_godot_executable}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
        GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
endif()
