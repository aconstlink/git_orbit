#include <orbit/core/console.hpp>

#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const description )
{
    if( !passed ) throw std::runtime_error( description );
}

void_t expect( std::string_view const line, motor::vector< motor::string_t > const & expected )
{
    auto const command = orbit::core::parse_console_command( line );
    check( command.error.empty() && command.arguments == expected, "Unexpected Git arguments" );
    check( orbit::core::safe_console_text( line ) == line, "Safe history should be preserved" );
}

void_t test_arguments()
{
    expect( "   git status   ", { "status" } );
    expect( "git log -5 --oneline", { "log", "-5", "--oneline" } );
    expect( "log\t-5  --oneline", { "log", "-5", "--oneline" } );
    expect( "git.exe --no-pager status", { "--no-pager", "status" } );
    expect( "git --help", { "--help" } );
    expect( "--version", { "--version" } );
    expect( R"(git add -- "two words.txt" 'semi;colon.txt' path\ with\ spaces)",
        { "add", "--", "two words.txt", "semi;colon.txt", "path with spaces" } );
    expect( R"(git diff -- "C:\work tree\file" \\server\share\file)",
        { "diff", "--", R"(C:\work tree\file)", R"(\\server\share\file)" } );
    expect( R"(commit -m "Fix \"quoted\" text & spacing" -m '' pre' and 'post)",
        { "commit", "-m", R"(Fix "quoted" text & spacing)", "-m", "", "pre and post" } );
    expect( "git add -- gr\xc3\xbcn.txt", { "add", "--", "gr\xc3\xbcn.txt" } );
    expect( "git log --format='%h | %s'", { "log", "--format=%h | %s" } );
    expect( "git config --get user.name", { "config", "--get", "user.name" } );
    expect( "git add -- src/token.cpp", { "add", "--", "src/token.cpp" } );
}

void_t test_rejections()
{
    for( auto const line : { "", " \t", "git", "git ''", "git --no-pager", "git -C other status",
             "git --git-dir=elsewhere status", "--work-tree=other status", "git ../command",
             "checkout 'open", "add \"unfinished", "git status\nlog", "git status\rlog",
             "status; log", "git status&&git log", "git log | cat", "git log > file",
             "git add $(echo)", "git credential fill", "git credential-manager get",
             "git config --get credential.helper", "git config --get user.password",
             "git -c http.extraHeader=Authorization:dummy status", "git add -- ghp_fake_value",
             "git add -- gh'p_'fake_value", "git fetch https://demo:fake@github.com/org/project" } )
    {
        auto const command = orbit::core::parse_console_command( line );
        check( command.arguments.empty() && !command.error.empty(), "Unsafe command accepted" );
        check( command.error.find( "fake" ) == command.error.npos,
            "Error echoed a sensitive argument" );
    }
    auto const nul = orbit::core::parse_console_command( std::string_view( "git add\0x", 9 ) );
    check( nul.arguments.empty() && !nul.error.empty(), "Embedded NUL accepted" );
}

void_t test_transcript()
{
    for( auto const line : { "origin https://user:example@github.com/org/project.git (fetch)",
             "From HTTP://private@example.invalid/org/repo",
             "https://example.invalid?q=1&token=dummy", "Authorization: Basic dummy",
             "http.extraHeader=abc", "credential.helper=command", "PASSword = dummy",
             R"({"token":"dummy"})", "gho_fake", "github_pat_fake" } )
    {
        check( orbit::core::safe_console_text( line ) == "[redacted]", "Sensitive line retained" );
    }
    for( auto const line : { "origin https://github.com/org/repo.git (fetch)",
             "origin git@github.com:org/repo.git (push)", "fdb8b3 Add token validation",
             "user.name=Example User", " M two words.txt" } )
    {
        check( orbit::core::safe_console_text( line ) == line, "Safe transcript was modified" );
    }
}
} // namespace

int_t main()
{
    try
    {
        test_arguments();
        test_rejections();
        test_transcript();
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
