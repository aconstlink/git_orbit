#include <files_panel.h>

#include <algorithm>
#include <utility>

namespace
{
using namespace motor::core::types;

motor::string_t display_name( motor::string_in_t path )
{
    auto name = path.substr( path.find_last_of( '/' ) + 1 );
    for( auto & c : name )
    {
        if( c == '\n' || c == '\r' ) c = ' ';
    }
    return name;
}
} // namespace

void_t orbit::files_panel::select( orbit::core::path_in_t root )
{
    if( root_ != root ) selected_.clear();
    root_ = root;
    refresh();
}

void_t orbit::files_panel::refresh()
{
    tree_reader_.cancel();
    file_reader_.cancel();
    tree_ = {};
    preview_ = {};
    notice_.clear();
    reload_ = true;
}

void_t orbit::files_panel::read_selection()
{
    notice_.clear();
    preview_ = {};
    reset_scroll_ = true;
    file_reader_.request( [ root = root_, path = selected_ ]( std::stop_token const & stop )
    { return orbit::core::read_project_file( root, path, stop ); } );
}

void_t orbit::files_panel::draw_folder(
    orbit::core::project_folder_in_t folder, orbit::theme_in_t theme )
{
    for( auto const & path : folder.directories )
    {
        ImGui::PushID( path.c_str() );
        ImGui::PushStyleColor( ImGuiCol_Text, theme.accent );
        bool_t const open = ImGui::TreeNodeEx(
            "##folder", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", display_name( path ).c_str() );
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip( "%s", path.c_str() );
        if( open )
        {
            draw_folder( tree_.folders.at( path ), theme );
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    ImGuiListClipper clipper;
    clipper.Begin( int_t( folder.files.size() ) );
    while( clipper.Step() )
    {
        for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
        {
            auto const & path = folder.files[ i ];
            auto const name = display_name( path );
            auto const pos = ImGui::GetCursorScreenPos();
            float_t const width =
                std::max( ImGui::GetContentRegionAvail().x, ImGui::CalcTextSize( name.c_str() ).x );
            ImGui::PushID( i );
            if( ImGui::Selectable( "##file", path == selected_, ImGuiSelectableFlags_SelectOnNav,
                    { width, ImGui::GetTextLineHeight() } ) )
            {
                selected_ = path;
                read_selection();
            }
            ImGui::GetWindowDrawList()->AddText(
                pos, ImGui::GetColorU32( ImGuiCol_Text ), name.c_str() );
            ImGui::SetItemTooltip( "%s", path.c_str() );
            ImGui::PopID();
        }
    }
}

void_t orbit::files_panel::draw_preview( orbit::theme_in_t theme )
{
    if( selected_.empty() )
    {
        ImGui::TextDisabled( "Select a file to preview it." );
        return;
    }
    if( auto file = file_reader_.take() )
    {
        notice_ = std::move( file->error );
        preview_.text = std::move( file->text );
        preview_.index( orbit::text_preview::format::file );
    }

    ImGui::PushFont( theme.fonts.strong(), 0.f );
    ImGui::TextUnformatted( selected_.c_str() );
    ImGui::PopFont();
    ImGui::SetItemTooltip( "%s", selected_.c_str() );
    ImGui::Separator();

    if( file_reader_.busy() )
        ImGui::TextDisabled( "Reading file..." );
    else if( !notice_.empty() )
        ImGui::TextWrapped( "%s", notice_.c_str() );
    else if( preview_.text.empty() )
        ImGui::TextDisabled( "Empty file." );
    else
    {
        if( reset_scroll_ )
        {
            ImGui::SetNextWindowScroll( { 0, 0 } );
            reset_scroll_ = false;
        }
        if( ImGui::BeginChild(
                "File content", {}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar ) )
        {
            ImGui::PushFont( theme.fonts.code(), 0.f );
            preview_.draw( theme );
            ImGui::PopFont();
        }
        ImGui::EndChild();
    }
}

void_t orbit::files_panel::draw( orbit::theme_in_t theme )
{
    if( root_.empty() ) return;
    if( reload_ )
    {
        tree_reader_.request( [ root = root_ ]( std::stop_token const & stop )
        { return orbit::core::read_project_tree( root, stop ); } );
        reload_ = false;
    }
    if( auto tree = tree_reader_.take() )
    {
        tree_ = std::move( *tree );
        if( !selected_.empty() )
        {
            auto const slash = selected_.find_last_of( '/' );
            auto const folder = tree_.folders.find(
                slash == selected_.npos ? motor::string_t{} : selected_.substr( 0, slash ) );
            if( folder != tree_.folders.end() &&
                std::ranges::binary_search( folder->second.files, selected_ ) )
                read_selection();
            else
                selected_.clear();
        }
    }

    if( tree_reader_.busy() )
    {
        ImGui::TextDisabled( "Reading files..." );
        return;
    }
    if( !tree_.error.empty() )
    {
        ImGui::TextColored( theme.warning, "Could not load repository files" );
        ImGui::TextWrapped( "%s", tree_.error.c_str() );
        return;
    }
    if( tree_.folders.empty() )
    {
        ImGui::TextDisabled( "No files in this repository." );
        return;
    }

    auto const space = ImGui::GetContentRegionAvail();
    bool_t const stacked = space.x < 530.f;
    float_t const width = stacked ? 0.f : std::clamp( space.x * 0.34f, 190.f, 320.f );
    float_t const height = stacked ? std::max( 100.f, space.y * 0.4f ) : 0.f;
    if( ImGui::BeginChild( "File tree", { width, height }, ImGuiChildFlags_Borders,
            ImGuiWindowFlags_HorizontalScrollbar ) )
    {
        auto const id = root_.u8string();
        ImGui::PushID( motor::string_t( id.begin(), id.end() ).c_str() );
        draw_folder( tree_.folders.at( "" ), theme );
        ImGui::PopID();
    }
    ImGui::EndChild();

    if( !stacked ) ImGui::SameLine();
    if( ImGui::BeginChild( "File preview", {}, ImGuiChildFlags_Borders ) )
    {
        draw_preview( theme );
    }
    ImGui::EndChild();
}
