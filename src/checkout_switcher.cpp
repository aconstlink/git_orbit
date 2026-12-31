#include <checkout_switcher.h>

#include <orbit/core/submodules.h>

#include <algorithm>
#include <utility>

namespace
{
using namespace motor::core::types;

constexpr char_cptr_t copy_directory_label = "Copy working directory";

bool_t flat_button( char_cptr_t const id, float_t const width )
{
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
    ImGui::PushStyleColor(
        ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4( ImGuiCol_FrameBgHovered ) );
    ImGui::PushStyleColor(
        ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4( ImGuiCol_FrameBgActive ) );
    bool_t const clicked = ImGui::Button( id, { width, 34.f } );
    ImGui::PopStyleColor( 3 );
    return clicked;
}

void_t draw_repository_icon( float_t const x, float_t const y )
{
    auto * draw = ImGui::GetWindowDrawList();
    auto const color = ImGui::GetColorU32( ImGuiCol_Text );
    constexpr float_t stroke = 1.6f;
    constexpr float_t ribbon = 2.5f;

    // Keep the cover and page edges on one contour, leaving a gap for the bookmark.
    draw->PathLineTo( { x - ribbon, y + 7 } );
    draw->PathArcToFast( { x - 5, y + 5 }, 2.f, 3, 6 );
    draw->PathArcToFast( { x - 5, y - 7 }, 2.f, 6, 9 );
    draw->PathArcToFast( { x + 5, y - 7 }, 2.f, 9, 12 );
    draw->PathArcToFast( { x + 5, y + 5 }, 2.f, 0, 3 );
    draw->PathLineTo( { x + ribbon, y + 7 } );
    draw->PathStroke( color, stroke );

    draw->PathLineTo( { x - 7, y + 3 } );
    draw->PathLineTo( { x + 7, y + 3 } );
    draw->PathStroke( color, stroke );
    draw->PathLineTo( { x - ribbon, y + 3 } );
    draw->PathLineTo( { x - ribbon, y + 9 } );
    draw->PathLineTo( { x, y + 7 } );
    draw->PathLineTo( { x + ribbon, y + 9 } );
    draw->PathLineTo( { x + ribbon, y + 3 } );
    draw->PathStroke( color, stroke );
}

// Names are literal, including "##". If space runs out, keep the leaf visible.
void_t draw_name( motor::string_in_t name, float_t const left, float_t const right )
{
    auto const p = ImGui::GetItemRectMin();
    auto const q = ImGui::GetItemRectMax();
    auto const label = orbit::fit_name( name, q.x - p.x - left - right );
    ImGui::GetWindowDrawList()->AddText( { p.x + left, ( p.y + q.y - ImGui::GetFontSize() ) * .5f },
        ImGui::GetColorU32( ImGuiCol_Text ), label.c_str() );
}

bool_t checkout_row(
    char_cptr_t const id, orbit::core::repository_in_t repo, bool_t const selected )
{
    ImGui::PushID( repo.name.c_str() );
    bool_t const clicked = ImGui::Selectable( id, selected, 0,
        { std::max(
              ImGui::CalcTextSize( repo.name.c_str() ).x + 16.f, ImGui::GetContentRegionAvail().x ),
            24 } );
    draw_name( repo.name, 8, 8 );
    if( ImGui::IsItemHovered() )
    {
        auto const path = repo.path.u8string();
        ImGui::SetTooltip( "%s", motor::string_t( path.begin(), path.end() ).c_str() );
    }
    ImGui::PopID();
    return clicked;
}
} // namespace

void_t orbit::checkout_switcher::select( orbit::core::repository_in_t repo )
{
    if( root() && root()->path == repo.path )
    {
        if( trail_.size() > 1 ) ascend( 0 );
        trail_.front() = repo;
        return;
    }
    trail_.clear();
    previous_child_.clear();
    if( !repo.path.empty() ) trail_.push_back( repo );
}

