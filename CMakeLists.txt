cmake_minimum_required(VERSION 3.22...3.30)

# The OBS plugin (dock, hotkeys, later the overlay server) needs libobs,
# obs-frontend-api and Qt 6. When ON, the obs-plugintemplate scripts in cmake/
# download the pinned OBS 30.0.2 sources + obs-deps + Qt 6 into .deps/ (see
# buildspec.json). The core and its tests build without any of that.
option(RALLYPOINT_BUILD_PLUGIN "Build the OBS plugin module (downloads OBS deps)" OFF)
option(RALLYPOINT_BUILD_TESTS "Build the doctest unit tests" ON)

if(RALLYPOINT_BUILD_PLUGIN)
  include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)
  project(${_name} VERSION ${_version} LANGUAGES C CXX)
  include(compilerconfig)
  include(defaults)
  include(helpers)
else()
  project(obs-rallypoint VERSION 0.1.0 LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()
set(CMAKE_CXX_EXTENSIONS OFF)

# /W4 (MSVC) or -Wall -Wextra for our code only. Headers included with <...>
# (Qt, OBS, doctest) are treated as external and don't produce warnings.
function(rallypoint_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /permissive- /utf-8 /external:anglebrackets /external:W0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
  endif()
endfunction()

# --- QR Code generator (Nayuki, MIT) for the phone-scoring URL. Third-party: no /WX.
add_library(qrcodegen STATIC third_party/qrcodegen/qrcodegen.cpp third_party/qrcodegen/qrcodegen.hpp)
target_include_directories(qrcodegen SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/qrcodegen)
set_target_properties(qrcodegen PROPERTIES POSITION_INDEPENDENT_CODE ON COMPILE_WARNING_AS_ERROR OFF)

# --- Core: engine, model, persistence. Pure C++17: no Qt, no OBS. ---------------
add_library(rallypoint_core STATIC
  src/core/types.hpp
  src/core/rules.cpp
  src/core/match_engine.hpp
  src/core/match_engine.cpp
  src/model/json.hpp
  src/model/json.cpp
  src/model/event.hpp
  src/model/event.cpp
  src/model/serialize.hpp
  src/model/serialize.cpp
  src/model/log_export.hpp
  src/model/log_export.cpp
  src/model/overlay_state.hpp
  src/model/overlay_state.cpp
  src/model/qr.hpp
  src/model/qr.cpp
  src/persist/file_io.hpp
  src/persist/file_io.cpp
  src/persist/autosaver.hpp
  src/persist/autosaver.cpp
  src/persist/session.hpp
  src/persist/session.cpp
  src/persist/event_package.hpp
  src/persist/event_package.cpp
)
target_include_directories(rallypoint_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
find_package(Threads REQUIRED)
target_link_libraries(rallypoint_core PUBLIC Threads::Threads PRIVATE qrcodegen)
set_target_properties(rallypoint_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
rallypoint_warnings(rallypoint_core)

# --- Server: HTTP + WebSocket on IXWebSocket (BSD-3-Clause, third_party/ixwebsocket).
# Localhost/LAN only, so no TLS; no zlib either (state messages are < 4 KB).
set(USE_TLS OFF CACHE BOOL "" FORCE)
set(USE_ZLIB OFF CACHE BOOL "" FORCE)
set(IXWEBSOCKET_INSTALL OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/ixwebsocket EXCLUDE_FROM_ALL)
# Third-party code: our /W4 /WX rule doesn't apply (the plugin template turns
# warnings-as-errors on globally).
set_target_properties(ixwebsocket PROPERTIES POSITION_INDEPENDENT_CODE ON COMPILE_WARNING_AS_ERROR OFF)
if(MSVC)
  target_compile_options(ixwebsocket PRIVATE /W0)
endif()

add_library(rallypoint_server STATIC
  src/server/overlay_server.hpp
  src/server/overlay_server.cpp
)
target_link_libraries(rallypoint_server PUBLIC rallypoint_core ixwebsocket::ixwebsocket)
target_include_directories(rallypoint_server SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ixwebsocket)
rallypoint_warnings(rallypoint_server)

if(RALLYPOINT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# --- OBS plugin module ------------------------------------------------------------
if(RALLYPOINT_BUILD_PLUGIN)
  add_library(${CMAKE_PROJECT_NAME} MODULE)

  find_package(libobs REQUIRED)
  find_package(obs-frontend-api REQUIRED)
  find_qt(COMPONENTS Widgets Core Network)

  target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    src/obs/plugin_main.cpp
    src/obs/controller.hpp
    src/obs/controller.cpp
    src/obs/hotkeys.hpp
    src/obs/hotkeys.cpp
    src/obs/scoreboard_source.hpp
    src/obs/scoreboard_source.cpp
    src/obs/vendor.hpp
    src/obs/vendor.cpp
    src/obs/strings.hpp
    src/ui/style.hpp
    src/ui/style.cpp
    src/ui/widgets.hpp
    src/ui/widgets.cpp
    src/ui/team_card.hpp
    src/ui/team_card.cpp
    src/ui/editors.hpp
    src/ui/editors.cpp
    src/ui/score_dock.hpp
    src/ui/score_dock.cpp
    src/ui/queue_dialog.hpp
    src/ui/queue_dialog.cpp
    src/ui/setup_dialog.hpp
    src/ui/setup_dialog.cpp
    src/ui/about_dialog.hpp
    src/ui/about_dialog.cpp
  )
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  # obs-websocket-api.h (GPL-2.0-or-later, from obs-websocket 5.3.3): header-only vendor API.
  target_include_directories(${CMAKE_PROJECT_NAME} SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/obs-websocket)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE
    rallypoint_server rallypoint_core OBS::libobs OBS::obs-frontend-api Qt::Core Qt::Widgets Qt::Network)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE PLUGIN_VERSION="${PLUGIN_VERSION}")
  set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES AUTOMOC ON AUTOUIC OFF AUTORCC OFF)
  rallypoint_warnings(${CMAKE_PROJECT_NAME})

  set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
endif()
