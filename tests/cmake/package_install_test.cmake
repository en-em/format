if(NOT DEFINED SOURCE_DIR OR NOT DEFINED BINARY_DIR OR NOT DEFINED GENERATOR)
    message(FATAL_ERROR "Missing package-install test configuration")
endif()

set(stage_dir "${BINARY_DIR}/format-package-stage")
set(consumer_build_dir "${BINARY_DIR}/format-package-consumer")

file(REMOVE_RECURSE "${stage_dir}" "${consumer_build_dir}")

execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BINARY_DIR}"
        --prefix "${stage_dir}"
        --config "${CONFIG}"
    RESULT_VARIABLE install_result
)
if(NOT install_result EQUAL 0)
    message(FATAL_ERROR "Installing format to the staging prefix failed")
endif()

set(configure_command
    "${CMAKE_COMMAND}"
    -S "${SOURCE_DIR}/tests/cmake/package_consumer"
    -B "${consumer_build_dir}"
    -G "${GENERATOR}"
    "-DCMAKE_PREFIX_PATH=${stage_dir}"
)
if(DEFINED GENERATOR_PLATFORM AND NOT GENERATOR_PLATFORM STREQUAL "")
    list(APPEND configure_command -A "${GENERATOR_PLATFORM}")
endif()
if(DEFINED GENERATOR_TOOLSET AND NOT GENERATOR_TOOLSET STREQUAL "")
    list(APPEND configure_command -T "${GENERATOR_TOOLSET}")
endif()
if(DEFINED CONFIG AND NOT CONFIG STREQUAL "")
    list(APPEND configure_command "-DCMAKE_BUILD_TYPE=${CONFIG}")
endif()

execute_process(
    COMMAND ${configure_command}
    RESULT_VARIABLE configure_result
)
if(NOT configure_result EQUAL 0)
    message(FATAL_ERROR "Configuring the downstream format consumer failed")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${consumer_build_dir}" --config "${CONFIG}"
    RESULT_VARIABLE build_result
)
if(NOT build_result EQUAL 0)
    message(FATAL_ERROR "Building the downstream format consumer failed")
endif()
