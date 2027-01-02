#pragma once

#include <branches_panel.h>
#include <changes_panel.h>
#include <checkout_switcher.h>
#include <console_panel.h>
#include <favorites.h>
#include <files_panel.h>
#include <github_panel.h>
#include <history_panel.h>
#include <push_panel.h>
#include <theme.h>
#include <workspace_dialog.h>

#include <orbit/core/repositories.h>
#include <orbit/core/status_loader.hpp>

#include <array>
#include <memory>

namespace orbit
{
using namespace motor::core::types;

enum class local_view
{
    repositories,
    changes,
    history,
    branches,
    files
};

class workspace
{
  public:

    explicit workspace( orbit::core::path_in_t root );
    void_t draw( orbit::scene_renderer_in_t render = {} );

    bool_t status_pending() const noexcept
    {
        return !checkout_.empty() && !changes_.loaded();
    }

  private:

    bool_t busy() const noexcept
    {
        return workspace_dialog_.busy() || changes_.busy() || push_.busy() || history_.busy() ||
               branches_.busy();
    }

    void_t refresh();
    void_t select_repository( orbit::core::repository_in_t repo );
    void_t load_checkout( bool_t const after_pull = false );
    void_t navigate( orbit::local_view const next );
    orbit::local_view visible_view() const noexcept;
    static constexpr float_t sidebar_width = 190.f;
    static constexpr float_t rail_width = 56.f;
    static constexpr float_t overlay_threshold = sidebar_width + 300.f;
    static constexpr float_t header_height = 52.f;
    void_t choose_view( orbit::local_view const view );
    float_t draw_header( float_t const width );
    bool_t draw_navigation( float_t const width );
    void_t draw_settings( float_t const width, bool_t const open );
    void_t draw_list();
    void_t open_workspace( orbit::workspace_target const & target );
    void_t workspace_row( orbit::named_workspace_in_t item );
    void_t workspace_menu();
    void_t draw_content( orbit::scene_renderer_in_t render );
    void_t command_finished( orbit::core::path_in_t path );
    void_t draw_details( orbit::scene_renderer_in_t render );

    std::array< char_t, 4096 > folder_{};
    orbit::core::scan_result_t scan_;
    orbit::favorite_paths_t favorites_ = orbit::load_favorites();
    bool_t favorites_saved_ = true;
    orbit::checkout_switcher_t checkout_;
    orbit::workspace_catalog_t catalog_;
    orbit::workspace_dialog_t workspace_dialog_;
    motor::string_t workspace_error_;
    std::unique_ptr< orbit::console_panel_t > console_ =
        std::make_unique< orbit::console_panel_t >();
    orbit::local_view view_ = orbit::local_view::changes;
    orbit::local_view last_detail_ = orbit::local_view::changes;
    bool_t keep_changes_open_ = false;
    orbit::changes_panel_t changes_;
    orbit::history_panel_t history_;
    orbit::branches_panel_t branches_;
    orbit::files_panel_t files_;
    orbit::push_panel_t push_;

    // Motor moves the app during startup. The worker needs a stable address.
    std::unique_ptr< orbit::core::status_loader_t > loader_ =
        std::make_unique< orbit::core::status_loader_t >();
    std::array< char_t, 128 > filter_{};
    orbit::theme_t theme_;
    bool_t pretty_diff_ = true;
    bool_t theme_saved_ = true;
    bool_t typography_saved_ = true;
    bool_t collapsed_ = orbit::load_navigation_collapsed();
    bool_t expand_narrow_ = false;
    bool_t navigation_saved_ = true;
    bool_t configured_ = false;
    bool_t show_github_ = false;
    std::unique_ptr< orbit::github_panel_t > github_ = std::make_unique< orbit::github_panel_t >();
};
motor_typedef( workspace );
} // namespace orbit
