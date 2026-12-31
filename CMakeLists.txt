cmake_minimum_required( VERSION 3.20 )
project( git_orbit VERSION 0.1.0 LANGUAGES C CXX )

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
    add_executable( git_orbit
        src/main.cpp
        src/workspace.cpp src/workspace.h
        src/theme.cpp src/theme.h
        src/theme_preference.cpp src/theme_preference.h
        src/checkout_switcher.cpp src/checkout_switcher.h
        src/changes_panel.cpp src/changes_panel.h
        src/history_panel.cpp src/history_panel.h
        src/history_graph.cpp src/history_graph.h
        src/files_panel.cpp src/files_panel.h
        src/panel_reader.hpp
        src/text_preview.cpp src/text_preview.h
        src/patch_preview.cpp src/patch_preview.h
        src/pretty_diff.cpp src/pretty_diff.h
        src/push_panel.cpp src/push_panel.h
        src/github_panel.cpp src/github_panel.h
        src/github_http.h
        src/console_panel.cpp src/console_panel.h
    )
    target_include_directories( git_orbit PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_link_libraries( git_orbit
        PRIVATE orbit::core
        PRIVATE motor::platform motor::application motor::tool
    )

    if( WIN32 )
        target_sources( git_orbit PRIVATE src/github_http_win32.cpp )
        target_link_libraries( git_orbit PRIVATE winhttp )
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
        target_compile_options( git_orbit PRIVATE /utf-8 )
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

    add_executable( orbit_push_tests tests/git_push_test.cpp )
    target_link_libraries( orbit_push_tests PRIVATE orbit::core )
    add_test( NAME git_push COMMAND orbit_push_tests )

    add_executable( orbit_github_tests tests/github_test.cpp )
    target_link_libraries( orbit_github_tests PRIVATE orbit::core )
    add_test( NAME github_catalog COMMAND orbit_github_tests )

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

    add_executable( orbit_theme_tests tests/theme_preference_test.cpp src/theme_preference.cpp )
    target_include_directories( orbit_theme_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
    target_link_libraries( orbit_theme_tests PRIVATE orbit::core )
    add_test( NAME theme_preference COMMAND orbit_theme_tests )

    if( GIT_ORBIT_BUILD_APP )
        add_executable( orbit_color_tests tests/theme_colors_test.cpp src/theme.cpp )
        target_include_directories( orbit_color_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" )
        target_link_libraries( orbit_color_tests PRIVATE orbit::core imgui )
        add_test( NAME theme_colors COMMAND orbit_color_tests )
    endif()

    set_tests_properties( git_status git_push github_catalog github_remotes
        git_stage git_history git_files git_submodules console_commands git_terminal PROPERTIES TIMEOUT 90 )
endif()
