cmake_minimum_required( VERSION 3.20 )
set_property( DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" )
file( READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" orbit_version )
string( STRIP "${orbit_version}" orbit_version )
if( NOT orbit_version MATCHES "^(0|[1-9][0-9]*)[.](0|[1-9][0-9]*)[.](0|[1-9][0-9]*)$" )
    message( FATAL_ERROR "VERSION.txt must contain MAJOR.MINOR.PATCH without a v prefix." )
endif()
project( git_orbit VERSION "${orbit_version}" LANGUAGES C CXX )

set( CMAKE_CXX_STANDARD 20 )
set( CMAKE_CXX_STANDARD_REQUIRED ON )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin" )
set( CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin" )

option( GIT_ORBIT_BUILD_APP "Build the Motor desktop application" ON )
include( CTest )

if( NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/motor/externals/ocornut/imgui/imgui.h" )
    message( FATAL_ERROR "Initialize Motor with git submodule update --init --recursive" )
endif()

add_subdirectory( motor EXCLUDE_FROM_ALL )
add_subdirectory( lib/orbit/core )

if( GIT_ORBIT_BUILD_APP )
    set( GIT_ORBIT_GITHUB_CLIENT_ID "" CACHE STRING "Override the public GitOrbitClient ID" )
    if( NOT GIT_ORBIT_GITHUB_CLIENT_ID MATCHES "^[A-Za-z0-9._-]*$" )
        message( FATAL_ERROR "Invalid GitHub App client ID." )
    endif()
    add_executable( git_orbit
        src/main.cpp
        src/workspace.cpp src/workspace.h src/navigation.cpp
        src/theme.cpp src/theme.h
        src/typography.cpp src/typography.h
        src/theme_preference.cpp src/theme_preference.h src/preferences.hpp
        src/favorites.cpp src/favorites.h
        src/checkout_switcher.cpp src/checkout_switcher.h
        src/changes_panel.cpp src/changes_panel.h
        src/history_panel.cpp src/history_panel.h
        src/history_graph.cpp src/history_graph.h
        src/history_scene.cpp src/history_scene.h
        src/scene_view.cpp src/scene_view.h
        src/scene_camera.cpp src/scene_camera.h
        src/scene_mesh.cpp src/scene_mesh.h
        src/motor_scene.cpp src/motor_scene.h
        src/files_panel.cpp src/files_panel.h
        src/panel_reader.hpp
        src/text_preview.cpp src/text_preview.h
        src/patch_preview.cpp src/patch_preview.h
        src/pretty_diff.cpp src/pretty_diff.h
        src/push_panel.cpp src/push_panel.h
        src/github_panel.cpp src/github_panel.h
        src/github_http.h
        src/github_session.cpp src/github_session.h
        src/github_credentials.cpp src/github_credentials.h
        src/console_panel.cpp src/console_panel.h
    )
    target_include_directories( git_orbit PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_compile_definitions( git_orbit PRIVATE GIT_ORBIT_GITHUB_CLIENT_ID="${GIT_ORBIT_GITHUB_CLIENT_ID}" )
    target_link_libraries( git_orbit
        PRIVATE orbit::core
        PRIVATE motor::platform motor::application motor::tool motor::graphics motor::math
    )

    if( WIN32 )
        enable_language( RC )
        if( PROJECT_VERSION_MAJOR GREATER 65535 OR PROJECT_VERSION_MINOR GREATER 65535 OR
            PROJECT_VERSION_PATCH GREATER 65535 )
            message( FATAL_ERROR "Windows version components must be in the range 0 to 65535." )
        endif()
        configure_file( src/version.rc.in version.rc @ONLY )
        target_sources( git_orbit PRIVATE src/github_http_win32.cpp "${CMAKE_CURRENT_BINARY_DIR}/version.rc" )
        target_link_libraries( git_orbit PRIVATE winhttp advapi32 )
    else()
        find_package( CURL 7.61 REQUIRED )
        target_sources( git_orbit PRIVATE src/github_http_curl.cpp )
        target_link_libraries( git_orbit PRIVATE CURL::libcurl )
    endif()

    set_target_properties( git_orbit PROPERTIES
        OUTPUT_NAME gitOrbit
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    if( MSVC )
        target_compile_options( git_orbit PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8> )
        target_link_options( git_orbit PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup )
    endif()
    set_property( DIRECTORY PROPERTY VS_STARTUP_PROJECT git_orbit )
endif()

if( BUILD_TESTING )
    add_executable( orbit_tests tests/repositories_test.cpp )
    target_link_libraries( orbit_tests PRIVATE orbit::core )
    add_test( NAME repository_scan COMMAND orbit_tests )

    add_executable( orbit_status_tests tests/git_status_test.cpp )
    target_link_libraries( orbit_status_tests PRIVATE orbit::core )
    add_test( NAME git_status COMMAND orbit_status_tests )

    add_executable( orbit_pull_tests tests/git_pull_test.cpp )
    target_link_libraries( orbit_pull_tests PRIVATE orbit::core )
    add_test( NAME git_pull COMMAND orbit_pull_tests )

    add_executable( orbit_push_tests tests/git_push_test.cpp )
    target_link_libraries( orbit_push_tests PRIVATE orbit::core )
    add_test( NAME git_push COMMAND orbit_push_tests )

    add_executable( orbit_github_tests tests/github_test.cpp )
    target_link_libraries( orbit_github_tests PRIVATE orbit::core )
    add_test( NAME github_catalog COMMAND orbit_github_tests )

    add_executable( orbit_github_device_tests tests/github_device_test.cpp )
    target_link_libraries( orbit_github_device_tests PRIVATE orbit::core )
    add_test( NAME github_device COMMAND orbit_github_device_tests )

    add_executable( orbit_github_session_tests tests/github_session_test.cpp src/github_session.cpp )
    target_include_directories( orbit_github_session_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_link_libraries( orbit_github_session_tests PRIVATE orbit::core )
    add_test( NAME github_session COMMAND orbit_github_session_tests )

    add_executable( orbit_github_credentials_tests tests/github_credentials_test.cpp src/github_credentials.cpp )
    target_include_directories( orbit_github_credentials_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_link_libraries( orbit_github_credentials_tests PRIVATE orbit::core )
    if( WIN32 )
        target_link_libraries( orbit_github_credentials_tests PRIVATE advapi32 )
    endif()
    add_test( NAME github_credentials COMMAND orbit_github_credentials_tests )
    set_tests_properties( github_credentials PROPERTIES SKIP_RETURN_CODE 77 )

    add_executable( orbit_remote_tests tests/github_remotes_test.cpp )
    target_link_libraries( orbit_remote_tests PRIVATE orbit::core )
    add_test( NAME github_remotes COMMAND orbit_remote_tests )

    add_executable( orbit_stage_tests tests/git_stage_test.cpp )
    target_link_libraries( orbit_stage_tests PRIVATE orbit::core )
    add_test( NAME git_stage COMMAND orbit_stage_tests )

    add_executable( orbit_history_tests tests/history_test.cpp )
    target_link_libraries( orbit_history_tests PRIVATE orbit::core )
    add_test( NAME git_history COMMAND orbit_history_tests )

    add_executable( orbit_graph_tests tests/graph_layout_test.cpp )
    target_link_libraries( orbit_graph_tests PRIVATE orbit::core )
    add_test( NAME graph_layout COMMAND orbit_graph_tests )

    add_executable( orbit_scene_tests tests/scene_test.cpp src/scene_camera.cpp
        src/scene_mesh.cpp src/history_scene.cpp )
    target_include_directories( orbit_scene_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_link_libraries( orbit_scene_tests PRIVATE orbit::core motor::math )
    add_test( NAME history_scene COMMAND orbit_scene_tests )

    add_executable( orbit_files_tests tests/files_test.cpp )
    target_link_libraries( orbit_files_tests PRIVATE orbit::core )
    add_test( NAME git_files COMMAND orbit_files_tests )

    add_executable( orbit_submodules_tests tests/submodules_test.cpp )
    target_link_libraries( orbit_submodules_tests PRIVATE orbit::core )
    add_test( NAME git_submodules COMMAND orbit_submodules_tests )

    add_executable( orbit_console_tests tests/console_test.cpp )
    target_link_libraries( orbit_console_tests PRIVATE orbit::core )
    add_test( NAME console_commands COMMAND orbit_console_tests )

    add_executable( orbit_terminal_tests tests/terminal_test.cpp )
    target_link_libraries( orbit_terminal_tests PRIVATE orbit::core )
    add_test( NAME git_terminal COMMAND orbit_terminal_tests )

    add_executable( orbit_pretty_tests tests/pretty_diff_test.cpp src/pretty_diff.cpp )
    target_include_directories( orbit_pretty_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_link_libraries( orbit_pretty_tests PRIVATE orbit::core )
    add_test( NAME pretty_diff COMMAND orbit_pretty_tests )

    add_executable( orbit_favorites_tests tests/favorites_test.cpp src/favorites.cpp )
    target_include_directories( orbit_favorites_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_link_libraries( orbit_favorites_tests PRIVATE orbit::core )
    add_test( NAME favorites COMMAND orbit_favorites_tests )

    add_executable( orbit_theme_tests tests/theme_preference_test.cpp src/theme_preference.cpp )
    target_include_directories( orbit_theme_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_link_libraries( orbit_theme_tests PRIVATE orbit::core )
    add_test( NAME theme_preference COMMAND orbit_theme_tests )

    if( GIT_ORBIT_BUILD_APP )
        add_executable( orbit_typography_tests tests/typography_test.cpp src/typography.cpp )
        target_include_directories( orbit_typography_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
        target_link_libraries( orbit_typography_tests PRIVATE orbit::core imgui )
        add_test( NAME typography COMMAND orbit_typography_tests )

        add_executable( orbit_color_tests tests/theme_colors_test.cpp src/theme.cpp )
        target_include_directories( orbit_color_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
        target_link_libraries( orbit_color_tests PRIVATE orbit::core imgui )
        add_test( NAME theme_colors COMMAND orbit_color_tests )
    endif()

    set_tests_properties( git_status git_pull git_push github_catalog github_device github_session github_credentials github_remotes
        git_stage git_history git_files git_submodules console_commands git_terminal PROPERTIES TIMEOUT 90 )
endif()
