#include <orbit/core/files.h>
#include <orbit/core/git.h>

#include <algorithm>
#include <fstream>
#include <string_view>
#include <utility>

orbit::core::project_tree_t orbit::core::read_project_tree(
    orbit::core::path_in_t root, std::stop_token const & stop )
{
    auto result = orbit::core::run_git( root,
        { "--no-optional-locks", "--git-dir=.git", "--work-tree=.", "-c", "core.fsmonitor=false",
            "ls-files", "-z", "--cached", "--others", "--exclude-standard" },
        stop );
    if( result.exit_code != 0 )
    {
        if( result.error.empty() ) result.error = "Unable to list repository files.";
        return { {}, std::move( result.error ) };
    }

    orbit::core::project_tree_t tree;
    std::string_view remaining( result.output );
    while( !remaining.empty() )
    {
        if( stop.stop_requested() ) return {};
        auto const end = remaining.find( '\0' );
        if( end == remaining.npos ) return { {}, "Incomplete Git file list." };

        auto path = remaining.substr( 0, end );
        remaining.remove_prefix( end + 1 );
        // An untracked nested checkout is reported as a single name ending in '/'.
        if( path.ends_with( '/' ) ) path.remove_suffix( 1 );
        if( path.empty() ) continue;

        auto folder = tree.folders.try_emplace( "" ).first;
        for( auto slash = path.find( '/' ); slash != path.npos;
            slash = path.find( '/', slash + 1 ) )
        {
            auto const [ child, added ] =
                tree.folders.try_emplace( motor::string_t( path.substr( 0, slash ) ) );
            if( added ) folder->second.directories.push_back( child->first );
            folder = child;
        }
        folder->second.files.emplace_back( path );
    }

    // Git lists untracked files separately and may repeat conflicted index entries.
    for( auto & [ path, folder ] : tree.folders )
    {
        if( stop.stop_requested() ) return {};
        std::ranges::sort( folder.directories );
        std::ranges::sort( folder.files );
        folder.files.erase(
            std::unique( folder.files.begin(), folder.files.end() ), folder.files.end() );
    }
    return tree;
}

orbit::core::file_preview_t orbit::core::read_project_file(
    orbit::core::path_in_t root, motor::string_in_t path, std::stop_token const & stop )
{
    if( root.empty() || path.empty() || path.find( '\0' ) != path.npos )
        return { {}, "Invalid repository path." };
#if defined( _WIN32 )
    if( path.find_first_of( "\\:" ) != path.npos ) return { {}, "Invalid repository path." };
#endif

    // A tracked parent directory may have been replaced by a link in the working tree.
    auto file = root;
    std::error_code ec;
    std::string_view remaining( path );
    while( true )
    {
        if( stop.stop_requested() ) return {};
        auto const slash = remaining.find( '/' );
        auto const part = remaining.substr( 0, slash );
        if( part.empty() || part == "." || part == ".." || part == ".git" )
            return { {}, "Invalid repository path." };

        file /= std::u8string( part.begin(), part.end() );
        auto const type = motor::filesystem::symlink_status( file, ec ).type();
        if( ec || type == motor::filesystem::file_type::not_found )
            return { {}, "File unavailable in the working tree." };
        if( slash == remaining.npos )
        {
            if( type != motor::filesystem::file_type::regular )
                return { {}, "No preview for links, submodules or special files." };
            break;
        }
        if( type != motor::filesystem::file_type::directory )
            return { {}, "Cannot preview a file through a link or a missing folder." };
        remaining.remove_prefix( slash + 1 );
    }

    constexpr std::size_t limit = 1024 * 1024;
    auto const size = motor::filesystem::file_size( file, ec );
    if( ec ) return { {}, "Cannot determine file size." };
    if( size > limit ) return { {}, "Text preview is limited to 1 MiB." };

    std::ifstream input( file, std::ios::binary );
    motor::string_t text( std::size_t( size ), '\0' );
    if( !input.read( text.data(), std::streamsize( size ) ) )
        return { {}, "Cannot read the working tree file." };
    if( text.find( '\0' ) != text.npos ) return { {}, "Binary file. No text preview." };
    return { std::move( text ), {} };
}
