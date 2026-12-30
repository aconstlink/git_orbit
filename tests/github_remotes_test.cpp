#include <orbit/core/github_remotes.hpp>
#include <orbit/core/git.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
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

void_t test_urls()
{
    for( auto const url : { "https://github.com/Owner/repo_1.2.git",
             "https://user:example@GitHub.com:443/OWNER/Repo_1.2.git/?example=1",
             "git@github.com:owner/repo_1.2.git", "ssh://git@github.com:22/Owner/Repo_1.2",
             "ssh://git@GITHUB.COM/Owner/repo_1.2.git/",
             "ssh://git@ssh.github.com:443/Owner/repo_1.2.git" } )
    {
        check( orbit::core::github_remote_name( url ) == "owner/repo_1.2",
            "Only the normalized owner and repository name should survive" );
    }
    for( auto const url : { "https://github.com.invalid/owner/repo",
             "https://github.com@other.org/a/b", "https://other.org/github.com/owner/repo",
             "https://other.org?x=@github.com/a/b", "git@badgithub.com:owner/repo",
             "ssh://github.com:70000/a/b", "local/path", "https://github.com/a/b/c",
             "https://github.com/a/../", "git@github.com:owner/", "https://github.com/owner/.git",
             "https://github.com//name", "https://github.com/owner" } )
    {
        check(
            orbit::core::github_remote_name( url ).empty(), "Reject unrelated or malformed URLs" );
    }
}

void_t git( orbit::core::path_in_t path, motor::vector< motor::string_t > const & arguments )
{
    check( orbit::core::run_git( path, arguments ).exit_code == 0, "Cannot create Git fixture" );
}

void_t test_matches( orbit::core::path_in_t root )
{
    auto const first = root / "checkout one";
    auto const second = root / "unrelated name";
    for( auto const & path : { first, second, root / "no remotes" } )
    {
        check( motor::filesystem::create_directory( path ), "Cannot create fixture folder" );
        git( path, { "init", "--quiet", "--template=" } );
    }
    git( first, { "remote", "add", "origin", "git@github.com:Owner/Project.git" } );
    git(
        first, { "config", "--add", "remote.origin.pushurl", "https://github.com/owner/project" } );
    git( first, { "config", "--add", "remote.origin.pushurl", "git@github.com:Fork/project.git" } );
    git( second, { "remote", "add", "origin", "https://example.invalid/owner/project" } );
    git( second, { "remote", "add", "source", "https://github.com/OWNER/project.git/" } );

    auto scan = orbit::core::scan_repositories( root );
    check( scan.repositories.size() == 3 && scan.error.empty(), "Expected three checkouts" );
    scan.repositories.push_back( { root / "missing", "missing", {} } );
    auto const matches = orbit::core::match_github_remotes( scan );
    check( matches.unreadable == 1 && matches.checkouts.size() == 3,
        "Ignore empty remotes, count failed reads and deduplicate matching paths" );

    auto const found = [ & ]( orbit::core::path_in_t path, motor::string_in_t name )
    {
        return std::ranges::any_of( matches.checkouts,
            [ & ]( orbit::core::github_checkout_in_t match )
        { return match.path == path && match.full_name == name; } );
    };
    check( found( first, "owner/project" ) && found( second, "owner/project" ) &&
               found( first, "fork/project" ),
        "Preserve both checkouts and the distinct push destination" );

    std::stop_source cancelled;
    cancelled.request_stop();
    auto const stopped = orbit::core::match_github_remotes( scan, cancelled.get_token() );
    check( stopped.checkouts.empty() && stopped.unreadable == 0, "Discard cancelled scans" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-remotes-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        test_urls();
        test_matches( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
