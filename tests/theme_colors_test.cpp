#include <theme.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

double_t luminance( ImVec4 const & color )
{
    auto const linear = []( double_t const channel )
    {
        return channel <= 0.04045 ? channel / 12.92 : std::pow( ( channel + 0.055 ) / 1.055, 2.4 );
    };
    return 0.2126 * linear( color.x ) + 0.7152 * linear( color.y ) + 0.0722 * linear( color.z );
}

void_t readable( ImVec4 const & text, ImVec4 const & surface, char_cptr_t const description )
{
    auto const a = luminance( text ) + 0.05;
    auto const b = luminance( surface ) + 0.05;
    if( std::max( a, b ) / std::min( a, b ) < 4.5 ) throw std::runtime_error( description );
}

void_t check_theme( orbit::theme_ref_t theme, orbit::theme_mode const mode )
{
    theme.apply( mode );
    auto const & colors = ImGui::GetStyle().Colors;
    auto const & text = colors[ ImGuiCol_Text ];
    bool_t const light = luminance( colors[ ImGuiCol_WindowBg ] ) > luminance( text );
    if( light != ( mode == orbit::theme_mode::light ) || theme.mode != mode )
        throw std::runtime_error( "Wrong active theme" );

    for( auto const background : { ImGuiCol_WindowBg, ImGuiCol_ChildBg, ImGuiCol_PopupBg,
             ImGuiCol_FrameBg, ImGuiCol_TableRowBgAlt } )
    {
        for( auto const & foreground :
            { text, theme.muted, theme.accent, theme.info, theme.warning, theme.negative } )
            readable( foreground, colors[ background ], "Panel or diff text contrast" );
    }
    for( auto const background :
        { ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive, ImGuiCol_Header,
            ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive, ImGuiCol_TextSelectedBg } )
        readable( text, colors[ background ], "Control or selection contrast" );

    readable( text, theme.file_selection, "Selected file path contrast" );
    readable( theme.accent, theme.file_selection, "Selected new file marker contrast" );
    readable( text, theme.diff_added, "Added line contrast" );
    readable( text, theme.diff_removed, "Removed line contrast" );
    readable( text, theme.transcript, "Console contrast" );
    for( auto const & background :
        { theme.primary, theme.primary_hovered, theme.secondary, theme.secondary_hovered } )
        readable( theme.on_action, background, "Action button contrast" );
}
} // namespace

int_t main()
{
    ImGui::CreateContext();
    int_t status = 0;
    try
    {
        orbit::theme_t theme;
        check_theme( theme, orbit::theme_mode::dark );
        check_theme( theme, orbit::theme_mode::light );
        check_theme( theme, orbit::theme_mode::dark );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    ImGui::DestroyContext();
    return status;
}
