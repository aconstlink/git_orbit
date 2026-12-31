#include <checkout_switcher.h>

#include <orbit/core/submodules.h>

#include <algorithm>
#include <utility>

namespace
{
using namespace motor::core::types;

// Names are literal, including "##". If space runs out, keep the leaf visible.
void_t draw_name( motor::string_in_t name, float_t const left, float_t const right )
{
    auto const p = ImGui::GetItemRectMin();
    auto const q = ImGui::GetItemRectMax();
    auto const size = ImGui::CalcTextSize( name.c_str() );
    auto const x = std::min( p.x + left, q.x - right - size.x );
    ImGui::PushClipRect( { p.x + left, p.y }, { q.x - right, q.y }, true );
    ImGui::GetWindowDrawList()->AddText( { x, p.y + ( q.y - p.y - size.y ) * 0.5f },
        ImGui::GetColorU32( ImGuiCol_Text ), name.c_str() );
    ImGui::PopClipRect();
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
    if( ImGui::MenuItem( "Refresh" ) ) return orbit::checkout_switcher::action::refresh;
    if( ImGui::MenuItem( "Push preview" ) ) return orbit::checkout_switcher::action::push;
    if( ImGui::MenuItem( "Copy working directory" ) )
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
    auto const gap = ImGui::GetStyle().ItemSpacing.x;
    float_t const quick_width =
        target ? std::min( width * 0.42f, ImGui::CalcTextSize( target->name.c_str() ).x + 45.f )
               : 0.f;
    float_t const choice_width = width - ( target ? quick_width + gap : 0.f );

    auto const p = ImGui::GetCursorScreenPos();
    ImGui::PushStyleColor( ImGuiCol_Button, ImGui::GetStyleColorVec4( ImGuiCol_FrameBg ) );
    bool_t const open = ImGui::Button( "##active-repository", { choice_width, 0 } );
    ImGui::PopStyleColor();
    auto const q = ImGui::GetItemRectMax();
    auto const y = ( p.y + q.y ) * 0.5f;
    auto * draw = ImGui::GetWindowDrawList();
    draw->AddCircleFilled( { p.x + 14, y }, 3.5f, ImGui::GetColorU32( theme.accent ) );
    draw->AddTriangleFilled( { q.x - 20, y - 2 }, { q.x - 10, y - 2 }, { q.x - 15, y + 3 },
        ImGui::GetColorU32( theme.muted ) );
    auto name = trail_.front().name;
    for( std::size_t i = 1; i < trail_.size(); ++i ) name += " / " + trail_[ i ].name;
    draw_name( name, 25, 27 );
    if( ImGui::IsItemHovered() )
    {
        auto const path = current()->path.u8string();
        ImGui::SetTooltip( "%s\nSelect a checkout or open repository actions",
            motor::string_t( path.begin(), path.end() ).c_str() );
    }
    if( open ) ImGui::OpenPopup( "Checkouts" );
    ImGui::SetNextWindowPos( { p.x, q.y + 4 } );
    ImGui::SetNextWindowSizeConstraints(
        { choice_width, 0 }, { std::max( choice_width, ImGui::GetIO().DisplaySize.x - p.x - 12.f ),
                                 ImGui::GetIO().DisplaySize.y * 0.65f } );
    if( ImGui::BeginPopup( "Checkouts" ) )
    {
        auto const selected = menu( theme );
        ImGui::EndPopup();
        if( selected != orbit::checkout_switcher::action::none ) return selected;
    }

    if( target )
    {
        ImGui::SameLine();
        ImGui::SetNextItemShortcut(
            ImGuiMod_Alt | ImGuiKey_LeftArrow, ImGuiInputFlags_RouteGlobal );
        bool_t const clicked = ImGui::Button( "##quick-switch", { quick_width, 0 } );
        auto const x = ImGui::GetItemRectMin().x + 17;
        auto const color = ImGui::GetColorU32( theme.accent );
        for( float_t const sign : { -1.f, 1.f } )
        {
            draw->AddLine(
                { x - 7 * sign, y - 3 * sign }, { x + 7 * sign, y - 3 * sign }, color, 1.6f );
            draw->AddLine(
                { x + 7 * sign, y - 3 * sign }, { x + 3 * sign, y - 7 * sign }, color, 1.6f );
        }
        draw_name( target->name, 32, 9 );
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
