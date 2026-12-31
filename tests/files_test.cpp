#include <orbit/core/files.h>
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

void_t git( orbit::core::path_in_t path, motor::vector< motor::string_t > const & arguments )
{
    check( orbit::core::run_git( path, arguments ).exit_code == 0, "Cannot create Git fixture" );
}

void_t test_files( orbit::core::path_in_t root )
{
    auto const checkout = root / "working copy";
    motor::filesystem::create_directory( checkout );
    check( !orbit::core::read_project_tree( checkout ).error.empty(), "Reject non-repository" );
    git( checkout, { "init", "--quiet", "--template=" } );

    auto const empty = orbit::core::read_project_tree( checkout );
    check( empty.folders.empty() && empty.error.empty(), "Empty repository" );

    motor::filesystem::create_directories( checkout / "src" / "nested" );
    auto const tracked = checkout / "src" / "nested" / "a ## b.cpp";
    std::ofstream( tracked ) << "staged";
    git( checkout, { "add", "--", "src" } );
    std::ofstream( tracked, std::ios::binary ) << "working\ncopy\n";
    std::ofstream( checkout / ".gitignore" ) << "*.tmp\n";
    std::ofstream( checkout / "ignored.tmp" ) << "ignored";
    std::ofstream( checkout / "src" / "draft.cpp" ) << "draft";
    std::ofstream( checkout / "README.md" ) << "README";

    auto const tree = orbit::core::read_project_tree( checkout );
    check( tree.error.empty() && tree.folders.size() == 3, "Expected root and two subfolders" );
    auto const & top = tree.folders.at( "" );
    check( top.directories == motor::vector< motor::string_t >{ "src" } &&
               top.files == motor::vector< motor::string_t >{ ".gitignore", "README.md" },
        "Include untracked files and omit ignored ones" );
    auto const & src = tree.folders.at( "src" );
    check( src.directories == motor::vector< motor::string_t >{ "src/nested" } &&
               src.files == motor::vector< motor::string_t >{ "src/draft.cpp" },
        "Merge tracked and untracked paths in the same folder" );
    auto const & nested = tree.folders.at( "src/nested" ).files;
    check(
        nested.size() == 1 && nested.front() == "src/nested/a ## b.cpp", "Literal tracked path" );
    auto const file = orbit::core::read_project_file( checkout, nested.front() );
    check( file.error.empty() && file.text == "working\ncopy\n", "Preview unstaged text" );

    std::ofstream( checkout / "empty", std::ios::binary ).close();
    auto const blank = orbit::core::read_project_file( checkout, "empty" );
    check( blank.error.empty() && blank.text.empty(), "Empty preview" );

    std::ofstream( checkout / "binary", std::ios::binary ).write( "a\0b", 3 );
    std::ofstream( checkout / "large", std::ios::binary ).seekp( 1024 * 1024 ).put( 'x' );
    std::ofstream( root / "outside" ) << "outside";
    for( auto const path : { "binary", "large", "src", "missing", "../outside", ".git/config",
             "src/../../outside", "/absolute" } )
    {
        auto const denied = orbit::core::read_project_file( checkout, path );
        check( denied.text.empty() && !denied.error.empty(), "Unavailable preview" );
    }

    std::error_code ec;
    motor::filesystem::create_directory_symlink( root, checkout / "link", ec );
    if( !ec )
    {
        check( !orbit::core::read_project_file( checkout, "link/outside" ).error.empty(),
            "Do not follow symbolic links to other directories" );
    }

    std::stop_source cancelled;
    cancelled.request_stop();
    check( orbit::core::read_project_tree( checkout, cancelled.get_token() ).folders.empty(),
        "Cancelled tree" );
    check(
        orbit::core::read_project_file( checkout, "README.md", cancelled.get_token() ).text.empty(),
        "Cancelled preview" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-files-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        test_files( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
