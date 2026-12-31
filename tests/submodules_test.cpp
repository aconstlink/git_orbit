#include <orbit/core/submodules.h>
#include <orbit/core/git.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const description )
{
    if( !passed ) throw std::runtime_error( description );
}

void_t isolate_git()
{
    for( auto const key : { "GIT_DIR", "GIT_COMMON_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE",
             "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_CONFIG",
             "GIT_CONFIG_PARAMETERS", "GIT_CONFIG_COUNT" } )
    {
#if defined( _WIN32 )
        check( _putenv_s( key, "" ) == 0, "Cannot clear Git environment" );
#else
        check( unsetenv( key ) == 0, "Cannot clear Git environment" );
#endif
    }

#if defined( _WIN32 )
    check( _putenv_s( "GIT_CONFIG_NOSYSTEM", "1" ) == 0, "Cannot disable system Git config" );
    check( _putenv_s( "GIT_CONFIG_GLOBAL", "NUL" ) == 0, "Cannot disable user Git config" );
    check( _putenv_s( "GIT_ALLOW_PROTOCOL", "file" ) == 0, "Cannot restrict Git transport" );
#else
    check( setenv( "GIT_CONFIG_NOSYSTEM", "1", 1 ) == 0, "Cannot disable system Git config" );
    check( setenv( "GIT_CONFIG_GLOBAL", "/dev/null", 1 ) == 0, "Cannot disable user Git config" );
    check( setenv( "GIT_ALLOW_PROTOCOL", "file", 1 ) == 0, "Cannot restrict Git transport" );
#endif
}

motor::string_t git(
    orbit::core::path_in_t path, motor::vector< motor::string_t > const & arguments )
{
    auto const result = orbit::core::run_git( path, arguments );
    check( result.exit_code == 0, result.error.c_str() );
    return result.output;
}

void_t test_submodules( orbit::core::path_in_t root )
{
    check( !orbit::core::read_submodules( root ).error.empty(), "Reject non-repository" );
    auto const parent = root / "main checkout";
    auto const source = root / "module";
    for( auto const & repo : { parent, source } )
    {
        motor::filesystem::create_directory( repo );
        git( repo, { "init", "--quiet", "--initial-branch=main", "--template=" } );
    }
    auto const empty = orbit::core::read_submodules( parent );
    check( empty.error.empty() && empty.repositories.empty(), "No modules in an empty repository" );

    git( source, { "config", "user.name", "Orbit Test" } );
    git( source, { "config", "user.email", "fixture@example.invalid" } );
    std::ofstream( source / "tracked.txt" ) << "initial\n";
    git( source, { "add", "tracked.txt" } );
    git( source, { "commit", "-qm", "Initial" } );
    auto oid = git( source, { "rev-parse", "HEAD" } );
    while( oid.ends_with( '\n' ) || oid.ends_with( '\r' ) ) oid.pop_back();

    auto const bytes = source.generic_u8string();
    motor::string_t const local( bytes.begin(), bytes.end() );
    git( parent, { "submodule", "add", "--quiet", "--", local, "vendor libs/component" } );
    git( parent, { "submodule", "add", "--quiet", "--", local, "other/component" } );
    auto const dirty = parent / "vendor libs" / "component";
    git( dirty, { "switch", "--quiet", "--detach" } );
    std::ofstream( dirty / "tracked.txt" ) << "local edit\n";

    // A gitlink without its own checkout must not expose an unrelated nested repository.
    git( parent, { "update-index", "--add", "--cacheinfo", "160000", oid, "inactive" } );
    motor::filesystem::create_directories( parent / "inactive" / "nested" );
    git( parent / "inactive" / "nested", { "init", "--quiet", "--template=" } );
    std::error_code ec;
    motor::filesystem::create_directory_symlink( source, parent / "linked", ec );
    if( !ec ) git( parent, { "update-index", "--add", "--cacheinfo", "160000", oid, "linked" } );

    auto const before = git( parent, { "ls-files", "--stage", "-z" } );
    auto const found = orbit::core::read_submodules( parent );
    check( found.error.empty() && found.repositories.size() == 2, "Only initialized gitlinks" );
    auto const & first = found.repositories.front();
    auto const & second = found.repositories.back();
    check( first.name == "other/component" && first.path == parent / "other" / "component" &&
               first.branch == "main" && !first.detached,
        "Clean checkout with branch" );
    check( second.name == "vendor libs/component" && second.path == dirty && second.detached &&
               second.branch == oid.substr( 0, 7 ),
        "Dirty detached checkout with same leaf name" );
    check( git( parent, { "ls-files", "--stage", "-z" } ) == before &&
               !git( dirty, { "diff" } ).empty(),
        "Discovery preserved the index and edits" );

    std::stop_source cancelled;
    cancelled.request_stop();
    check( orbit::core::read_submodules( parent, cancelled.get_token() ).repositories.empty(),
        "Cancelled discovery" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-submodules-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        test_submodules( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
