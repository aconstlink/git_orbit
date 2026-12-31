#include <favorites.h>
#include <preferences.hpp>

#include <algorithm>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
using namespace motor::core::types;

constexpr char_cptr_t favorites_file = "favorites.txt";
constexpr std::size_t max_bytes = 1024 * 1024;
} // namespace

orbit::favorite_paths_t orbit::load_favorites()
{
    auto const data = orbit::preferences::read( favorites_file, max_bytes );
    std::string_view remaining = data;
    orbit::favorite_paths_t paths;
    while( !remaining.empty() )
    {
        auto const end = remaining.find( '\n' );
        auto line = remaining.substr( 0, end );
        remaining.remove_prefix( end == remaining.npos ? remaining.size() : end + 1 );
        if( line.ends_with( '\r' ) ) line.remove_suffix( 1 );
        if( line.empty() || line.find_first_of( "\r\0", 0, 2 ) != line.npos ) continue;

        try
        {
            orbit::core::path_t path( std::u8string( line.begin(), line.end() ) );
            if( path.is_absolute() ) paths.emplace( std::move( path ) );
        } catch( std::system_error const & )
        {
            // Skip a path the platform cannot decode. Other favorites remain usable.
        }
    }
    return paths;
}

bool_t orbit::save_favorites( orbit::favorite_paths_t const & paths )
{
    motor::sstring_t data;
    for( auto const & path : paths )
    {
        if( !path.is_absolute() ) return false;
        try
        {
            auto const bytes = path.u8string();
            if( bytes.find_first_of( u8"\r\n\0", 0, 3 ) != bytes.npos ||
                bytes.size() >= max_bytes - data.size() )
                return false;
            data.append( reinterpret_cast< char_cptr_t >( bytes.data() ), bytes.size() );
            data.push_back( '\n' );
        } catch( std::system_error const & )
        {
            return false;
        }
    }
    return orbit::preferences::write( favorites_file, data );
}

void_t orbit::sort_favorites( motor::vector< orbit::core::repository_t > & repositories,
    orbit::favorite_paths_t const & favorites )
{
    std::ranges::sort( repositories,
        []( orbit::core::repository_in_t a, orbit::core::repository_in_t b )
    { return a.name != b.name ? a.name < b.name : a.path < b.path; } );
    if( !favorites.empty() )
        std::ranges::stable_partition( repositories,
            [ &favorites ]( orbit::core::repository_in_t repo )
        { return favorites.contains( repo.path ); } );
}