void_t orbit::checkout_switcher::refresh()
{
    reader_.cancel();
    modules_ = {};
    if( !empty() )
        reader_.request( [ root = current()->path ]( std::stop_token const & stop )
        { return orbit::core::read_submodules( root, stop ); } );
}

void_t orbit::checkout_switcher::enter( orbit::core::repository_in_t child )
{
    previous_child_.clear();
    trail_.push_back( child );
}

void_t orbit::checkout_switcher::ascend( std::size_t const index )
{
    previous_child_ = trail_[ index + 1 ].path;
    trail_.resize( index + 1 );
}

orbit::checkout_switcher::action orbit::checkout_switcher::menu( orbit::theme_in_t theme )
{
    for( std::size_t i = 0; i < trail_.size(); ++i )
    {
        bool_t const active = i + 1 == trail_.size();
        ImGui::PushID( int_t( i ) );
        bool_t const clicked = checkout_row( "##ancestor", trail_[ i ], active );
        ImGui::PopID();
        if( clicked && !active )
        {
            ascend( i );
            return orbit::checkout_switcher::action::switched;
        }
    }

    if( reader_.busy() )
        ImGui::TextDisabled( "Reading submodules..." );
    else if( !modules_.error.empty() )
        ImGui::TextColored( theme.warning, "Unable to read submodules." );
    else if( !modules_.repositories.empty() )
    {
        ImGui::SeparatorText( "Submodules" );
        for( auto const & repo : modules_.repositories )
        {
            if( checkout_row( "##submodule", repo, false ) )
            {
                enter( repo );
                return orbit::checkout_switcher::action::switched;
            }
        }
    }

    ImGui::Separator();
    return actions_menu();
}

orbit::checkout_switcher::action orbit::checkout_switcher::actions_menu()
{
    if( ImGui::MenuItem( "Refresh" ) ) return orbit::checkout_switcher::action::refresh;
    if( ImGui::MenuItem( "Push preview" ) ) return orbit::checkout_switcher::action::push;
    if( ImGui::MenuItem( copy_directory_label ) )
    {
        auto const path = current()->path.u8string();
        ImGui::SetClipboardText( motor::string_t( path.begin(), path.end() ).c_str() );
    }
    return orbit::checkout_switcher::action::none;
}

