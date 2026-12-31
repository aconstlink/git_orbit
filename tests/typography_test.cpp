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

void_t check( orbit::typography_ref_t fonts )
{
    auto const count = ImGui::GetIO().Fonts->Fonts.Size;
    auto * const code = fonts.code();
    for( auto const preset : { orbit::typography_mode::modern, orbit::typography_mode::classic,
             orbit::typography_mode::modern } )
    {
        fonts.mode = preset;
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
