#include <patch_preview.h>

#include <algorithm>
#include <cstdio>
#include <string_view>

namespace
{
using namespace motor::core::types;

constexpr float_t title_height = 28.f;

void_t draw_title( orbit::theme_in_t theme, orbit::pretty_diff_in_t diff, char_cptr_t const label,
    char_cptr_t const kind, float_t const width )
{
    char_t summary[ 32 ] = "Diff";
    if( !kind && diff.supported )
        std::snprintf(
            summary, sizeof( summary ), "%zu %s", diff.files, diff.files == 1 ? "file" : "files" );
    char_cptr_t const title = kind ? label : summary;
    auto const pos = ImGui::GetCursorScreenPos();
    auto * draw = ImGui::GetWindowDrawList();
    ImGui::PushFont( theme.fonts.strong(), kind ? 24.f : 19.f );
    auto const center = pos.y + title_height * 0.5f;
    auto const y = center - ImGui::GetTextLineHeight() * 0.5f;
    auto const start = pos.x + ( kind ? 4.f : 0.f );
    auto const label_width = ImGui::CalcTextSize( title ).x;
    auto end = pos.x + width;
    bool_t const has_counts = diff.supported && ( diff.additions || diff.deletions );
    if( has_counts )
    {
        if( kind ) ImGui::PushFont( theme.fonts.strong(), 19.f );
        char_t plus[ 32 ], minus[ 32 ];
        std::snprintf( plus, sizeof( plus ), "+%zu", diff.additions );
        std::snprintf( minus, sizeof( minus ), "-%zu", diff.deletions );
        auto const plus_width = ImGui::CalcTextSize( plus ).x + 8.f;
        auto const counts = end - ImGui::CalcTextSize( minus ).x - plus_width;
        if( counts - pos.x > ( kind ? 96.f : label_width + 12.f ) )
        {
            auto const x = std::min( counts, start + label_width + ( kind ? 24.f : 16.f ) );
            auto const top = center - ImGui::GetTextLineHeight() * 0.5f;
            draw->AddText( { x, top }, ImGui::GetColorU32( theme.accent ), plus );
            draw->AddText( { x + plus_width, top }, ImGui::GetColorU32( theme.negative ), minus );
            end = x - 12.f;
        }
        if( kind ) ImGui::PopFont();
    }

    // Keep the file name visible at the narrow end of a draggable split.
    draw->PushClipRect( pos, { end, pos.y + title_height }, true );
    if( start + label_width > end )
    {
        auto const dots = ImGui::CalcTextSize( "..." ).x;
        draw->AddText( { start, y }, ImGui::GetColorU32( theme.muted ), "..." );
        draw->PushClipRect( { start + dots, pos.y }, { end, pos.y + title_height }, true );
        draw->AddText( { end - label_width, y }, ImGui::GetColorU32( ImGuiCol_Text ), title );
        draw->PopClipRect();
    }
    else
        draw->AddText( { start, y }, ImGui::GetColorU32( ImGuiCol_Text ), title );
    draw->PopClipRect();
    ImGui::PopFont();
    ImGui::Dummy( { width, title_height } );
    if( !ImGui::IsItemHovered() ) return;
    if( kind )
        ImGui::SetTooltip( "%s\n%s", kind, title );
    else if( has_counts && end == pos.x + width )
        ImGui::SetTooltip( "%s   +%zu   -%zu", title, diff.additions, diff.deletions );
}

bool_t copy_button( orbit::theme_in_t theme, float_t const width, bool_t const compact )
{
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
    bool_t const clicked = ImGui::Button( "##copy-diff", { width, title_height } );
    ImGui::PopStyleColor();
    auto const p = ImGui::GetItemRectMin();
    float_t const x = p.x + 8.f;
    float_t const y = p.y + title_height * 0.5f;
    auto const color = ImGui::GetColorU32(
        ImGui::IsItemHovered() ? ImGui::GetStyleColorVec4( ImGuiCol_Text ) : theme.muted );
    orbit::draw_copy_icon( { x + 8.f, y }, color );
    if( !compact )
        ImGui::GetWindowDrawList()->AddText(
            { x + 24.f, y - ImGui::GetTextLineHeight() * 0.5f }, color, "Copy diff" );
    return clicked;
}

void_t draw_number( ImDrawList * draw, float_t const right, float_t const y, ImU32 const color,
    std::size_t const number )
{
    if( !number ) return;
    char_t value[ 32 ];
    std::snprintf( value, sizeof( value ), "%zu", number );
    draw->AddText( { right - ImGui::CalcTextSize( value ).x, y }, color, value );
}

void_t draw_highlight( ImDrawList * draw, ImVec2 const pos, std::string_view const line,
    orbit::pretty_row_in_t row, ImVec4 color )
{
    if( row.highlight_end <= row.highlight_begin || row.highlight_end > line.size() ) return;
    auto const start = line.data() + row.highlight_begin;
    auto const end = line.data() + row.highlight_end;
    auto const x = pos.x + ImGui::CalcTextSize( line.data(), start ).x;
    color.w = .11f;
    draw->AddRectFilled( { x - 1.f, pos.y },
        { x + ImGui::CalcTextSize( start, end ).x + 1.f, pos.y + ImGui::GetTextLineHeight() },
        ImGui::GetColorU32( color ), 2.f );
}
} // namespace

