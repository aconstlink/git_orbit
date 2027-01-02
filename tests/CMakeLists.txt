set( CMAKE_FOLDER "Tests" )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" )

function( add_orbit_test target test_name source )
    add_executable( ${target} ${source} ${ARGN} )
    target_link_libraries( ${target} PRIVATE orbit::core )
    if( ARGN )
        target_include_directories( ${target} PRIVATE "${PROJECT_SOURCE_DIR}/src" )
    endif()
    add_test( NAME ${test_name} COMMAND ${target} )

    # Keep one copy of the shared DLLs alongside gitOrbit.
    if( WIN32 AND MOTOR_LIBRARY_BUILD_SHARED )
        set_property( TARGET ${target} PROPERTY VS_DEBUGGER_ENVIRONMENT
            "PATH=$<TARGET_FILE_DIR:orbit_core>;%PATH%" )
        if( CMAKE_VERSION VERSION_LESS 3.22 )
            set_property( TEST ${test_name} PROPERTY WORKING_DIRECTORY "$<TARGET_FILE_DIR:orbit_core>" )
        else()
            set_property( TEST ${test_name} PROPERTY ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:$<TARGET_FILE_DIR:orbit_core>" )
        endif()
    endif()
endfunction()

add_orbit_test( orbit_tests repository_scan repositories_test.cpp )
add_orbit_test( orbit_status_tests git_status git_status_test.cpp )
add_orbit_test( orbit_branches_tests git_branches branches_test.cpp )
set_tests_properties( git_branches PROPERTIES TIMEOUT 180 )
add_orbit_test( orbit_pull_tests git_pull git_pull_test.cpp )
add_orbit_test( orbit_push_tests git_push git_push_test.cpp )
add_orbit_test( orbit_github_tests github_catalog github_test.cpp )
add_orbit_test( orbit_github_device_tests github_device github_device_test.cpp )
add_orbit_test( orbit_github_session_tests github_session github_session_test.cpp ../src/github_session.cpp )
add_orbit_test( orbit_github_credentials_tests github_credentials github_credentials_test.cpp ../src/github_credentials.cpp )
if( WIN32 )
    target_link_libraries( orbit_github_credentials_tests PRIVATE advapi32 )
endif()
set_tests_properties( github_credentials PROPERTIES SKIP_RETURN_CODE 77 )

add_orbit_test( orbit_remote_tests github_remotes github_remotes_test.cpp )
add_orbit_test( orbit_stage_tests git_stage git_stage_test.cpp )
add_orbit_test( orbit_history_tests git_history history_test.cpp )
add_orbit_test( orbit_graph_tests graph_layout graph_layout_test.cpp )
add_orbit_test( orbit_scene_tests history_scene scene_test.cpp
    ../src/scene_camera.cpp ../src/scene_mesh.cpp ../src/history_scene.cpp )
target_link_libraries( orbit_scene_tests PRIVATE motor::math )

add_orbit_test( orbit_files_tests git_files files_test.cpp )
add_orbit_test( orbit_submodules_tests git_submodules submodules_test.cpp )
add_orbit_test( orbit_console_tests console_commands console_test.cpp )
add_orbit_test( orbit_terminal_tests git_terminal terminal_test.cpp )
add_orbit_test( orbit_pretty_tests pretty_diff pretty_diff_test.cpp ../src/pretty_diff.cpp )
add_orbit_test( orbit_favorites_tests favorites favorites_test.cpp ../src/favorites.cpp )
add_orbit_test( orbit_theme_tests theme_preference theme_preference_test.cpp ../src/theme_preference.cpp )

if( GIT_ORBIT_BUILD_APP )
    add_orbit_test( orbit_typography_tests typography typography_test.cpp ../src/typography.cpp )
    target_link_libraries( orbit_typography_tests PRIVATE imgui )
    add_orbit_test( orbit_color_tests theme_colors theme_colors_test.cpp ../src/theme.cpp )
    target_link_libraries( orbit_color_tests PRIVATE imgui )
endif()

set_tests_properties( git_status git_pull git_push github_catalog github_device github_session github_credentials
    github_remotes git_stage git_history git_files git_submodules console_commands git_terminal PROPERTIES TIMEOUT 90 )
