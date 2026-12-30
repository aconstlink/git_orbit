#include <orbit/core/console.hpp>

#include <algorithm>
#include <utility>

namespace
{
using namespace motor::core::types;

motor::string_t lowercase( std::string_view const text )
{
    motor::string_t copy( text );
    std::ranges::transform( copy, copy.begin(),
        []( char_t const c ) { return c >= 'A' && c <= 'Z' ? char_t( c - 'A' + 'a' ) : c; } );
    return copy;
}

bool_t sensitive( std::string_view const line )
{
    auto const text = lowercase( line );
    for( auto const key : { "github_pat_", "ghp_", "gho_", "ghu_", "ghs_", "ghr_",
             "authorization:", "authorization=", "extraheader", "credential.", "bearer ",
             "private key-----", "--password", "--token", "access_token", "oauth_token",
             "client_secret", "api_key", "api-key", "apikey", "x-amz-signature=" } )
    {
        if( text.find( key ) != text.npos ) return true;
    }

    // Reject both config keys and assignments, including quoted JSON fields.
    for( std::string_view const key :
        { "password", "passwd", "token", "secret", "passphrase", "authorization" } )
    {
        auto pos = text.find( key );
        while( pos != text.npos )
        {
            auto const sep = text.find_first_not_of( " \t\"'", pos + key.size() );
            if( sep != text.npos && ( text[ sep ] == '=' || text[ sep ] == ':' ) ) return true;
            if( pos > 0 && text[ pos - 1 ] == '.' &&
                ( sep == text.npos || sep > pos + key.size() ) )
                return true;
            pos = text.find( key, pos + key.size() );
        }
    }

    for( auto const scheme : { "https://", "http://" } )
    {
        std::string_view rest = text;
        for( auto pos = rest.find( scheme ); pos != rest.npos; pos = rest.find( scheme ) )
        {
            rest.remove_prefix( pos + std::string_view( scheme ).size() );
            auto const authority = rest.substr( 0, rest.find_first_of( "/?# \t\r\n" ) );
            if( authority.find( '@' ) != authority.npos ) return true;
        }
    }
    return false;
}

orbit::core::console_command_t reject( char_cptr_t const reason )
{
    return { {}, reason };
}

bool_t global_option( std::string_view const arg )
{
    return arg == "-P" || arg == "--no-pager" || arg == "--no-optional-locks" ||
           arg == "--literal-pathspecs" || arg == "--no-literal-pathspecs" ||
           arg == "--glob-pathspecs" || arg == "--noglob-pathspecs" || arg == "--icase-pathspecs";
}
} // namespace

motor::string_t orbit::core::safe_console_text( std::string_view const line )
{
    if( sensitive( line ) ) return "[redacted]";
    return motor::string_t( line );
}

orbit::core::console_command_t orbit::core::parse_console_command( std::string_view const line )
{
    constexpr char_cptr_t credentials =
        "Use Git's configured credential helper for authentication.";
    constexpr char_cptr_t empty = "Enter a Git command, for example git status.";
    if( line.find_first_of( "\r\n" ) != line.npos || line.find( '\0' ) != line.npos )
        return reject( "Enter one Git command per line." );
    if( sensitive( line ) ) return reject( credentials );

    orbit::core::console_command_t command;
    auto & args = command.arguments;
    motor::string_t current;
    bool_t started = false;
    char_t quote = 0;
    for( std::size_t i = 0; i < line.size(); ++i )
    {
        char_t const c = line[ i ];
        if( !quote && ( c == ' ' || c == '\t' ) )
        {
            if( started ) args.emplace_back( std::move( current ) );
            current.clear();
            started = false;
            continue;
        }

        started = true;
        if( c == quote )
        {
            quote = 0;
            continue;
        }
        if( !quote && ( c == '"' || c == '\'' ) )
        {
            quote = c;
            continue;
        }

        // Preserve Windows path separators and UNC prefixes. A backslash only
        // escapes a quote or unquoted whitespace, never an arbitrary letter.
        if( c == '\\' && quote != '\'' && i + 1 < line.size() )
        {
            auto const next = line[ i + 1 ];
            if( next == '"' || ( !quote && ( next == '\'' || next == ' ' || next == '\t' ) ) )
            {
                current.push_back( next );
                ++i;
                continue;
            }
        }

        if( !quote && ( std::string_view( ";|&<>" ).find( c ) != line.npos || c == '`' ||
                          line.substr( i ).starts_with( "$(" ) ) )
        {
            return reject( "Shell syntax is unavailable. Quote literal special characters." );
        }
        current.push_back( c );
    }
    if( quote ) return reject( "Close the unmatched quote." );
    if( started ) args.emplace_back( std::move( current ) );

    if( !args.empty() )
    {
        auto const prefix = lowercase( args.front() );
        if( prefix == "git" || prefix == "git.exe" ) args.erase( args.begin() );
    }

    auto subcommand = args.begin();
    while( subcommand != args.end() && global_option( *subcommand ) ) ++subcommand;
    if( subcommand == args.end() || subcommand->empty() ) return reject( empty );
    auto const name = lowercase( *subcommand );
    if( name == "credential" || name.starts_with( "credential-" ) ) return reject( credentials );
    if( name.front() == '-' && name != "--version" && name != "-v" && name != "--help" &&
        name != "-h" )
        return reject( "Unsupported global option. Use the selected checkout." );
    if( name.find_first_of( "/\\: \t" ) != name.npos ) return reject( "Invalid Git command name." );

    // Quoted segments can form a sensitive argument even when the input did not.
    for( auto const & arg : args )
        if( sensitive( arg ) ) return reject( credentials );

    return command;
}