void_t orbit::draw_copy_icon( ImVec2 const center, ImU32 const color )
{
    float_t const x = center.x - 8.f;
    float_t const y = center.y;
    auto * draw = ImGui::GetWindowDrawList();
    draw->AddRect( { x + 5, y - 8 }, { x + 15, y + 3 }, color, 2.f, 1.5f );
    draw->PathLineTo( { x + 3, y - 4 } );
    draw->PathLineTo( { x, y - 4 } );
    draw->PathLineTo( { x, y + 7 } );
    draw->PathLineTo( { x + 10, y + 7 } );
    draw->PathLineTo( { x + 10, y + 5 } );
    draw->PathStroke( color, 1.5f );
}

void_t orbit::patch_preview::index_patch( std::stop_token const & stop )
{
    last_mode_.reset();
    index( orbit::text_preview::format::patch, stop );
    if( truncated || stop.stop_requested() )
        pretty_ = {};
    else
        pretty_.index( text, stop );
}

void_t orbit::patch_preview::draw_patch( orbit::theme_in_t theme, bool_ref_t pretty,
    char_cptr_t const id, char_cptr_t const label, char_cptr_t const kind )
{
    constexpr float_t gap = 6.f;
    float_t const width = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 6, 2 } );
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { gap, kind ? 18.f : 10.f } );
    auto const toggle = kind ? 0.f
                             : ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x +
                                   ImGui::CalcTextSize( "Pretty" ).x + gap;
    auto const full_copy = ImGui::CalcTextSize( "Copy diff" ).x + 40.f;
    bool_t const compact = kind ? width < 330.f : width - toggle - full_copy < 164.f;
    float_t const copy_width = compact ? 32.f : full_copy;
    draw_title( theme, pretty_, label, kind, std::max( 0.f, width - gap - toggle - copy_width ) );
    ImGui::SameLine();
    if( !kind )
    {
        auto const y = ImGui::GetCursorPosY();
        ImGui::SetCursorPosY( y + ( title_height - ImGui::GetFrameHeight() ) * .5f );
        ImGui::BeginDisabled( !pretty_.supported );
        bool_t active = pretty && pretty_.supported;
        if( ImGui::Checkbox( "Pretty", &active ) ) pretty = active;
        ImGui::EndDisabled();
        if( ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenDisabled ) )
            ImGui::SetTooltip( "%s", !pretty_.supported
                                         ? "Only the original diff is available for this patch."
                                     : active ? "Show the original Git diff"
                                              : "Focus on changes with less context" );
        ImGui::SameLine();
    }
    ImGui::BeginDisabled( truncated );
    if( copy_button( theme, copy_width, compact ) ) ImGui::SetClipboardText( text.c_str() );
    ImGui::EndDisabled();
    ImGui::SetItemTooltip( "Copy the original Git diff" );
    ImGui::PopStyleVar( 2 );

    if( truncated )
        ImGui::TextColored( theme.warning, "Showing the first 1 MiB." );
    else if( kind && pretty && !pretty_.supported && text.starts_with( "diff " ) )
        ImGui::TextDisabled( "Showing original diff" );
    bool_t const focused = pretty && pretty_.supported;
    if( last_mode_ != focused ) ImGui::SetNextWindowScroll( { 0, 0 } );
    last_mode_ = focused;
    // Keep a usable code viewport when a short, stacked panel has a long title.
    auto const height = kind ? 0.f : std::max( 100.f, ImGui::GetContentRegionAvail().y );
    if( ImGui::BeginChild(
            id, { 0, height }, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar ) )
    {
        ImGui::PushFont( theme.fonts.code(), 0.f );
        if( focused )
            draw_pretty( theme, kind != nullptr );
        else
            draw( theme );
        ImGui::PopFont();
    }
    ImGui::EndChild();
}

