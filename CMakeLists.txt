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
        src/workspace_catalog.cpp src/workspace_catalog.h
        src/workspace_dialog.cpp src/workspace_dialog.h
        src/theme.cpp src/theme.h
        src/typography.cpp src/typography.h
        src/theme_preference.cpp src/theme_preference.h src/preferences.hpp
        src/favorites.cpp src/favorites.h
        src/checkout_switcher.cpp src/checkout_switcher.h
        src/changes_panel.cpp src/changes_panel.h src/commit_destination.hpp
        src/head_recovery.cpp src/head_recovery.h
        src/history_panel.cpp src/history_panel.h
        src/history_graph.cpp src/history_graph.h
        src/history_scene.cpp src/history_scene.h
        src/scene_view.cpp src/scene_view.h
        src/scene_camera.cpp src/scene_camera.h
        src/scene_mesh.cpp src/scene_mesh.h
        src/motor_scene.cpp src/motor_scene.h
        src/branches_panel.cpp src/branches_panel.h
        src/files_panel.cpp src/files_panel.h
        src/panel_reader.hpp src/modal.hpp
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
    add_subdirectory( tests )
endif()
