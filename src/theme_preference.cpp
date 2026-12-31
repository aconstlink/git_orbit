#include <theme_preference.h>
#include <preferences.hpp>

#include <string_view>

namespace
{
using namespace motor::core::types;

constexpr char_cptr_t theme_file = "theme.txt";
constexpr char_cptr_t typography_file = "typography.txt";
constexpr char_cptr_t navigation_file = "navigation.txt";

bool_t preference_is( char_cptr_t const name, std::string_view const expected )
{
    auto const data = orbit::preferences::read( name, 16 );
    std::string_view value = data;
    if( value.ends_with( "\r\n" ) )
        value.remove_suffix( 2 );
    else if( value.ends_with( '\n' ) )
        value.remove_suffix( 1 );
    return value == expected;
}
} // namespace

orbit::theme_mode orbit::load_theme_preference()
{
    return preference_is( theme_file, "light" ) ? orbit::theme_mode::light
                                                : orbit::theme_mode::dark;
}

bool_t orbit::save_theme_preference( orbit::theme_mode const mode )
{
    return orbit::preferences::write(
        theme_file, mode == orbit::theme_mode::light ? "light\n" : "dark\n" );
}

orbit::typography_mode orbit::load_typography_preference()
{
    return preference_is( typography_file, "classic" ) ? orbit::typography_mode::classic
                                                       : orbit::typography_mode::modern;
}

bool_t orbit::save_typography_preference( orbit::typography_mode const mode )
{
    return orbit::preferences::write(
        typography_file, mode == orbit::typography_mode::classic ? "classic\n" : "modern\n" );
}

bool_t orbit::load_navigation_collapsed()
{
    return preference_is( navigation_file, "collapsed" );
}

bool_t orbit::save_navigation_collapsed( bool_t const collapsed )
{
    return orbit::preferences::write( navigation_file, collapsed ? "collapsed\n" : "expanded\n" );
}
