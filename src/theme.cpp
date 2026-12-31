#include <theme.h>

#include <algorithm>

namespace
{
using namespace motor::core::types;

constexpr ImVec4 rgb( uint_t const value )
{
    return { float_t( value >> 16 ) / 255.f, float_t( ( value >> 8 ) & 255 ) / 255.f,
        float_t( value & 255 ) / 255.f, 1.f };
}
} // namespace

void_t orbit::theme::apply( orbit::theme_mode const preset )
{
    mode = preset;
    bool_t const light = mode == orbit::theme_mode::light;
    if( light )
        ImGui::StyleColorsLight();
    else
        ImGui::StyleColorsDark();

    auto const color = [ light ]( uint_t const dark_rgb, uint_t const light_rgb )
    {
        return rgb( light ? light_rgb : dark_rgb );
    };

    accent = color( 0x6ee3c9, 0x006452 );
    muted = color( 0x9eafc6, 0x485d72 );
    warning = color( 0xffc77d, 0x824400 );
    info = color( 0x96c2ff, 0x17509d );
    negative = color( 0xff9191, 0xb0243b );
    staged_header = color( 0x184241, 0xd9f2ea );
    worktree_header = color( 0x453526, 0xffefd7 );
    diff_added = color( 0x173d32, 0xd6f5df );
    diff_removed = color( 0x492631, 0xffdfe3 );
    transcript = color( 0x0a0e15, 0xf3f7fb );
    primary = color( 0x176659, 0x096657 );
    primary_hovered = color( 0x197769, 0x087564 );
    secondary = color( 0x754c24, 0x854700 );
    secondary_hovered = color( 0x8e5c27, 0x98590e );
    on_action = rgb( 0xffffff );

    auto & colors = ImGui::GetStyle().Colors;
    colors[ ImGuiCol_Text ] = color( 0xf2f6fb, 0x182b40 );
    colors[ ImGuiCol_TextDisabled ] = muted;
    colors[ ImGuiCol_WindowBg ] = color( 0x0e131c, 0xe9eff5 );
    colors[ ImGuiCol_ChildBg ] = color( 0x151b27, 0xffffff );
    colors[ ImGuiCol_PopupBg ] = color( 0x1b2533, 0xffffff );
    colors[ ImGuiCol_Border ] = color( 0x384a62, 0xc3cfdb );
    colors[ ImGuiCol_FrameBg ] = color( 0x1f2938, 0xeaf0f6 );
    colors[ ImGuiCol_FrameBgHovered ] = color( 0x283b51, 0xdce9f4 );
    colors[ ImGuiCol_FrameBgActive ] = color( 0x2a4357, 0xd4e5f2 );
    colors[ ImGuiCol_TitleBg ] = colors[ ImGuiCol_FrameBg ];
    colors[ ImGuiCol_TitleBgActive ] = color( 0x203648, 0xdbe8f2 );
    colors[ ImGuiCol_CheckMark ] = accent;
    colors[ ImGuiCol_CheckboxSelectedBg ] = staged_header;
    colors[ ImGuiCol_Button ] = color( 0x243647, 0xdbe5ef );
    colors[ ImGuiCol_ButtonHovered ] = color( 0x2e5263, 0xc9dce9 );
    colors[ ImGuiCol_ButtonActive ] = color( 0x266366, 0xb7d4e5 );
    colors[ ImGuiCol_Header ] = color( 0x194047, 0xd1eee9 );
    colors[ ImGuiCol_HeaderHovered ] = color( 0x244556, 0xdcecf7 );
    colors[ ImGuiCol_HeaderActive ] = color( 0x20515c, 0xcae6e9 );
    colors[ ImGuiCol_Separator ] = color( 0x3d526e, 0xbccbd9 );
    colors[ ImGuiCol_SeparatorHovered ] = colors[ ImGuiCol_SeparatorActive ] = accent;
    colors[ ImGuiCol_ResizeGripHovered ] = colors[ ImGuiCol_ResizeGripActive ] = accent;
    colors[ ImGuiCol_ScrollbarBg ] = colors[ ImGuiCol_WindowBg ];
    colors[ ImGuiCol_ScrollbarGrab ] = color( 0x485970, 0xa2b4c6 );
    colors[ ImGuiCol_ScrollbarGrabHovered ] = muted;
    colors[ ImGuiCol_ScrollbarGrabActive ] = accent;
    colors[ ImGuiCol_TextLink ] = info;
    colors[ ImGuiCol_TextSelectedBg ] = color( 0x285574, 0xbadbf5 );
    colors[ ImGuiCol_TableHeaderBg ] = colors[ ImGuiCol_FrameBg ];
    colors[ ImGuiCol_TableRowBgAlt ] = color( 0x192331, 0xf5f8fb );
    colors[ ImGuiCol_TableBorderStrong ] = colors[ ImGuiCol_Border ];
    colors[ ImGuiCol_TableBorderLight ] = colors[ ImGuiCol_FrameBg ];
    colors[ ImGuiCol_NavCursor ] = info;
    colors[ ImGuiCol_PlotHistogram ] = accent;
}

