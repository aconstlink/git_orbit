#include <text_preview.h>

#include <string_view>

namespace
{
using namespace motor::core::types;

void_t fill_row( ImVec4 const & color )
{
    auto * draw = ImGui::GetWindowDrawList();
    // Anchor the band to the viewport even when the code scrolls horizontally.
    auto const y = ImGui::GetCursorScreenPos().y - 1.f;
    draw->AddRectFilled( { draw->GetClipRectMin().x, y },
        { draw->GetClipRectMax().x, y + ImGui::GetTextLineHeightWithSpacing() },
        ImGui::GetColorU32( color ) );
}
} // namespace

void_t orbit::text_preview::index( format const mode, std::stop_token const & stop )
{
    mode_ = mode;
    lines_.clear();

    // Record the hunk state before clipping. A visible range can start midway
    // through a hunk, and a literal "++" in the code can look like a file header.
    std::size_t columns = 0;
    for( std::size_t pos = 0; pos < text.size() && !stop.stop_requested(); )
    {
        auto const end = text.find( '\n', pos );
        if( mode == format::patch )
        {
            auto const line = std::string_view( text ).substr( pos, end - pos );
            if( line.starts_with( "diff " ) ) columns = 0;
            if( line.starts_with( "@@" ) )
            {
                // Unified diffs have one marker. Combined conflict diffs
                // have a marker for each parent.
                auto const count = line.find_first_not_of( '@' );
                columns =
                    count != line.npos && line.substr( count ).starts_with( " -" ) ? count - 1 : 0;
            }
        }
        lines_.push_back( { pos, columns } );
        if( end == text.npos ) break;
        pos = end + 1;
    }
}

void_t orbit::text_preview::draw( orbit::theme_in_t theme ) const
{
    bool_t const patch = mode_ == format::patch;
    if( patch ) ImGui::Indent( 6.f );
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 0, 3 } );
    ImGuiListClipper clipper;
    clipper.Begin( int_t( lines_.size() ) );
    while( clipper.Step() )
    {
        for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
        {
            auto const [ offset, columns ] = lines_[ i ];
            auto const end = i + 1 < int_t( lines_.size() ) ? lines_[ i + 1 ].offset : text.size();
            std::string_view line( text.data() + offset, end - offset );
            if( line.ends_with( '\n' ) ) line.remove_suffix( 1 );
            if( line.ends_with( '\r' ) ) line.remove_suffix( 1 );

            bool_t const header =
                patch && ( line.starts_with( "@@" ) || line.starts_with( "diff " ) );
            if( columns && line.size() >= columns )
            {
                auto const prefix = line.substr( 0, columns );
                if( prefix.find_first_not_of( " +-" ) == prefix.npos )
                {
                    if( prefix.find( '+' ) != prefix.npos )
                        fill_row( theme.diff_added );
                    else if( prefix.find( '-' ) != prefix.npos )
                        fill_row( theme.diff_removed );
                }
            }

            // Keep minified files from filling a draw list with a single line.
            // Copy diff still uses the original bytes.
            bool_t const shorten = line.size() > 4096;
            if( shorten )
            {
                std::size_t cut = 4096;
                while( cut && ( line[ cut ] & 0xc0 ) == 0x80 ) --cut;
                line = line.substr( 0, cut );
            }

            if( header ) ImGui::PushStyleColor( ImGuiCol_Text, theme.info );
            if( !patch )
            {
                ImGui::TextColored( theme.muted, "%5d", i + 1 );
                ImGui::SameLine( 0, 12 );
            }
            if( line.empty() )
                ImGui::Dummy( { 0, ImGui::GetTextLineHeight() } );
            else
                ImGui::TextUnformatted( line.data(), line.data() + line.size() );
            if( header ) ImGui::PopStyleColor();
            if( shorten )
            {
                ImGui::SameLine( 0, 4 );
                ImGui::TextDisabled( "... [line shortened]" );
            }
        }
    }
    ImGui::PopStyleVar();
    if( patch ) ImGui::Unindent( 6.f );
}
