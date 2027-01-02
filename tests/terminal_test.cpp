#include <orbit/core/terminal.h>
#include <orbit/core/changes.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const description )
{
    if( !passed ) throw std::runtime_error( description );
}

void_t environment( char_cptr_t const key, char_cptr_t const value )
{
#if defined( _WIN32 )
    auto const result = _putenv_s( key, value );
#else
    auto const result = *value ? setenv( key, value, 1 ) : unsetenv( key );
#endif
    check( result == 0, "Cannot isolate Git environment" );
}

void_t isolate_git()
{
    for( auto const key : { "GIT_DIR", "GIT_COMMON_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE",
             "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_CONFIG",
             "GIT_CONFIG_PARAMETERS", "GIT_CONFIG_COUNT", "GIT_NAMESPACE" } )
    {
        environment( key, "" );
    }
    environment( "GIT_CONFIG_NOSYSTEM", "1" );
    environment( "GIT_ALLOW_PROTOCOL", "file" );
#if defined( _WIN32 )
    environment( "GIT_CONFIG_GLOBAL", "NUL" );
#else
    environment( "GIT_CONFIG_GLOBAL", "/dev/null" );
#endif
}

orbit::core::repository_t create_repo( orbit::core::path_in_t root, motor::string_in_t name )
{
    auto const path = root / name.c_str();
    check( motor::filesystem::create_directory( path ), "Cannot create checkout folder" );
    auto const git = [ & ]( motor::vector< motor::string_t > const & args )
    {
        check( orbit::core::run_git( path, args ).exit_code == 0, "Cannot set up fixture" );
    };
    git( { "init", "--quiet", "--template=", "--initial-branch=main" } );
    git( { "config", "user.name", "gitOrbit Test" } );
    git( { "config", "user.email", "fixture@example.invalid" } );
    git( { "config", "core.hooksPath", ".git/no-hooks" } );
    git( { "config", "commit.gpgSign", "false" } );
    git( { "remote", "add", "origin", "https://demo:private-marker@example.invalid/group/demo" } );
    for( auto const file : { "shared file.txt", "two.txt" } )
    {
        std::ofstream out( path / file, std::ios::binary );
        out << "fixture-payload\n";
        out.close();
        check( out.good(), "Cannot write fixture" );
    }
    return { path, name, "main" };
}

void_t finish( orbit::core::terminal_ref_t terminal, orbit::core::path_in_t expected )
{
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 10 );
    while( terminal.busy() )
    {
        if( std::chrono::steady_clock::now() > deadline )
        {
            terminal.cancel();
            throw std::runtime_error( "Git console timed out" );
        }
        auto const completed = terminal.poll();
        if( !completed.empty() )
        {
            check( completed == expected && !terminal.busy() && terminal.poll().empty(),
                "Only the original checkout receives one completion" );
            return;
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
    }
    throw std::runtime_error( "Missing command completion" );
}

void_t test_commands( orbit::core::terminal_ref_t terminal, orbit::core::repository_in_t first,
    orbit::core::repository_in_t second )
{
    auto selected = first;
    terminal.submit( selected, "git status --short" );
    selected = second;
    finish( terminal, first.path );
    terminal.submit( selected, "git status --short" );
    finish( terminal, second.path );
    auto const & text = terminal.text();
    for( auto const label :
        { "[alpha] $ git status --short", "[beta] $ git status --short", "[alpha]   ?? two.txt",
            "[beta]   ?? two.txt", "[alpha] [exit 0]", "[beta] [exit 0]" } )
        check( text.find( label ) != text.npos,
            "Status, output and exit code must identify the checkout" );

    constexpr char_cptr_t stage = R"(git add -- "shared file.txt")";
    selected = first;
    terminal.submit( selected, stage );
    selected = second;
    finish( terminal, first.path );
    check( terminal.history().size() == 2 && terminal.history().back() == stage,
        "Remember quoted arguments and collapse adjacent duplicates" );
    check( orbit::core::read_status( first.path ).staged ==
                   motor::vector< motor::string_t >{ "shared file.txt" } &&
               orbit::core::read_status( selected.path ).staged.empty(),
        "A checkout switch cannot redirect the submitted git add" );

    terminal.clear();
    terminal.submit( selected, "git rev-parse --verify refs/heads/missing" );
    finish( terminal, second.path );
    check( text.find( "[beta] ! " ) != text.npos && text.find( "[beta] [exit " ) != text.npos &&
               text.find( "[exit 0]" ) == text.npos,
        "Include Git stderr and nonzero exit status" );
}