void_t orbit::patch_preview::draw_pretty( orbit::theme_in_t theme, bool_t const changes ) const
{
    auto * draw = ImGui::GetWindowDrawList();
    auto const left = draw->GetClipRectMin().x;
    auto const right = draw->GetClipRectMax().x;
    constexpr float_t padding = 3.5f;
    auto const height = ImGui::GetTextLineHeight() + 2.f * padding;
    // Keep the columns stable while scrolling, even across a power of ten.
    char_t number[ 32 ];
    std::snprintf( number, sizeof( number ), "%02zu", pretty_.largest_line );
    auto const column = ImGui::CalcTextSize( number ).x + 10.f;
    bool_t const compact = right - left < 340.f;
    auto const gutter = ( compact ? column : 2.f * column ) + 22.f;
    auto const muted = ImGui::GetColorU32( theme.muted );
    auto const normal = ImGui::GetColorU32( ImGuiCol_Text );
    auto const info = ImGui::GetColorU32( theme.info );
    auto const rule = ImGui::GetColorU32( ImGuiCol_Border );
    auto const & rows = pretty_.rows;

    // The title already identifies the file in Changes. History needs one heading per file.
    bool_t const show_files = !changes || pretty_.files > 1;
    std::size_t first = !show_files && rows.front().kind == orbit::pretty_kind::file ? 1 : 0;
    if( first < rows.size() && rows[ first ].kind == orbit::pretty_kind::hunk &&
        !rows[ first ].length )
        ++first;

    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 0, 0 } );
    ImGuiListClipper clipper;
    clipper.Begin( int_t( rows.size() - first ), height );
    while( clipper.Step() )
    {
        for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
        {
            auto const & row = rows[ first + i ];
            auto const origin = ImGui::GetCursorScreenPos();
            auto const y = origin.y + padding;
            auto const bottom = origin.y + height;
            std::string_view line( text.data() + row.offset, row.length );
            char_t caption[ 64 ];
            bool_t const added = row.kind == orbit::pretty_kind::added;
            bool_t const removed = row.kind == orbit::pretty_kind::removed;
            bool_t const code = added || removed || row.kind == orbit::pretty_kind::context;
            auto const inset = code ? gutter : 8.f;
            bool_t const gap = row.kind == orbit::pretty_kind::gap;
            bool_t const heading = !changes && row.kind == orbit::pretty_kind::file;
            if( gap ) ImGui::PushFont( theme.fonts.body(), 17.f );
            if( heading ) ImGui::PushFont( theme.fonts.strong(), 18.f );
            ImVec2 const pos{ ( gap ? left : origin.x ) + inset, heading ? y - 1.f : y };
            auto ink = code || heading ? normal : muted;

            if( code )
            {
                auto const & tint = added ? theme.accent : theme.negative;
                if( added || removed )
                {
                    draw->AddRectFilled( { left, origin.y }, { right, bottom },
                        ImGui::GetColorU32( added ? theme.diff_added : theme.diff_removed ) );
                    draw->AddText( { left + gutter - 18.f, y }, ImGui::GetColorU32( tint ),
                        added ? "+" : "-" );
                }

                // Pin line numbers and the change marker while the code scrolls below.
                auto const last = left + gutter - 26.f;
                if( !compact ) draw_number( draw, last - column, y, muted, row.old_line );
                draw_number(
                    draw, last, y, muted, compact && removed ? row.old_line : row.new_line );
                draw->PushClipRect( { left + gutter - 2.f, origin.y }, { right, bottom }, true );
                if( added || removed ) draw_highlight( draw, pos, line, row, tint );
            }
            else if( row.kind == orbit::pretty_kind::file )
            {
                draw->AddRectFilled(
                    { left, origin.y }, { right, bottom }, ImGui::GetColorU32( ImGuiCol_FrameBg ) );
                if( !heading ) ink = info;
            }
            else if( gap || row.kind == orbit::pretty_kind::hunk )
            {
                if( gap )
                {
                    std::snprintf( caption, sizeof( caption ), "%zu unchanged %s", row.old_line,
                        row.old_line == 1 ? "line" : "lines" );
                    line = caption;
                }
                else if( line.empty() )
                {
                    if( changes ) line = "...";
                }
                else
                    ink = info;
                auto const mid = origin.y + height * .5f;
                auto const x =
                    pos.x + ImGui::CalcTextSize( line.data(), line.data() + line.size() ).x + 10.f;
                if( x < right ) draw->AddLine( { x, mid }, { right, mid }, rule );
            }

            // Bound draw-list growth for minified files without changing the clipboard.
            bool_t const shorten = line.size() > 4096;
            if( shorten )
            {
                std::size_t cut = 4096;
                while( cut && ( line[ cut ] & 0xc0 ) == 0x80 ) --cut;
                line = line.substr( 0, cut );
            }
            auto width = ImGui::CalcTextSize( line.data(), line.data() + line.size() ).x;
            draw->AddText( pos, ink, line.data(), line.data() + line.size() );
            if( shorten )
            {
                draw->AddText( { pos.x + width, y }, muted, "... [line shortened]" );
                width += ImGui::CalcTextSize( "... [line shortened]" ).x;
            }
            if( gap || heading ) ImGui::PopFont();
            if( code ) draw->PopClipRect();
            ImGui::Dummy( { inset + width + 8.f, height } );
        }
    }
    ImGui::PopStyleVar();
}
