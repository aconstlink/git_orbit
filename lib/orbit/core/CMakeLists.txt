find_package( Threads REQUIRED )

set( sources
    api.h
    typedefs.h
    repositories.h
    repositories.cpp
    workspaces.h
    workspaces.cpp
    workspace_info.h
    workspace_info.cpp
    git.h
    git.cpp
    activity.h
    console.h
    console.cpp
    terminal.h
    terminal.cpp
    github.h
    github.cpp
    github_device.h
    github_device.cpp
    github_remotes.h
    github_remotes.cpp
    branches.h
    branches.cpp
    pull.h
    pull.cpp
    push.h
    push.cpp
    changes.h
    changes.cpp
    history.h
    history.cpp
    graph_layout.h
    graph_layout.cpp
    files.h
    files.cpp
    submodules.h
    submodules.cpp
    status.h
    status.cpp
    status_loader.hpp
)

if( WIN32 )
    list( APPEND sources git_win32.cpp )
else()
    list( APPEND sources git_posix.cpp )
endif()

# Match Motor's linkage in this directory without changing other targets.
set( BUILD_SHARED_LIBS ${MOTOR_LIBRARY_BUILD_SHARED} )
add_library( orbit_core ${sources} )
add_library( orbit::core ALIAS orbit_core )

target_compile_features( orbit_core PUBLIC cxx_std_20 )
target_include_directories( orbit_core
    PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/lib>"
    PUBLIC "$<INSTALL_INTERFACE:include>"
)
target_link_libraries( orbit_core
    PUBLIC motor::base
    PUBLIC motor::std
    PUBLIC Threads::Threads
    PRIVATE nlohmann_json::nlohmann_json
)

if( NOT WIN32 )
    find_package( Git REQUIRED )
    target_compile_definitions( orbit_core PRIVATE ORBIT_GIT_EXECUTABLE="${GIT_EXECUTABLE}" )
endif()
if( MSVC )
    target_compile_options( orbit_core PRIVATE /utf-8 )
endif()

if( MOTOR_LIBRARY_BUILD_SHARED )
    target_compile_definitions( orbit_core
        PRIVATE ORBIT_CORE_EXPORT
        INTERFACE ORBIT_CORE_IMPORT
    )
endif()

set_target_properties( orbit_core PROPERTIES FOLDER "orbit" DEBUG_POSTFIX d )
