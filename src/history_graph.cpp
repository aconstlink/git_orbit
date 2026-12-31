#include <history_graph.h>

#include <algorithm>
#include <cmath>
#include <string_view>

namespace
{
using namespace motor::core::types;

ImVec4 lane_color( orbit::theme_in_t theme, std::size_t const lane )
{
    switch( lane % 5 )
    {
    case 0:
        return theme.accent;
    case 1:
        return theme.info;
    case 2:
        return theme.warning;
    case 3:
        return theme.mode == orbit::theme_mode::light ? ImVec4{ .47f, .22f, .72f, 1 }
                                                      : ImVec4{ .80f, .65f, 1.f, 1 };
    default:
        return theme.negative;
    }
}

ImU32 tint( ImVec4 color, float_t const opacity )
{
    color.w = opacity;
    return ImGui::GetColorU32( color );
}

// Draw literal strings, including ## sequences. Clip on a glyph boundary.
void_t fit( ImVec2 const pos, float_t const width, ImU32 const ink, std::string_view const text )
{
    if( text.empty() || width <= 0 ) return;
    auto * draw = ImGui::GetWindowDrawList();
    auto const end = text.data() + text.size();
    if( ImGui::CalcTextSize( text.data(), end ).x <= width )
    {
        draw->AddText( pos, ink, text.data(), end );
        return;
    }
    auto const dots = ImGui::CalcTextSize( "..." ).x;
    if( width < dots ) return;
    char_cptr_t remaining;
    auto const size = ImGui::GetFont()->CalcTextSizeA(
        ImGui::GetFontSize(), width - dots, 0, text.data(), end, &remaining );
    draw->AddText( pos, ink, text.data(), remaining );
    draw->AddText( { pos.x + size.x, pos.y }, ink, "..." );
}

float_t badge( ImVec2 const pos, float_t const room, ImVec4 const & color,
    std::string_view const label, bool_t const active = false )
{
    auto const width =
        std::min( room, ImGui::CalcTextSize( label.data(), label.data() + label.size() ).x + 14.f );
    auto * draw = ImGui::GetWindowDrawList();
    ImVec2 const top{ pos.x, pos.y - 2.f };
    ImVec2 const bottom{ pos.x + width, pos.y + ImGui::GetTextLineHeight() + 2.f };
    draw->AddRectFilled( top, bottom, tint( color, active ? .16f : .10f ), 5.f );
    draw->AddRect( top, bottom, tint( color, active ? .72f : .34f ), 5.f );
    fit( { pos.x + 7.f, pos.y }, width - 14.f, ImGui::GetColorU32( color ), label );
    return width + 6.f;
}

float_t draw_refs( orbit::theme_in_t theme, orbit::core::history_entry_in_t entry, ImVec2 pos,
    float_t const width )
{
    if( !entry.head && entry.refs.empty() ) return pos.x;
    auto const end = pos.x + std::max( 0.f, width - std::clamp( width * .46f, 90.f, 240.f ) );
    auto remaining = entry.refs.size();
    if( entry.head )
    {
        auto const current =
            std::ranges::find( entry.refs, true, &orbit::core::commit_ref_t::current );
        motor::string_t label = "HEAD";
        if( current != entry.refs.end() && end - pos.x > 94.f )
        {
            label += "  " + current->name;
            --remaining;
        }
        pos.x += badge( pos, end - pos.x, theme.accent, label, true );
    }

    for( auto const & ref : entry.refs )
    {
        if( ref.current ) continue;
        auto const room = end - pos.x;
        if( room < 56.f ) break;
        bool_t const tag = ref.kind == orbit::core::ref_kind::tag;
        auto const color = tag                                         ? theme.warning
                           : ref.kind == orbit::core::ref_kind::remote ? theme.info
                                                                       : theme.accent;
        auto const label = tag ? "tag " + ref.name : ref.name;
        auto const natural = ImGui::CalcTextSize( label.c_str() ).x + 14.f;
        if( natural > room && ( entry.head || remaining < entry.refs.size() ) ) break;
        pos.x += badge( pos, room, color, label );
        --remaining;
    }
    if( remaining && end - pos.x >= 28.f )
    {
        auto const count = "+" + motor::to_string( remaining );
        fit( pos, end - pos.x, ImGui::GetColorU32( theme.muted ), count );
        pos.x += ImGui::CalcTextSize( count.c_str() ).x + 8.f;
    }
    return pos.x;
}

void_t tooltip( orbit::theme_in_t theme, orbit::core::history_entry_in_t entry )
{
    if( !ImGui::BeginItemTooltip() ) return;
    ImGui::PushTextWrapPos( ImGui::GetFontSize() * 36.f );
    ImGui::Text( "%.1024s", entry.subject.empty() ? "(no subject)" : entry.subject.c_str() );
    ImGui::TextColored( theme.muted, "%.256s   %s", entry.author.c_str(), entry.date.c_str() );
    ImGui::PushFont( theme.fonts.code(), 0.f );
    ImGui::TextUnformatted( entry.id.c_str() );
    ImGui::PopFont();
    if( entry.head ) ImGui::TextColored( theme.accent, "HEAD" );
    for( auto const & ref : entry.refs )
    {
        if( ref.kind == orbit::core::ref_kind::local )
            ImGui::TextColored( theme.accent, "Branch   %s", ref.name.c_str() );
        else if( ref.kind == orbit::core::ref_kind::remote )
            ImGui::TextColored( theme.info, "Remote   %s", ref.name.c_str() );
        else
            ImGui::TextColored( theme.warning, "Tag      %s", ref.name.c_str() );
    }
    if( entry.parents.size() > 1 )
    {
        ImGui::Separator();
        ImGui::TextDisabled( "Merge compared with the first parent" );
        ImGui::PushFont( theme.fonts.code(), 0.f );
        for( auto const & id : entry.parents ) ImGui::TextUnformatted( id.c_str() );
        ImGui::PopFont();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}
} // namespace

orbit::history_graph::history_graph( std::size_t const lanes, float_t const row_height )
    : origin( ImGui::GetCursorScreenPos() ), stride( row_height )
{
    pitch = lanes > 6 ? 14.f : 19.f;
    width = 36.f + float_t( lanes > 0 ? lanes - 1 : 0 ) * pitch;
}

void_t orbit::history_graph::draw_row(
    orbit::theme_in_t theme, orbit::core::history_entry_in_t entry, float_t const row_width ) const
{
    auto const item = ImGui::GetItemRectMin();
    auto const left = item.x + width;
    auto const right = item.x + row_width - 8.f;
    auto const title = item.y + 5.f;
    auto const x = draw_refs( theme, entry, { left, title }, right - left );
    auto const subject = entry.subject.empty()
                             ? std::string_view( "(no subject)" )
                             : std::string_view( entry.subject ).substr( 0, 1024 );
    fit( { x, title }, right - x, ImGui::GetColorU32( ImGuiCol_Text ), subject );
    auto const y = title + ImGui::GetTextLineHeight() + 4.f;
    auto const muted = ImGui::GetColorU32( theme.muted );
    ImGui::PushFont( theme.fonts.code(), 0.f );
    auto const hash = std::string_view( entry.id ).substr( 0, 8 );
    fit( { left, y }, right - left, muted, hash );
    auto const details = left + ImGui::CalcTextSize( "00000000   " ).x;
    ImGui::PopFont();
    fit( { details, y }, right - details, muted,
        entry.date + "   " + entry.author.substr( 0, 256 ) );
    tooltip( theme, entry );
}

void_t orbit::history_graph::draw_tracks( orbit::theme_in_t theme, orbit::core::history_in_t log,
    orbit::core::graph_layout_in_t layout, motor::string_in_t selected ) const
{
    auto * draw = ImGui::GetWindowDrawList();
    auto const top = draw->GetClipRectMin().y;
    auto const bottom = draw->GetClipRectMax().y;
    auto const count = layout.lanes.size();
    auto const first = std::size_t( std::max( 0.f, std::floor( ( top - origin.y ) / stride ) ) );
    auto const end = std::min(
        count, std::size_t( std::max( 0.f, std::ceil( ( bottom - origin.y ) / stride ) ) ) );
    if( first >= end ) return;

    auto const x = [ this ]( std::size_t const lane )
    {
        return origin.x + 17.f + pitch * float_t( lane );
    };
    auto const y = [ this ]( std::size_t const row )
    {
        return origin.y + ( float_t( row ) + .5f ) * stride;
    };
    auto const bend = stride * .48f;

    // Draw after the selectable backgrounds. A long edge can have both of
    // its endpoints outside the visible range, even when no node is visible.
    for( std::size_t lane = 0; lane < layout.tracks.size(); ++lane )
    {
        auto const & track = layout.tracks[ lane ];
        auto const line = tint( lane_color( theme, lane ), .78f );
        auto const center = x( lane );
        auto edge = std::lower_bound( track.begin(), track.end(), first,
            []( orbit::core::graph_edge_in_t item, std::size_t const row )
        { return item.parent < row; } );
        for( ; edge != track.end() && edge->child < end; ++edge )
        {
            auto start = y( edge->child );
            auto finish = edge->parent == count ? y( count ) - stride * .5f : y( edge->parent );
            if( layout.lanes[ edge->child ] != lane )
            {
                auto const from = x( layout.lanes[ edge->child ] );
                if( edge->child >= first )
                    draw->AddBezierCubic( { from, start }, { from, start + bend * .62f },
                        { center, start + bend * .38f }, { center, start + bend }, line, 2.f );
                start += bend;
            }
            if( edge->parent < count && layout.lanes[ edge->parent ] != lane )
            {
                auto const to = x( layout.lanes[ edge->parent ] );
                if( edge->parent < end )
                    draw->AddBezierCubic( { center, finish - bend },
                        { center, finish - bend * .38f }, { to, finish - bend * .62f },
                        { to, finish }, line, 2.f );
                finish -= bend;
            }
            draw->AddLine( { center, std::max( top - 1.f, start ) },
                { center, std::min( bottom + 1.f, finish ) }, line, 2.f );
        }
    }

    for( auto i = first; i < end; ++i )
    {
        auto const & entry = log.entries[ i ];
        ImVec2 const center{ x( layout.lanes[ i ] ), y( i ) };
        auto const color = lane_color( theme, layout.lanes[ i ] );
        auto const ink = ImGui::GetColorU32( color );
        bool_t const active = selected == entry.id;
        bool_t const merge = entry.parents.size() > 1;
        auto const fill = ImGui::GetColorU32( active ? ImGuiCol_Header : ImGuiCol_ChildBg );
        auto const radius = merge ? 6.f : 4.5f;
        draw->AddCircleFilled( center, radius + 1.5f, fill );
        if( merge )
            draw->AddCircle( center, radius, ink, 0, 2.5f );
        else
            draw->AddCircleFilled( center, radius, ink );
        if( entry.head )
            draw->AddCircle( center, 9.f, ImGui::GetColorU32( theme.accent ), 0, 1.8f );
        if( active )
        {
            auto const ring = entry.head ? 12.f : 9.f;
            draw->AddCircle( center, ring, ImGui::GetColorU32( ImGuiCol_Text ), 0, 1.5f );
        }
    }
}