void_t test_ui( orbit::core::terminal_ref_t terminal, orbit::core::path_in_t path )
{
    terminal.clear();
    auto const before = orbit::core::read_status( path );
    auto const staged = orbit::core::stage_files( path, before,
        { { orbit::core::change_kind::untracked, "shared file.txt" },
            { orbit::core::change_kind::untracked, "two.txt" } } );
    check( staged.exit_code == 0, "Stage both paths through the UI API" );
    auto const after = orbit::core::read_status( path );
    terminal.poll();
    auto const start = terminal.text().size();
    auto const diff =
        orbit::core::read_diff( path, after, orbit::core::change_kind::staged, "two.txt" );
    check( diff.exit_code == 0 && diff.output.find( "fixture-payload" ) != diff.output.npos,
        "UI diff should return the staged file" );
    terminal.poll();
    auto const preview = terminal.text().substr( start );
    check( preview.find( "UI  git diff " ) != preview.npos &&
               preview.find( "UI  git status " ) == preview.npos,
        "Opening a tracked patch must not start another worktree scan" );
    check( orbit::core::commit_index( path, after, "Title marker\n\nBody marker" ).exit_code == 0,
        "Commit the disposable index" );

    check( terminal.poll().empty(), "UI activity does not report a console job completion" );
    auto const & text = terminal.text();
    auto const add = text.find( "[beta] UI  git add " );
    check( add != text.npos && text.find( "git add " ) == text.rfind( "git add " ),
        "A single UI add must be logged exactly once" );
    auto const row = text.substr( add, text.find( '\n', add ) - add );
    check( row.find( "shared file.txt" ) != row.npos && row.find( "two.txt" ) != row.npos &&
               row.find( "[exit 0]" ) != row.npos,
        "Show both paths and the outcome on one line" );
    check( text.find( " status " ) != text.npos && text.find( " diff " ) != text.npos &&
               text.find( "git commit -m [message]" ) != text.npos,
        "Show UI status, diff and commit commands" );
    check( text.find( "fixture-payload" ) == text.npos &&
               text.find( "Title marker" ) == text.npos &&
               text.find( "Body marker" ) == text.npos && text.find( '\0' ) == text.npos,
        "Do not log UI payloads, commit messages or binary status" );
}

void_t test_privacy( orbit::core::terminal_ref_t terminal, orbit::core::repository_in_t repo )
{
    terminal.clear();
    check( terminal.text().empty(), "Clear the transcript" );
    auto const query = orbit::core::run_git( repo.path, { "remote", "get-url", "origin" } );
    check( query.exit_code == 0 && query.output.find( "private-marker" ) != query.output.npos,
        "The synthetic fixture should return a URL with user information" );
    terminal.submit( repo, "git remote get-url origin" );
    finish( terminal, repo.path );

    auto const history = terminal.history();
    terminal.submit( repo, "git status && git log" );
    terminal.submit(
        repo, "git remote add sample https://demo:private-marker@example.invalid/demo" );
    check( !terminal.busy() && terminal.poll().empty() && terminal.history() == history,
        "Rejected commands must not run or enter history" );
    auto const & text = terminal.text();
    check( text.find( "UI  git remote get-url origin" ) != text.npos &&
               text.find( "[redacted]" ) != text.npos && text.find( "private-marker" ) == text.npos,
        "Never echo sensitive output or rejected arguments" );
}

void_t test_cancellation( orbit::core::path_in_t path )
{
    std::stop_source stop;
    stop.request_stop();
    bool_t delivered = false;
    auto const result = orbit::core::stream_git( path, { "status" },
        [ & ]( bool_t const, std::string_view const ) { delivered = true; }, stop.get_token() );
    check( result.exit_code < 0 && !delivered, "A cancelled stream must not emit Git data" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-terminal-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        auto const first = create_repo( root, "alpha" );
        auto const second = create_repo( root, "beta" );
        orbit::core::terminal_t terminal;
        test_commands( terminal, first, second );
        test_ui( terminal, second.path );
        test_privacy( terminal, first );
        test_cancellation( first.path );

        terminal.select( first.path );
        terminal.submit( first, "git branch --show-current" );
        terminal.select( second.path );
        finish( terminal, first.path );
        check( terminal.text().empty() && terminal.history().empty(),
            "No command or late output from a different workspace" );
        terminal.submit( first, "git add -- two.txt" );
        check( !terminal.busy(), "Refuse a stale prompt after switching" );
        orbit::core::read_status( second.path );
        terminal.poll();
        check( terminal.text().find( "[beta] UI" ) != motor::string_t::npos,
            "Log UI actions for the active checkout" );
        terminal.select( first.path );
        terminal.poll();
        check( terminal.history().size() == 1 &&
                   terminal.text().find( "[alpha] $ git branch" ) != motor::string_t::npos &&
                   terminal.text().find( "[beta]" ) == motor::string_t::npos,
            "Restore the checkout's own command and output" );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    motor::filesystem::remove_all( root );
    return status;
}