orbit::checkout_switcher::action orbit::checkout_switcher::draw(
    orbit::theme_in_t theme, float_t const width )
{
    if( auto modules = reader_.take() ) modules_ = std::move( *modules );

    // Resolve the shortcut against the fresh list so a removed checkout cannot
    // be reopened from a previous visit.
    auto const & children = modules_.repositories;
    auto const last =
        std::ranges::find( children, previous_child_, &orbit::core::repository_t::path );
    auto const * child = last != children.end()                       ? &*last
                         : trail_.size() == 1 && children.size() == 1 ? &children.front()
                                                                      : nullptr;
    auto const * target = child               ? child
                          : trail_.size() > 1 ? &trail_[ trail_.size() - 2 ]
                                              : nullptr;
    auto name = trail_.front().name;
    for( std::size_t i = 1; i < trail_.size(); ++i ) name += " / " + trail_[ i ].name;

    // Give the active checkout priority and reserve the swap icon even in narrow windows.
    bool_t const compact = width < 300.f;
    float_t const gap = compact ? 4.f : 10.f;
    constexpr float_t swap_width = 34.f;
    float_t const left = compact ? 34.f : 38.f;
    float_t const right = compact ? 28.f : 40.f;
    float_t const available = width - ( target ? swap_width + gap : 0.f );
    if( trail_.size() > 1 && ImGui::CalcTextSize( name.c_str() ).x + left + right > available )
        name = current()->name;
    float_t const name_width = ImGui::CalcTextSize( name.c_str() ).x;
    // The icon alone is clearer than an ellipsis without any visible name.
    float_t const min_label = ImGui::CalcTextSize( "...WW" ).x;
    bool_t const show_active_name = available >= left + right + std::min( name_width, min_label );
    float_t const choice_width = show_active_name ? std::min( name_width + left + right, available )
                                                  : std::min( 48.f, available );

    auto const p = ImGui::GetCursorScreenPos();
    bool_t const open = flat_button( "##active-repository", choice_width );
    auto const q = ImGui::GetItemRectMax();
    auto const y = ( p.y + q.y ) * 0.5f;
    auto * draw = ImGui::GetWindowDrawList();
    draw_repository_icon( p.x + ( show_active_name ? 16.f : 13.f ), y );
    float_t const chevron = q.x - ( compact ? 14.f : 16.f );
    draw->PathLineTo( { chevron - 6, y - 3 } );
    draw->PathLineTo( { chevron, y + 3 } );
    draw->PathLineTo( { chevron + 6, y - 3 } );
    draw->PathStroke( ImGui::GetColorU32( theme.muted ), 1.6f );
    if( show_active_name ) draw_name( name, left, right );
    if( ImGui::IsItemHovered() )
    {
        auto const path = current()->path.u8string();
        ImGui::PushFont( theme.fonts.body(), 16.f );
        if( ImGui::BeginTooltip() )
        {
            ImGui::PushTextWrapPos(
                ImGui::GetCursorPosX() + std::min( 420.f, ImGui::GetIO().DisplaySize.x - 56.f ) );
            ImGui::TextUnformatted( motor::string_t( path.begin(), path.end() ).c_str() );
            ImGui::TextDisabled( "Select a checkout or open repository actions" );
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        ImGui::PopFont();
    }
    if( open ) ImGui::OpenPopup( "Checkouts" );
    // Shift the popup left only when the longest action would run off the right edge.
    ImGui::PushFont( theme.fonts.body(), 16.f );
    auto const display = ImGui::GetIO().DisplaySize;
    float_t const action_width = ImGui::CalcTextSize( copy_directory_label ).x + 64.f;
    float_t const menu_x = std::clamp( display.x - 12.f - action_width, 12.f, p.x );
    ImGui::SetNextWindowPos( { menu_x, q.y + 4 } );
    ImGui::SetNextWindowSizeConstraints( { choice_width, 0 },
        { std::max( choice_width, display.x - menu_x - 12.f ), display.y * 0.65f } );
    auto selected = orbit::checkout_switcher::action::none;
    if( ImGui::BeginPopup( "Checkouts" ) )
    {
        selected = menu( theme );
        ImGui::EndPopup();
    }
    ImGui::PopFont();
    if( selected != orbit::checkout_switcher::action::none ) return selected;

    if( target )
    {
        float_t const labeled_width = ImGui::CalcTextSize( target->name.c_str() ).x + 41.f;
        bool_t const show_name = show_active_name && choice_width + gap + labeled_width <= width;
        ImGui::SameLine( 0, gap );
        if( !ImGui::IsPopupOpen( nullptr, ImGuiPopupFlags_AnyPopup ) )
            ImGui::SetNextItemShortcut(
                ImGuiMod_Alt | ImGuiKey_LeftArrow, ImGuiInputFlags_RouteGlobal );
        bool_t const clicked =
            flat_button( "##quick-switch", show_name ? labeled_width : swap_width );
        auto const x = ImGui::GetItemRectMin().x + 17;
        auto const color = ImGui::GetColorU32( theme.accent );
        for( float_t const sign : { -1.f, 1.f } )
        {
            draw->AddLine(
                { x - 7 * sign, y - 3 * sign }, { x + 7 * sign, y - 3 * sign }, color, 1.6f );
            draw->AddLine(
                { x + 7 * sign, y - 3 * sign }, { x + 3 * sign, y - 7 * sign }, color, 1.6f );
        }
        if( show_name ) draw_name( target->name, 32, 9 );
        ImGui::SetItemTooltip( "Show changes in %s   Alt+Left", target->name.c_str() );
        if( clicked )
        {
            if( child )
                enter( *child );
            else
                ascend( trail_.size() - 2 );
            return orbit::checkout_switcher::action::switched;
        }
    }
    return orbit::checkout_switcher::action::none;
}
