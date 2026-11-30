add_executable(rallypoint_tests
  test_main.cpp
  test_rules_cases.cpp
  test_engine.cpp
  test_json.cpp
  test_persist.cpp
  test_export.cpp
  test_overlay_state.cpp
  test_server.cpp
  test_server_rotation.cpp
  test_event_package.cpp
)
target_link_libraries(rallypoint_tests PRIVATE rallypoint_core rallypoint_server)
target_include_directories(rallypoint_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(rallypoint_tests PRIVATE
  RP_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)
rallypoint_warnings(rallypoint_tests)

add_test(NAME rallypoint_tests COMMAND rallypoint_tests)
