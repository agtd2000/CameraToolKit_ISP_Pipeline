# =============================================================================
# CameraToolKit ISP Pipeline
# Industrial camera image signal processing pipeline module.
# Bit-depth agnostic, thread-safe, with memory pool + double buffering.
# =============================================================================
cmake_minimum_required(VERSION 3.20)

# Use the toolchain-provided vcpkg toolchain file (CMAKE_TOOLCHAIN_FILE).
project(CameraToolKitPipeline LANGUAGES CXX VERSION 1.0.0)

# ---------------------------------------------------------------------------
# Global settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Use folders for IDE grouping
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# Output to one bin dir
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

if(MSVC)
    add_compile_options(/W4 /permissive- /Zc:__cplusplus /utf-8)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    add_compile_options(/EHsc)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Dependencies (provided via vcpkg toolchain)
# ---------------------------------------------------------------------------
find_package(OpenCV REQUIRED)
find_package(wxWidgets COMPONENTS core base aui adv REQUIRED)
find_package(tomlplusplus CONFIG REQUIRED)
find_package(OpenMP REQUIRED)
find_package(GTest CONFIG REQUIRED)

include(${wxWidgets_USE_FILE})

# ---------------------------------------------------------------------------
# Library: isp_core  (algorithms + pipeline, no GUI)
# ---------------------------------------------------------------------------
add_library(isp_core STATIC
    src/utils/logger.cpp
    src/utils/image_io.cpp
    src/utils/debug_dump.cpp
    src/core/bit_depth.cpp
    src/core/image_buffer_pool.cpp
    src/core/image_node.cpp
    src/core/pipeline.cpp
    src/config/calibration_data.cpp
    src/config/session_config.cpp
    src/config/toml_io.cpp
    src/calib/scm_calib.cpp
    src/calib/lsc_calib.cpp
    src/calib/dpc_calib.cpp
    src/nodes/ob_node.cpp
    src/nodes/dpc_node.cpp
    src/nodes/lsc_node.cpp
    src/nodes/denoise_node.cpp
    src/nodes/demosaic_node.cpp
    src/nodes/white_balance_node.cpp
    src/nodes/ccm_node.cpp
    src/nodes/tone_mapping_node.cpp
    src/nodes/gamma_node.cpp
)
target_include_directories(isp_core PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(isp_core PUBLIC
    ${OpenCV_LIBS}
    tomlplusplus::tomlplusplus
    OpenMP::OpenMP_CXX
)

# ---------------------------------------------------------------------------
# Application: isp_app (wxWidgets GUI)
# ---------------------------------------------------------------------------
add_executable(isp_app WIN32
    src/main.cpp
    src/ui/main_frame.cpp
    src/ui/pipeline_panel.cpp
    src/ui/node_list_panel.cpp
    src/ui/node_property_panel.cpp
    src/ui/status_dashboard.cpp
    src/ui/image_view_panel.cpp
    src/ui/histogram_panel.cpp
    src/ui/worker_thread.cpp
    src/ui/node_run_dialog.cpp
    src/logo/app_icon.rc
)
target_link_libraries(isp_app PRIVATE
    isp_core
    ${wxWidgets_LIBRARIES}
)


# ---------------------------------------------------------------------------
# Headless runner: isp_run (no GUI, runs pipeline from TOML config + raw image)
# ---------------------------------------------------------------------------
add_executable(isp_run
    src/run_main.cpp
)
target_link_libraries(isp_run PRIVATE isp_core)

# ---------------------------------------------------------------------------
# Calibration tool: scm_calib (EMVA 1288 SCM + LSC + DPC from dark/bright stacks)
# ---------------------------------------------------------------------------
add_executable(scm_calib
    src/scm_calib_main.cpp
)
target_link_libraries(scm_calib PRIVATE isp_core)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
enable_testing()
add_subdirectory(tests)

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
install(TARGETS isp_core isp_app isp_run scm_calib
        RUNTIME DESTINATION bin
        ARCHIVE DESTINATION lib
        LIBRARY DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)
