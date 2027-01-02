#include <commit_destination.hpp>
#include <typography.h>

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

bool_t fixed_width( ImFont * const font )
{
    ImGui::PushFont( font, 16.f );
    auto const narrow = ImGui::CalcTextSize( "iiiiiiii" ).x;
    auto const wide = ImGui::CalcTextSize( "WWWWWWWW" ).x;
    ImGui::PopFont();
    if( narrow <= 0.f || wide <= 0.f ) throw std::runtime_error( "Missing text metrics" );
    return std::abs( narrow - wide ) < .1f;
}

void_t check_labels( ImFont * const font )
{
    ImGui::PushFont( font, 20.f );
    motor::string_t const name = "feature/##-lange-\xc3\xa4nderung";
    auto const width = ImGui::CalcTextSize( name.c_str() ).x;
    if( orbit::fit_name( name, width ) != name )
        throw std::runtime_error( "Exact fit was shortened" );
    for( float_t space = 0.f; space < width; space += 1.f )
    {
        auto const label = orbit::fit_name( name, space );
        if( ImGui::CalcTextSize( label.c_str() ).x > space )
            throw std::runtime_error( "Oversized label" );
        if( label.empty() ) continue;
        auto const marker = font->IsGlyphInFont( 0x2026 ) ? "\xe2\x80\xa6" : "...";
        if( !label.starts_with( marker ) ) throw std::runtime_error( "Missing ellipsis" );
        auto const suffix = label.substr( std::char_traits< char_t >::length( marker ) );
        if( !name.ends_with( suffix ) || ( !suffix.empty() && ( suffix.front() & 0xc0 ) == 0x80 ) )
            throw std::runtime_error( "Invalid UTF-8 suffix" );
    }
    if( !orbit::fit_name( name, width - 1.f ).ends_with( "nderung" ) )
        throw std::runtime_error( "Lost the end of a long name" );

    orbit::core::status_t status;
    status.branch = name;
    if( orbit::fit_commit_destination( status, 1000.f ) != "Branch  " + name )
        throw std::runtime_error( "A first commit must show the branch name" );
    auto const compact = orbit::fit_commit_destination( status, width );
    if( !compact.starts_with( "Branch  " ) || !compact.ends_with( "nderung" ) ||
        ImGui::CalcTextSize( compact.c_str() ).x > width )
        throw std::runtime_error( "A long destination must fit and retain its suffix" );
    status.detached = true;
    status.branch = "123abcd";
    if( orbit::fit_commit_destination( status, 1000.f ) != "Detached HEAD  123abcd" ||
        orbit::fit_commit_destination( status, ImGui::CalcTextSize( "Detached HEAD" ).x ) !=
            "Detached HEAD" )
        throw std::runtime_error( "Show a detached warning without abbreviating the short ID" );
    ImGui::PopFont();
}

void_t check( orbit::typography_ref_t fonts )
{
    auto const count = ImGui::GetIO().Fonts->Fonts.Size;
    auto * const code = fonts.code();
    for( auto const preset : { orbit::typography_mode::modern, orbit::typography_mode::classic,
             orbit::typography_mode::modern } )
    {
        fonts.mode = preset;
        check_labels( fonts.body() );
        bool_t const classic =
            preset == orbit::typography_mode::classic || !fonts.supports_modern();
        if( !code || !fixed_width( code ) || fonts.code() != code )
            throw std::runtime_error( "Code must retain its fixed-width font" );
        if( fixed_width( fonts.body() ) != classic || fixed_width( fonts.strong() ) != classic )
            throw std::runtime_error( "Wrong interface or emphasis font" );
        if( classic && ( fonts.body() != code || fonts.strong() != code ) )
            throw std::runtime_error( "Classic must restore the original font" );
        if( count != ImGui::GetIO().Fonts->Fonts.Size )
            throw std::runtime_error( "Switching presets must reuse the atlas" );
    }
}
} // namespace

int_t main()
{
    ImGui::CreateContext();
    auto & io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = { 800.f, 600.f };
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    int_t status = 0;
    try
    {
        orbit::typography_t fonts;
        fonts.load( *io.Fonts );
        for( auto const scale : { 1.f, 1.5f } )
        {
            io.DisplayFramebufferScale = { scale, scale };
            ImGui::NewFrame();
            check( fonts );
            ImGui::EndFrame();
        }
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    ImGui::DestroyContext();
    return status;
}
