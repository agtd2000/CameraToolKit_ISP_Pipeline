# =============================================================================
# tests/CMakeLists.txt - GoogleTest 测试体系
# 单元测试 (unit/) + 集成测试 (integration/)，链接 GTest::gtest_main + isp_core
# 文档第 32 章测试规范
# =============================================================================

# ---------------------------------------------------------------------------
# 单元测试清单: 每个文件一个可执行文件
# ---------------------------------------------------------------------------
set(UNIT_TESTS
    test_ob
    test_dpc
    test_ccm
    test_gamma
    test_wb
    test_tone_mapping
    test_demosaic
    test_scm_calib
)

foreach(t ${UNIT_TESTS})
    add_executable(${t} unit/${t}.cpp)
    target_link_libraries(${t} PRIVATE GTest::gtest_main isp_core)
    target_include_directories(${t} PRIVATE ${CMAKE_SOURCE_DIR}/include)
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# ---------------------------------------------------------------------------
# 集成测试清单
# ---------------------------------------------------------------------------
set(INTEGRATION_TESTS
    test_pipeline
    test_concurrency
)

foreach(t ${INTEGRATION_TESTS})
    add_executable(${t} integration/${t}.cpp)
    target_link_libraries(${t} PRIVATE GTest::gtest_main isp_core)
    target_include_directories(${t} PRIVATE ${CMAKE_SOURCE_DIR}/include)
    add_test(NAME ${t} COMMAND ${t})
endforeach()
