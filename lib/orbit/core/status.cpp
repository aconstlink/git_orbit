#include <orbit/core/status.h>
#include <orbit/core/git.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

orbit::core::status_t failure( motor::string_t message )
{
    orbit::core::status_t result;
    result.error = std::move( message );
    return result;
}

std::string_view consume( std::string_view & data, char_t const delimiter )
{
    auto const end = data.find( delimiter );
    if( end == std::string_view::npos ) return {};

    auto const value = data.substr( 0, end );
    data.remove_prefix( end + 1 );
    return value;
}

// Porcelain v2 with -z gives us the current branch, full blob IDs and unquoted
// paths together. Only split the fixed fields, since a path can start with spaces.
orbit::core::status_t parse_status( std::string_view data )
{
    orbit::core::status_t result;
    std::string_view oid;
    while( !data.empty() )
    {
        auto record = consume( data, '\0' );
        if( record.size() < 3 || record[ 1 ] != ' ' )
            return failure( "Invalid Git status record." );

        auto const type = record.front();
        if( type == '#' )
        {
            constexpr std::string_view head = "# branch.head ";
            constexpr std::string_view upstream = "# branch.upstream ";
            if( record.starts_with( upstream ) ) result.upstream = record.substr( upstream.size() );
            constexpr std::string_view object = "# branch.oid ";
            if( record.starts_with( head ) ) result.branch = record.substr( head.size() );
            if( record.starts_with( object ) ) oid = record.substr( object.size() );
            if( record.starts_with( head ) || record.starts_with( object ) )
            {
                result.index_state.append( record ).push_back( '\0' );
            }
            continue;
        }

        record.remove_prefix( 2 );
        if( type == '?' )
        {
            result.untracked.emplace_back( record );
            continue;
        }
        if( type == '!' ) continue;
        if( type != '1' && type != '2' && type != 'u' )
            return failure( "Unknown Git status record." );

        // Ordinary entries: XY, submodule, HEAD/index/worktree modes, HEAD/index IDs.
        // Renames also carry a score. Unmerged entries have nine fields before the path.
        std::array< std::string_view, 9 > fields;
        std::size_t const count = type == 'u' ? 9 : type == '2' ? 8 : 7;
        for( std::size_t i = 0; i < count; ++i )
        {
            fields[ i ] = consume( record, ' ' );
            if( fields[ i ].empty() ) return failure( "Incomplete Git status record." );
        }
        if( fields[ 0 ].size() != 2 || record.empty() )
            return failure( "Invalid Git status path." );

        if( type == 'u' )
        {
            result.conflicted = true;
            result.unstaged.emplace_back( record );
            continue;
        }

        auto const xy = fields[ 0 ];
        std::string_view source;
        if( type == '2' )
        {
            source = consume( data, '\0' );
            if( source.empty() ) return failure( "Missing source path in Git status." );
            if( xy.front() == 'R' ) result.renames.emplace( record, source );
        }

        if( xy.front() != '.' )
        {
            result.staged.emplace_back( record );
            auto & state = result.index_state;
            state.push_back( xy.front() );
            state.append( fields[ 3 ] ).push_back( '\0' );
            state.append( fields[ 6 ] ).push_back( '\0' );
            state.append( record ).push_back( '\0' );
            state.append( source ).push_back( '\0' );
        }
        if( xy.back() != '.' ) result.unstaged.emplace_back( record );
    }
    if( result.branch.empty() || oid.empty() )
        return failure( "Git did not report the current HEAD." );
    if( oid != "(initial)" ) result.head = oid;
    result.detached = result.branch == "(detached)";
    if( result.detached ) result.branch = oid.substr( 0, 7 );
    return result;
}
} // namespace

orbit::core::status_t orbit::core::read_status(
    orbit::core::path_in_t root, std::stop_token const & stop )
{
    auto git = orbit::core::run_git( root,
        { "--no-optional-locks", "--git-dir=.git", "--work-tree=.", "-c", "core.fsmonitor=false",
            "status", "--porcelain=v2", "--branch", "--no-ahead-behind", "-z",
            "--untracked-files=all", "--renames", "--ignore-submodules=none" },
        stop );

    if( git.exit_code != 0 )
    {
        if( git.error.empty() )
        {
            git.error = "Git status failed with exit code " + motor::to_string( git.exit_code );
        }
        return failure( std::move( git.error ) );
    }
    return parse_status( git.output );
}
