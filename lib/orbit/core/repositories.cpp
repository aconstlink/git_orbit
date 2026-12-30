#include <orbit/core/repositories.hpp>

#include <algorithm>
#include <fstream>
#include <optional>
#include <string_view>
#include <utility>

namespace
{
motor::string_t first_line( orbit::core::path_in_t path )
{
    std::error_code ec;
    if( !motor::filesystem::is_regular_file( path, ec ) ) return {};

    std::ifstream input( path, std::ios::binary );
    motor::string_t line;
    if( !std::getline( input, line ) ) return {};
    if( line.ends_with( '\r' ) ) line.pop_back();

    return line;
}

std::optional< orbit::core::repository_t > read_repository( orbit::core::path_in_t path )
{
    std::error_code ec;
    auto git_dir = path / ".git";
    if( motor::filesystem::is_regular_file( git_dir, ec ) )
    {
        constexpr std::string_view prefix = "gitdir: ";
        auto const link = first_line( git_dir );
        if( !link.starts_with( prefix ) || link.size() == prefix.size() ) return {};

        // Relative worktree pointers are relative to the file's parent.
        auto const target = link.substr( prefix.size() );
        git_dir = path / orbit::core::path_t( std::u8string( target.begin(), target.end() ) );
    }

    auto const head = first_line( git_dir / "HEAD" );
    constexpr std::string_view ref = "ref: refs/heads/";
    auto const name = path.filename().u8string();
    orbit::core::repository_t repo{ path, motor::string_t( name.begin(), name.end() ), {} };

    if( head.starts_with( ref ) && head.size() > ref.size() )
    {
        repo.branch = head.substr( ref.size() );
    }
    else if( ( head.size() == 40 || head.size() == 64 ) &&
             head.find_first_not_of( "0123456789abcdefABCDEF" ) == motor::string_t::npos )
    {
        repo.detached = true;
        repo.branch = head.substr( 0, 7 );
    }
    else
    {
        return {};
    }

    return repo;
}
} // namespace

orbit::core::scan_result_t orbit::core::scan_repositories( orbit::core::path_in_t root )
{
    std::error_code ec;
    if( !motor::filesystem::is_directory( root, ec ) )
        return { {}, "Cannot open the repository folder." };

    auto folder = motor::filesystem::absolute( root, ec ).lexically_normal();
    if( ec ) return { {}, "Cannot resolve the repository folder." };
    if( !folder.has_filename() && folder != folder.root_path() ) folder = folder.parent_path();

    orbit::core::scan_result_t result;
    if( auto repo = read_repository( folder ) )
    {
        result.repositories.push_back( std::move( *repo ) );
        return result;
    }

    for( motor::filesystem::directory_iterator it( folder, ec ), end; !ec && it != end;
        it.increment( ec ) )
    {
        std::error_code entry_error;
        if( !it->is_directory( entry_error ) ) continue;

        if( auto repo = read_repository( it->path() ) )
        {
            result.repositories.push_back( std::move( *repo ) );
        }
    }

    if( ec ) result.error = "Could not read all entries in the repository folder.";
    std::ranges::sort( result.repositories, {}, &orbit::core::repository_t::name );
    return result;
}