orbit::typography_mode orbit::theme::draw_typography( bool_t const saved ) const
{
    auto next = fonts.mode;
    ImGui::PushFont( fonts.strong(), 0.f );
    if( ImGui::Button( "Aa", { typography_button_width, 0 } ) ) ImGui::OpenPopup( "Typography" );
    ImGui::PopFont();
    ImGui::SetItemTooltip( "Typography" );
    auto const anchor = ImGui::GetItemRectMax();
    ImGui::SetNextWindowPos( { anchor.x, anchor.y + 5.f }, ImGuiCond_Appearing, { 1.f, 0.f } );
    ImGui::SetNextWindowSize( { std::min( 310.f, ImGui::GetIO().DisplaySize.x - 16.f ), 0.f } );
    ImGui::PushStyleVar( ImGuiStyleVar_PopupRounding, 8.f );
    bool_t const open = ImGui::BeginPopup( "Typography" );
    ImGui::PopStyleVar();
    if( !open ) return next;

    ImGui::PushFont( fonts.strong(), 19.f );
    ImGui::TextUnformatted( "Typography" );
    ImGui::PopFont();
    bool_t const modern = fonts.supports_modern() && fonts.mode == orbit::typography_mode::modern;
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 5, 3 } );
    ImGui::BeginDisabled( !fonts.supports_modern() );
    if( ImGui::RadioButton( "Modern", modern ) ) next = orbit::typography_mode::modern;
    ImGui::EndDisabled();
    ImGui::SameLine( 0, 24.f );
    if( ImGui::RadioButton( "Classic", !modern ) ) next = orbit::typography_mode::classic;
    ImGui::PopStyleVar();
    ImGui::PushStyleColor( ImGuiCol_Text, muted );
    ImGui::TextWrapped( "%s", !fonts.supports_modern() ? "System font unavailable. Using Classic."
                              : modern                 ? "Proportional UI, monospace code."
                                                       : "Monospace throughout gitOrbit." );
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 6, 5 } );
    ImGui::PushFont( fonts.strong(), 0.f );
    ImGui::TextUnformatted( "Preview" );
    ImGui::PopFont();
    ImGui::TextUnformatted( "Adjust camera speed" );
    ImGui::PushFont( fonts.code(), 0.f );
    ImGui::TextColored( accent, "float speed = 0.25f;" );
    ImGui::PopFont();
    ImGui::PopStyleVar();
    if( !saved )
    {
        ImGui::PushStyleColor( ImGuiCol_Text, warning );
        ImGui::TextWrapped( "Could not save this choice. It applies to this session only." );
        ImGui::PopStyleColor();
    }
    ImGui::EndPopup();
    return next;
}

void_t orbit::theme::push_action( bool_t const use_secondary ) const
{
    ImGui::PushStyleColor( ImGuiCol_Text, on_action );
    ImGui::PushStyleColor( ImGuiCol_Button, use_secondary ? secondary : primary );
    ImGui::PushStyleColor(
        ImGuiCol_ButtonHovered, use_secondary ? secondary_hovered : primary_hovered );
    ImGui::PushStyleColor( ImGuiCol_ButtonActive, use_secondary ? secondary : primary );
}

void_t orbit::theme::pop_action()
{
    ImGui::PopStyleColor( 4 );
}
