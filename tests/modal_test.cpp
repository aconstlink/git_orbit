#include <modal.hpp>

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

constexpr auto shade = IM_COL32( 19, 31, 53, 88 );

void_t check( bool_t const passed, char_cptr_t const description )
{
    if( !passed ) throw std::runtime_error( description );
}

void_t verify_backdrop( ImDrawData const & data, ImVec2 const dialog )
{
    double_t area = 0.0;
    for( auto const * list : data.CmdLists )
    {
        uint_t next = 0;
        for( auto const & cmd : list->CmdBuffer )
        {
            check( cmd.IdxOffset == next, "Motor consumes draw commands in index order" );
            next += cmd.ElemCount;
        }
        for( int_t i = 0; i + 2 < list->IdxBuffer.Size; i += 3 )
        {
            auto const & a = list->VtxBuffer[ list->IdxBuffer[ i ] ];
            auto const & b = list->VtxBuffer[ list->IdxBuffer[ i + 1 ] ];
            auto const & c = list->VtxBuffer[ list->IdxBuffer[ i + 2 ] ];
            if( a.col != shade || b.col != shade || c.col != shade ) continue;
            area += 0.5 * std::abs( ( b.pos.x - a.pos.x ) * ( c.pos.y - a.pos.y ) -
                                    ( b.pos.y - a.pos.y ) * ( c.pos.x - a.pos.x ) );
        }
    }
    auto const viewport = data.DisplaySize;
    check( std::abs( area - ( viewport.x * viewport.y - dialog.x * dialog.y ) ) < 1.0,
        "Shade the area around the dialog exactly once" );
}

void_t exercise( float_t const scale, ImVec2 const pixels )
{
    auto & io = ImGui::GetIO();
    io.DisplayFramebufferScale = { scale, scale };
    io.DisplaySize = { pixels.x / scale, pixels.y / scale };
    auto const original = ImGui::GetStyleColorVec4( ImGuiCol_ModalWindowDimBg );
    ImGui::GetStyle().Colors[ ImGuiCol_ModalWindowDimBg ] = ImGui::ColorConvertU32ToFloat4( shade );
    for( int_t i = 0; i < 6; ++i )
    {
        ImGui::NewFrame();
        ImGui::Begin( "Repositories" );
        if( i == 0 ) ImGui::OpenPopup( "Workspaces" );
        ImGui::SetNextWindowSize( { 280.f, 240.f } );
        ImGui::SetNextWindowPos(
            ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, { .5f, .5f } );
        ImVec2 size{};
        auto const visible = orbit::begin_modal( "Workspaces", ImGuiWindowFlags_NoResize );
        check( visible == ( i < 5 ), "Modal should open and close normally" );
        check(
            ImGui::GetColorU32( ImGuiCol_ModalWindowDimBg ) == shade, "Restore the theme color" );
        if( visible )
        {
            size = ImGui::GetWindowSize();
            if( ImGui::BeginChild( "Workspace details" ) )
                ImGui::TextUnformatted( "Current checkout" );
            ImGui::EndChild();
            if( i == 4 ) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::End();
        // EndFrame alone misses the assertion in RenderDimmedBackgroundBehindWindow.
        ImGui::Render();
        if( i == 2 || i == 3 ) verify_backdrop( *ImGui::GetDrawData(), size );
    }
    ImGui::GetStyle().Colors[ ImGuiCol_ModalWindowDimBg ] = original;
}
} // namespace

int_t main()
{
    ImGui::CreateContext();
    auto & io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    int_t status = 0;
    try
    {
        exercise( 1.f, { 1080, 680 } );
        exercise( 1.25f, { 1619, 1021 } );
        exercise( 1.5f, { 1620, 1020 } );
        exercise( 1.75f, { 925, 721 } );
        exercise( 2.f, { 2160, 1360 } );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    ImGui::DestroyContext();
    return status;
}
