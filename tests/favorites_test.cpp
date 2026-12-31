#include <favorites.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const description )
{
    if( !passed ) throw std::runtime_error( description );
}

void_t set_config_home( orbit::core::path_in_t path )
{
#if defined( _WIN32 )
    check( _wputenv_s( L"LOCALAPPDATA", path.c_str() ) == 0, "Cannot isolate LOCALAPPDATA" );
#else
    check( setenv( "XDG_CONFIG_HOME", path.c_str(), 1 ) == 0, "Cannot isolate XDG_CONFIG_HOME" );
#endif
}

void_t exercise( orbit::core::path_in_t root )
{
    auto const config = root / u8"local \u00fc";
    auto const file = config / "gitOrbit" / "favorites.txt";
    set_config_home( config );
    check( orbit::load_favorites().empty() && !motor::filesystem::exists( config ),
        "A missing favorites file is read-only" );

    auto const first = root / "one" / "app";
    auto const second = root / u8"two \u00fc \u65e5" / "app";
    auto const other = root / "elsewhere" / "another project";
    orbit::favorite_paths_t paths{ first, second, other };
    check( orbit::save_favorites( paths ) && orbit::load_favorites() == paths &&
               !motor::filesystem::exists( other ),
        "Full UTF-8 paths, spaces and offline checkouts survive a round trip" );
    paths.erase( first );
    check( orbit::save_favorites( paths ) && orbit::load_favorites() == paths,
        "Unpinning one checkout keeps its namesake and favorites outside the scan" );
    check( !orbit::save_favorites( { "relative" } ) && orbit::load_favorites() == paths,
        "An invalid save must preserve previous favorites" );

    auto const bytes = second.u8string();
    auto const name = motor::sstring_t( bytes.begin(), bytes.end() );
    std::ofstream( file, std::ios::binary ) << "relative\r\n"
                                            << name << "\r\n"
                                            << name << '\0' << "bad\n"
                                            << name;
    check( orbit::load_favorites() == orbit::favorite_paths_t{ second },
        "Ignore relative, malformed and duplicate paths" );
    check( orbit::save_favorites( {} ) && orbit::load_favorites().empty(),
        "Remove the final favorite" );

    motor::filesystem::remove( file );
    motor::filesystem::create_directory( file );
    check( !orbit::save_favorites( paths ) && orbit::load_favorites().empty() &&
               motor::filesystem::is_directory( file ),
        "Keep a non-regular settings file intact" );

    set_config_home( "relative" );
#if !defined( _WIN32 )
    check( unsetenv( "HOME" ) == 0, "Cannot clear HOME" );
#endif
    check( !orbit::save_favorites( paths ) && orbit::load_favorites().empty(),
        "Never use a relative preference directory" );
}

void_t check_order( orbit::core::path_in_t root )
{
    auto const one = root / "one" / "app";
    auto const two = root / "two" / "app";
    auto const alpha = root / "alpha";
    auto const beta = root / "beta";
    motor::vector< orbit::core::repository_t > repos{ { beta, "beta", "main" },
        { two, "app", "dev" }, { one, "app", "main" }, { alpha, "alpha", "topic" } };
    orbit::favorite_paths_t favorites{ beta, two, root / "outside" };

    orbit::sort_favorites( repos, favorites );
    check( repos.size() == 4 && repos[ 0 ].path == two && repos[ 0 ].branch == "dev" &&
               repos[ 1 ].path == beta && repos[ 2 ].path == alpha && repos[ 3 ].path == one,
        "Pin exact paths first and sort each group by name" );
    favorites.erase( two );
    orbit::sort_favorites( repos, favorites );
    check( repos[ 0 ].path == beta && repos[ 1 ].path == alpha && repos[ 2 ].path == one &&
               repos[ 3 ].path == two,
        "Unpinning a checkout restores it to its alphabetical position" );
    orbit::sort_favorites( repos, {} );
    check( repos[ 0 ].path == alpha && repos[ 1 ].path == one && repos[ 2 ].path == two &&
               repos[ 3 ].path == beta,
        "Restore alphabetical order after unpinning all checkouts" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-favorites-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    auto const previous = motor::filesystem::current_path();
    int_t status = 0;
    try
    {
        motor::filesystem::current_path( root );
        exercise( root );
        check_order( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    motor::filesystem::current_path( previous );
    motor::filesystem::remove_all( root );
    return status;
}
