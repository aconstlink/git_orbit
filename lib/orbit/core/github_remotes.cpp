#include <orbit/core/github_remotes.hpp>
#include <orbit/core/git.hpp>

#include <algorithm>
#include <charconv>
#include <utility>

namespace
{
using namespace motor::core::types;

char_t lower( char_t const c )
{
    return c >= 'A' && c <= 'Z' ? char_t( c - 'A' + 'a' ) : c;
}

bool_t matches( std::string_view const value, std::string_view const lowercase )
{
    return std::ranges::equal( value, lowercase, {}, lower );
}

bool_t valid_port( std::string_view const port )
{
    if( port.empty() ) return false;
    uint_t number = 0;
    auto const end = port.data() + port.size();
    auto const parsed = std::from_chars( port.data(), end, number );
    return parsed.ec == std::errc{} && parsed.ptr == end && number > 0 && number <= 65535;
}

std::string_view github_path( std::string_view const url )
{
    // SSH accepts both git@github.com:owner/repo and ssh://git@github.com:22/owner/repo.
    auto const scheme_end = url.find( "://" );
    bool_t const scp = scheme_end == url.npos;
    auto const scheme = url.substr( 0, scheme_end );
    if( !scp && !matches( scheme, "https" ) && !matches( scheme, "ssh" ) ) return {};

    auto const address = url.substr( scp ? 0 : scheme_end + 3 );
    auto const separator = address.find( scp ? ':' : '/' );
    if( separator == address.npos ) return {};

    auto host = address.substr( 0, separator );
    if( host.find_first_of( "/\\?# \t\r\n" ) != host.npos ) return {};
    auto const at = host.rfind( '@' );
    if( at != host.npos ) host.remove_prefix( at + 1 );

    auto const port = host.find( ':' );
    if( port != host.npos )
    {
        if( !valid_port( host.substr( port + 1 ) ) ) return {};
        host = host.substr( 0, port );
    }
    bool_t const ssh_host =
        ( scp || matches( scheme, "ssh" ) ) && matches( host, "ssh.github.com" );
    if( !matches( host, "github.com" ) && !ssh_host ) return {};

    auto path = address.substr( separator + 1 );
    if( !scp ) path = path.substr( 0, path.find_first_of( "?#" ) );
    if( path.ends_with( '/' ) ) path.remove_suffix( 1 );
    if( path.size() >= 4 && matches( path.substr( path.size() - 4 ), ".git" ) )
        path.remove_suffix( 4 );
    return path;
}
} // namespace

motor::string_t orbit::core::github_remote_name( std::string_view const url )
{
    auto const path = github_path( url );
    auto const slash = path.find( '/' );
    if( slash == path.npos || slash == 0 || slash + 1 == path.size() ) return {};

    auto const owner = path.substr( 0, slash );
    auto const name = path.substr( slash + 1 );
    constexpr std::string_view valid =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.";
    if( owner.find_first_not_of( valid ) != owner.npos || owner.find( '.' ) != owner.npos ||
        name == "." || name == ".." || name.find_first_not_of( valid ) != name.npos )
    {
        return {};
    }

    motor::string_t result( path );
    std::ranges::transform( result, result.begin(), lower );
    return result;
}

orbit::core::github_matches_t orbit::core::match_github_remotes(
    orbit::core::scan_result_in_t scan, std::stop_token const & stop )
{
    orbit::core::github_matches_t result;
    for( auto const & repo : scan.repositories )
    {
        if( stop.stop_requested() ) return {};
        auto const config = orbit::core::run_git( repo.path,
            { "--no-optional-locks", "--git-dir=.git", "--work-tree=.", "config", "--local",
                "--includes", "--null", "--get-regexp", "^remote[.].+[.](url|pushurl)$" },
            stop );
        if( stop.stop_requested() ) return {};
        if( config.exit_code == 1 ) continue; // No matching keys.
        if( config.exit_code != 0 )
        {
            // Diagnostics may include authenticated URLs. Expose only the count.
            ++result.unreadable;
            continue;
        }

        // --null separates key LF value records, including repeated remote URLs.
        std::string_view records = config.output;
        while( !records.empty() )
        {
            auto const end = records.find( '\0' );
            if( end == records.npos ) break;
            auto const record = records.substr( 0, end );
            records.remove_prefix( end + 1 );

            auto const separator = record.find( '\n' );
            if( separator == record.npos ) continue;
            auto name = orbit::core::github_remote_name( record.substr( separator + 1 ) );
            if( name.empty() ) continue;

            auto const duplicate = [ & ]( orbit::core::github_checkout_in_t match )
            {
                return match.path == repo.path && match.full_name == name;
            };
            if( std::ranges::none_of( result.checkouts, duplicate ) )
                result.checkouts.push_back( { std::move( name ), repo.path } );
        }
    }
    return result;
}
