#include <history_panel.h>

#include <imgui.h>

#include <algorithm>
#include <utility>

namespace
{
using namespace motor::core::types;
constexpr std::size_t subject_limit = 1024;
} // namespace

void_t orbit::history_panel::select( orbit::core::path_in_t root )
{
    root_ = root;
    refresh();
}

void_t orbit::history_panel::refresh()
{
    log_reader_.cancel();
    patch_reader_.cancel();
    history_.reset();
    selected_.clear();
    preview_ = {};
}

void_t orbit::history_panel::read_patch( motor::string_in_t id )
{
    selected_ = id;
    preview_ = {};
    patch_error_.clear();
    truncated_ = false;
    patch_reader_.request( [ root = root_, id ]( std::stop_token const & stop )
    { return orbit::core::read_commit_diff( root, id, stop ); } );
}

void_t orbit::history_panel::draw_list( orbit::theme_in_t theme )
{
    auto const & entries = history_->entries;
    auto const line = ImGui::GetTextLineHeight();
    auto const row = 2.f * line + 4.f;
    auto const stride = row + ImGui::GetStyle().ItemSpacing.y;
    auto const height = std::clamp(
        ImGui::GetContentRegionAvail().y * 0.43f, stride, stride * float_t( entries.size() ) );

    if( ImGui::BeginChild( "##history-list", { 0, height } ) )
    {
        ImGuiListClipper clipper;
        clipper.Begin( int_t( entries.size() ) );
        while( clipper.Step() )
        {
            for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
            {
                auto const & entry = entries[ i ];
                auto const pos = ImGui::GetCursorScreenPos();
                bool_t const selected = selected_ == entry.id;
                ImGui::PushID( i );
                if( ImGui::Selectable( "##history-commit", selected,
                        ImGuiSelectableFlags_SelectOnNav, { 0, row } ) &&
                    !selected )
                    read_patch( entry.id );

                // Render literal subjects, including ImGui's ## and ### sequences.
                auto const subject = entry.subject.empty() ? "(no subject)" : entry.subject.c_str();
                auto const details = entry.id.substr( 0, 8 ) + "   " + entry.date + "   " +
                                     entry.author.substr( 0, 256 );
                auto * const draw = ImGui::GetWindowDrawList();
                draw->AddText( { pos.x + 6.f, pos.y }, ImGui::GetColorU32( ImGuiCol_Text ), subject,
                    entry.subject.empty()
                        ? nullptr
                        : subject + std::min( entry.subject.size(), subject_limit ) );
                draw->AddText( { pos.x + 6.f, pos.y + line + 4.f },
                    ImGui::GetColorU32( selected ? theme.accent : theme.muted ), details.c_str() );
                if( ImGui::IsItemHovered( ImGuiHoveredFlags_DelayNormal ) )
                    ImGui::SetTooltip( "%.1024s\n%.256s   %s\n%s", subject, entry.author.c_str(),
                        entry.date.c_str(), entry.id.c_str() );
                ImGui::PopID();
            }
        }
    }
    ImGui::EndChild();
}

void_t orbit::history_panel::draw_patch( orbit::theme_in_t theme )
{
    if( auto patch = patch_reader_.take() )
    {
        if( patch->exit_code != 0 )
        {
            patch_error_ = std::move( patch->error );
            if( patch_error_.empty() ) patch_error_ = "Unable to load commit diff.";
        }
        else
        {
            truncated_ = patch->truncated;
            preview_.text = std::move( patch->output );
            preview_.index( orbit::text_preview::format::patch );
        }
        ImGui::SetNextWindowScroll( { 0, 0 } );
    }
    if( ImGui::BeginChild(
            "##history-patch", {}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar ) )
    {
        if( patch_reader_.busy() )
            ImGui::TextDisabled( "Reading commit diff..." );
        else if( !patch_error_.empty() )
            ImGui::TextColored( theme.warning, "%s", patch_error_.c_str() );
        else if( preview_.text.empty() )
            ImGui::TextDisabled( "This commit has no file changes." );
        else
        {
            if( truncated_ ) ImGui::TextColored( theme.warning, "Showing the first 1 MiB." );
            preview_.draw( theme );
        }
    }
    ImGui::EndChild();
}

void_t orbit::history_panel::draw( orbit::theme_in_t theme )
{
    if( root_.empty() ) return;
    if( !history_ )
    {
        history_ = log_reader_.take();
        if( !history_ )
        {
            if( !log_reader_.busy() )
                log_reader_.request( [ root = root_ ]( std::stop_token const & stop )
                { return orbit::core::read_history( root, stop ); } );
            ImGui::TextDisabled( "Reading commit history..." );
            return;
        }

        if( !history_->entries.empty() )
        {
            read_patch( history_->entries.front().id );
            ImGui::SetNextWindowScroll( { 0, 0 } );
        }
    }
    if( !history_->error.empty() )
        ImGui::TextColored( theme.warning, "%s", history_->error.c_str() );
    else if( history_->entries.empty() )
        ImGui::TextDisabled( "No commits yet on this branch." );
    else
    {
        draw_list( theme );
        ImGui::Separator();
        draw_patch( theme );
    }
}
