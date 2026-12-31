#include <orbit/core/submodules.h>
#include <orbit/core/git.h>

#include <algorithm>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

void_t append_checkout( orbit::core::scan_result_ref_t result, orbit::core::path_in_t parent,
    std::string_view const name )
{
    // Do not follow a gitlink or a parent directory replaced by a symlink.
    auto path = parent;
    std::error_code ec;
    auto remaining = name;
    while( true )
    {
        auto const slash = remaining.find( '/' );
        auto const part = remaining.substr( 0, slash );
        if( part.empty() || part == "." || part == ".." || part == ".git" ) return;
#if defined( _WIN32 )
        if( part.find_first_of( "\\:" ) != part.npos ) return;
#endif
        path /= std::u8string( part.begin(), part.end() );
        if( !motor::filesystem::is_directory( motor::filesystem::symlink_status( path, ec ) ) )
            return;
        if( slash == remaining.npos ) break;
        remaining.remove_prefix( slash + 1 );
    }

    auto const marker = motor::filesystem::symlink_status( path / ".git", ec );
    if( !motor::filesystem::is_regular_file( marker ) &&
        !motor::filesystem::is_directory( marker ) )
        return;

    auto checkout = orbit::core::scan_repositories( path );
    if( checkout.repositories.empty() || checkout.repositories.front().path != path ) return;
    auto & repo = checkout.repositories.front();
    repo.name = name;
    result.repositories.push_back( std::move( repo ) );
}
} // namespace

orbit::core::scan_result_t orbit::core::read_submodules(
    orbit::core::path_in_t root, std::stop_token const & stop )
{
    std::error_code ec;
    auto const parent = motor::filesystem::absolute( root, ec ).lexically_normal();
    if( ec || root.empty() ) return { {}, "Cannot resolve repository path." };

    // The index identifies submodules even if their working copies are clean.
    // Read local metadata only, without invoking submodule helpers or fetching.
    auto index = orbit::core::run_git( parent,
        { "--no-optional-locks", "--git-dir=.git", "--work-tree=.", "-c", "core.fsmonitor=false",
            "ls-files", "--stage", "-z" },
        stop );
    if( index.exit_code != 0 )
    {
        if( index.error.empty() ) index.error = "Unable to list submodules.";
        return { {}, std::move( index.error ) };
    }

    orbit::core::scan_result_t result;
    std::string_view records( index.output );
    while( !records.empty() )
    {
        if( stop.stop_requested() ) return {};
        auto const end = records.find( '\0' );
        if( end == records.npos ) return { {}, "Incomplete Git index record." };
        auto const entry = records.substr( 0, end );
        records.remove_prefix( end + 1 );
        if( !entry.starts_with( "160000 " ) ) continue;
        auto const tab = entry.find( '\t' );
        if( tab == entry.npos ) return { {}, "Incomplete Git submodule record." };
        auto const name = entry.substr( tab + 1 );
        // Multiple index stages for one conflicted gitlink are adjacent.
        if( !result.repositories.empty() && result.repositories.back().name == name ) continue;
        append_checkout( result, parent, name );
    }
    std::ranges::sort( result.repositories, {}, &orbit::core::repository_t::name );
    return result;
}
