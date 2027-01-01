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

// Reserve the right edge for one ref. Hovering the row reveals every decoration.
float_t draw_ref( orbit::theme_in_t theme, orbit::core::history_entry_in_t entry, ImVec2 const pos,
    float_t const width )
{
    if( !entry.head && entry.refs.empty() ) return pos.x + width;

    ImGui::PushFont( theme.fonts.strong(), 14.f );
    auto color = theme.accent;
    auto remaining = entry.refs.size();
    motor::string_t label = "HEAD";
    if( entry.head )
    {
        // The toolbar already names the active branch.
        if( std::ranges::any_of( entry.refs, &orbit::core::commit_ref_t::current ) ) --remaining;
    }
    else
    {
        auto const & ref = entry.refs.front();
        if( ref.kind == orbit::core::ref_kind::tag ) color = theme.warning;
        if( ref.kind == orbit::core::ref_kind::remote ) color = theme.info;
        label = ref.kind == orbit::core::ref_kind::tag ? "tag " + ref.name : ref.name;
        --remaining;
    }

    auto const room = std::clamp( width * .34f, 58.f, 172.f ) - 14.f;
    auto const suffix = remaining ? "  +" + motor::to_string( remaining ) : motor::string_t{};
    auto const space = room - ImGui::CalcTextSize( suffix.c_str() ).x;
    if( remaining && space >= ImGui::CalcTextSize( "HEAD" ).x )
        label = orbit::fit_name( label, space ) + suffix;
    else
        label = orbit::fit_name( label, room );
    auto const right = pos.x + width;
    auto const left = right - ImGui::CalcTextSize( label.c_str() ).x - 14.f;
    auto * draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled( { left, pos.y - 3.f }, { right, pos.y + 17.f },
        tint( color, entry.head ? .14f : .10f ), 5.f );
    draw->AddText( { left + 7.f, pos.y }, ImGui::GetColorU32( color ), label.c_str() );
    ImGui::PopFont();
    return left - 10.f;
}

void_t draw_metadata( orbit::theme_in_t theme, orbit::core::history_entry_in_t entry,
    ImVec2 const pos, float_t const width )
{
    auto const muted = ImGui::GetColorU32( theme.muted );
    ImGui::PushFont( theme.fonts.body(), 15.f );
    auto const date_width = ImGui::CalcTextSize( entry.date.c_str() ).x;
    auto const author = std::string_view( entry.author ).substr( 0, 256 );
    auto const author_width = ImGui::CalcTextSize( author.data(), author.data() + author.size() ).x;
    auto const minimum = std::min( author_width, 62.f ) + 18.f + date_width;
    auto room = width;
    ImGui::PushFont( theme.fonts.code(), 14.f );
    auto const hash = std::string_view( entry.id ).substr( 0, 8 );
    auto const hash_width = ImGui::CalcTextSize( hash.data(), hash.data() + hash.size() ).x;
    if( room >= minimum + 14.f + hash_width )
    {
        fit( { pos.x + width - hash_width, pos.y + 1.f }, hash_width, muted, hash );
        room -= hash_width + 14.f;
    }
    ImGui::PopFont();

    // On narrow lists keep the author readable. Never clip a date or partial hash.
    if( room >= minimum )
    {
        room = std::min( author_width, room - date_width - 18.f );
        auto * draw = ImGui::GetWindowDrawList();
        if( room > 0.f ) draw->AddCircleFilled( { pos.x + room + 9.f, pos.y + 8.f }, 1.3f, muted );
        draw->AddText(
            { pos.x + ( room > 0.f ? room + 18.f : 0.f ), pos.y }, muted, entry.date.c_str() );
    }
    fit( pos, room, muted, author );
    ImGui::PopFont();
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
    pitch = lanes > 6 ? 15.f : 19.f;
    width = 39.f + float_t( lanes > 0 ? lanes - 1 : 0 ) * pitch;
}

void_t orbit::history_graph::draw_row( orbit::theme_in_t theme,
    orbit::core::history_entry_in_t entry, float_t const row_width, bool_t const selected ) const
{
    auto const item = ImGui::GetItemRectMin();
    auto const left = item.x + width;
    auto const room = row_width - width - 10.f;
    auto const center = item.y + stride * .5f;
    if( !selected )
        ImGui::GetWindowDrawList()->AddLine( { left, item.y + stride - 1.f },
            { left + room, item.y + stride - 1.f }, ImGui::GetColorU32( ImGuiCol_Border ) );

    auto const end = draw_ref( theme, entry, { left, center - 18.f }, room );
    ImGui::PushFont( selected ? theme.fonts.strong() : theme.fonts.body(), 18.f );
    auto const subject = entry.subject.empty()
                             ? std::string_view( "(no subject)" )
                             : std::string_view( entry.subject ).substr( 0, 1024 );
    fit( { left, center - 20.f }, end - left, ImGui::GetColorU32( ImGuiCol_Text ), subject );
    ImGui::PopFont();
    draw_metadata( theme, entry, { left, center + 3.f }, room );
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
        return origin.x + 20.f + pitch * float_t( lane );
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
        auto const line = tint( lane_color( theme, lane ), .68f );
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
        auto const fill = active ? ImGui::GetColorU32( theme.file_selection )
                                 : ImGui::GetColorU32( ImGuiCol_ChildBg );
        auto const radius = ( merge ? 5.5f : 4.5f ) + ( active ? 1.f : 0.f );
        draw->AddCircleFilled( center, radius + 1.5f, fill );
        if( merge )
            draw->AddCircle( center, radius, ink, 0, 2.5f );
        else
            draw->AddCircleFilled( center, radius, ink );
    }
}
