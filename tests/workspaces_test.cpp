#include "workspace_fixture.hpp"

#include <orbit/core/workspace_info.h>
#include <orbit/core/workspaces.h>

#include <fstream>

namespace
{
using namespace motor::core::types;

void_t add_module(
    orbit::core::path_in_t root, orbit::core::path_in_t source, motor::string_in_t name )
{
    auto const bytes = source.generic_u8string();
    git( root, { "submodule", "add", "--quiet", "--", motor::string_t( bytes.begin(), bytes.end() ),
                   name } );
    git( root, { "add", "." } );
    commit( root, "Add module" );
}

void_t make_source( orbit::core::path_in_t root, orbit::core::path_in_t source )
{
    auto const engine = root / "engine";
    auto const dependency = root / "dependency";
    for( auto const & repo : { dependency, engine, source } )
    {
        motor::filesystem::create_directory( repo );
        git( repo, { "init", "--quiet", "--initial-branch=main", "--template=" } );
    }

    std::ofstream( dependency / "dep.h" ) << "#pragma once\n";
    git( dependency, { "add", "dep.h" } );
    commit( dependency, "Initial dependency" );

    std::ofstream( engine / "feature.txt" ) << "initial\n";
    std::ofstream( engine / "CMakeLists.txt" )
        << "file(STRINGS feature.txt FEATURE)\n"
           "configure_file(workspace.h.in generated/workspace.h @ONLY)\n";
    std::ofstream( engine / "workspace.h.in" ) << "#define FEATURE \"@FEATURE@\"\n"
                                                  "// @CMAKE_CURRENT_SOURCE_DIR@\n"
                                                  "// @CMAKE_CURRENT_BINARY_DIR@\n";
    add_module( engine, dependency, "dep" );

    std::ofstream( source / "suite.txt" ) << "initial\n";
    std::ofstream( source / ".gitignore" ) << "/build/\n";
    std::ofstream( source / "CMakeLists.txt" ) << "cmake_minimum_required(VERSION 3.20)\n"
                                                  "project(Suites LANGUAGES NONE)\n"
                                                  "add_subdirectory(motor)\n";
    add_module( source, engine, "motor" );
    git( source, { "submodule", "update", "--init", "--recursive" } );
}

orbit::core::workspace_info_t inspect( orbit::core::path_in_t root )
{
    auto info = orbit::core::inspect_workspace( root );
    check( info.error.empty(), info.error.c_str() );
    check( info.modules.size() == 1 && info.modules.front().path == "motor", "Direct module" );
    auto const & module = info.modules.front();
    check( module.error.empty(), module.error.c_str() );
    check( motor::filesystem::is_regular_file( root / "motor" / "dep" / "dep.h" ),
        "Nested dependency initialized" );
    return info;
}

void_t create( orbit::core::workspace_request_in_t request )
{
    auto const result = orbit::core::create_workspace( request );
    check( result.error.empty(), result.error.c_str() );
    auto const info = inspect( request.destination );
    auto const & module = info.modules.front();
    auto const linked = request.mode == orbit::core::workspace_mode::linked;
    check( info.branch == request.branch && info.shared == linked && module.shared == linked,
        "Expected branch and repository sharing" );
    check( module.branch == ( request.modules.empty() ? "" : request.modules.front().branch ) &&
               module.recorded == module.staged && module.staged == module.actual && !module.dirty,
        "A new checkout uses the selected module branch or a detached pin" );
}

void_t test_conflicts( orbit::core::workspace_request_in_t existing )
{
    auto request = existing;
    auto const & owner = existing.destination;
    request.destination = owner.parent_path() / "conflict";
    request.create = false;
    request.modules.clear();
    auto const parent = orbit::core::create_workspace( request );
    check( !parent.error.empty() && !parent.partial &&
               motor::filesystem::equivalent( parent.owner, owner ),
        "Report which workspace owns the parent branch" );

    request.branch = "unused";
    request.create = true;
    request.modules = existing.modules;
    request.modules.front().create = false;
    auto const module = orbit::core::create_workspace( request );
    check( !module.error.empty() && !module.partial &&
               motor::filesystem::equivalent( module.owner, owner / "motor" ),
        "Report which checkout owns the module branch" );

    request.modules.clear();
    request.create = false;
    request.branch = "missing-pin";
    git( request.source, { "switch", "-qc", request.branch } );
    auto missing = git( request.source, { "rev-parse", "HEAD" } );
    missing.assign( missing.size(), '1' );
    git( request.source, { "update-index", "--cacheinfo", "160000", missing, "motor" } );
    commit( request.source, "Reference unavailable module commit" );
    git( request.source, { "switch", "-q", "main" } );
    auto const unavailable = orbit::core::create_workspace( request );
    check( !unavailable.error.empty() && !unavailable.partial &&
               !motor::filesystem::exists( request.destination ) &&
               git( request.source, { "branch", "--list", "unused" } ).empty(),
        "Reject conflicts and missing pins before creating any checkout or branch" );

    request.branch = "unused";
    request.create = true;
    motor::filesystem::create_directory( request.destination );
    std::ofstream( request.destination / "keep" ) << "important\n";
    auto const occupied = orbit::core::create_workspace( request );
    check( !occupied.error.empty() && !occupied.partial &&
               motor::filesystem::file_size( request.destination / "keep" ) > 0 &&
               !motor::filesystem::exists( request.destination / ".git" ),
        "Keep the user's existing files" );

    // A committed gitlink without a URL only fails when Git registers the clone.
    request.mode = orbit::core::workspace_mode::clone;
    request.destination = owner.parent_path() / "incomplete";
    request.create = false;
    request.branch = "incomplete";
    git( request.source, { "switch", "-qc", request.branch } );
    git( request.source, { "config", "--file", ".gitmodules", "--unset", "submodule.motor.url" } );
    git( request.source, { "add", ".gitmodules" } );
    commit( request.source, "Missing module URL" );
    git( request.source, { "switch", "-q", "main" } );
    auto const partial = orbit::core::create_workspace( request );
    check( !partial.error.empty() && partial.partial &&
               motor::filesystem::exists( request.destination / "suite.txt" ) &&
               git( request.destination, { "rev-parse", "HEAD" } ) ==
                   git( request.source, { "rev-parse", request.branch } ),
        "Surface partial setup and preserve the checkout for recovery" );
}

void_t stage_and_configure( orbit::core::path_in_t root, motor::string_in_t feature )
{
    std::ofstream( root / "suite.txt" ) << feature << '\n';
    git( root, { "add", "suite.txt" } );
    std::ofstream( root / "motor" / "feature.txt" ) << feature << '\n';
    git( root / "motor", { "add", "feature.txt" } );
    auto const info = inspect( root );
    check( info.modules.front().dirty && info.modules.front().staged == info.modules.front().actual,
        "Editing a module does not stage a pointer change" );

    // This single-threaded fixture controls both the CMake project and the command.
    auto const original = motor::filesystem::current_path();
    motor::filesystem::current_path( root );
    auto const code = std::system( "cmake -S . -B build" );
    motor::filesystem::current_path( original );
    check( code == 0, "Configure the workspace's build directory" );
}

void_t verify_header( orbit::core::path_in_t root, motor::string_in_t feature )
{
    std::ifstream in( root / "build" / "motor" / "generated" / "workspace.h" );
    motor::string_t value, source, binary;
    std::getline( in, value );
    std::getline( in, source );
    std::getline( in, binary );
    auto const name = motor::from_std( root.filename().string() );
    check( value == "#define FEATURE \"" + feature + "\"" &&
               source.ends_with( "/" + name + "/motor" ) &&
               binary.ends_with( "/" + name + "/build/motor" ),
        "Each generated header uses its own Motor files and build directory" );
}

void_t test_gitlinks( orbit::core::path_in_t root )
{
    auto const motor = root / "motor";
    auto const original = git( motor, { "rev-parse", "HEAD" } );
    commit( motor, "Render once" );
    auto const staged = git( motor, { "rev-parse", "HEAD" } );
    git( root, { "add", "motor" } );
    std::ofstream( motor / "feature.txt" ) << "new rendering\n";
    git( motor, { "add", "feature.txt" } );
    commit( motor, "Render again" );
    auto const tip = git( motor, { "rev-parse", "HEAD" } );

    auto const info = inspect( root );
    auto const & module = info.modules.front();
    check( module.recorded == original && module.staged == staged && module.actual == tip &&
               !module.dirty && module.branch == "feature/rendering",
        "Distinguish parent HEAD, index gitlink, module HEAD and local changes" );
    check( git( motor, { "branch", "--show-current" } ) == module.branch &&
               git( motor, { "rev-parse", "HEAD" } ) == tip,
        "Inspection must never update a module" );

    // Demonstrate why opening a workspace must not perform an implicit update.
    git( root, { "submodule", "update", "--recursive", "--", "motor" } );
    auto const after = inspect( root );
    check( after.modules.front().branch.empty() && after.modules.front().actual == staged &&
               git( motor, { "rev-parse", "refs/heads/feature/rendering" } ) == tip,
        "An explicit update uses the index and detaches without losing the branch" );
    commit( root, "Advance only the staged pointer and suite" );
}

void_t test_workspaces( orbit::core::path_in_t root )
{
    auto const source = root / "main checkout";
    auto const a = root / "Rendering";
    auto const b = root / "Network";
    make_source( root, source );
    auto const config = git( source / "motor", { "config", "--local", "--list", "-z" } );
    orbit::core::workspace_request_t independent;
    independent.source = source;
    independent.destination = root / "Independent";
    independent.branch = "main";
    check(
        independent.mode == orbit::core::workspace_mode::clone, "Default to independent clones" );
    create( independent );

    orbit::core::workspace_request_t render;
    render.source = source;
    render.destination = a;
    render.mode = orbit::core::workspace_mode::linked;
    render.branch = "feature/renderer-tests";
    render.create = true;
    render.modules.push_back( { "motor", "feature/rendering", true } );
    create( render );

    auto network = render;
    network.destination = b;
    network.branch = "feature/network-tests";
    network.create = false;
    network.modules.front() = { "motor", "feature/network", false };
    git( source, { "branch", network.branch } );
    git( source / "motor", { "branch", network.modules.front().branch } );
    create( network );

    stage_and_configure( a, "render" );
    stage_and_configure( b, "network" );
    verify_header( a, "render" );
    verify_header( b, "network" );

    std::ofstream( b / "suite.txt" ) << "uncommitted suite\n";
    std::ofstream( b / "motor" / "feature.txt" ) << "uncommitted motor\n";
    auto const before = inspect( b );
    auto const suite = git( b, { "diff" } );
    auto const engine = git( b / "motor", { "diff" } );
    test_conflicts( render );
    // Git itself can rewrite shared core.worktree during recursive updates.
    // Verify the source is intact before exercising external Git commands.
    for( auto const & checkout : { source, a, b } )
    {
        for( auto const & path : { checkout / "motor", checkout / "motor" / "dep" } )
        {
            auto const actual = git( path, { "rev-parse", "--show-toplevel" } );
            check( motor::filesystem::equivalent(
                       path, std::u8string( actual.begin(), actual.end() ) ),
                "Each module still resolves to its own working directory" );
        }
    }
    check( git( source / "motor", { "config", "--local", "--list", "-z" } ) == config &&
               git( source, { "status", "--porcelain" } ).empty() &&
               inspect( source ).modules.front().branch == "main",
        "Workspace creation preserves the original checkout and shared module configuration" );
    test_gitlinks( a );

    auto const after = inspect( b );
    check( before.head == after.head && after.branch == network.branch &&
               before.modules.front().actual == after.modules.front().actual &&
               after.modules.front().branch == "feature/network" &&
               git( b, { "show", ":suite.txt" } ) == "network" &&
               git( b / "motor", { "show", ":feature.txt" } ) == "network" && !suite.empty() &&
               git( b, { "diff" } ) == suite && !engine.empty() &&
               git( b / "motor", { "diff" } ) == engine,
        "Commits and failed setup in one workspace preserve the other's branches, indexes and "
        "edits" );

    // Deinit in one linked workspace affects registration in the others.
    auto const key = "submodule.dep.url";
    check( !git( b / "motor", { "config", "--local", "--get", key } ).empty(),
        "Linked motor worktrees share nested submodule registration" );
    git( a / "motor", { "submodule", "deinit", "--", "dep" } );
    check(
        orbit::core::run_git( b / "motor", { "config", "--local", "--get", key } ).exit_code == 1 &&
            motor::filesystem::is_regular_file( b / "motor" / "dep" / "dep.h" ),
        "Deinit removed shared registration while the other checkout's files survived" );
    check( git( independent.destination, { "status", "--porcelain" } ).empty() &&
               inspect( independent.destination ).branch == "main",
        "The independent clone remains clean and initialized" );
}
} // namespace

int_t main()
{
    return run_fixture( test_workspaces );
}
