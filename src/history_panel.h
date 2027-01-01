#pragma once

#include <panel_reader.hpp>
#include <patch_preview.h>
#include <scene_view.h>

#include <orbit/core/graph_layout.h>
#include <orbit/core/status.h>

#include <future>
#include <memory>
#include <optional>

namespace orbit
{
using namespace motor::core::types;

class history_panel
{
  public:

    void_t select( orbit::core::path_in_t root );
    void_t refresh();
    bool_t busy() const noexcept
    {
        return pulling_.valid();
    }
    bool_t finish_pull();
    bool_t has_pull_result() const noexcept
    {
        return !pull_result_.output.empty() || !pull_result_.error.empty();
    }
    void_t dismiss_pull()
    {
        pull_result_ = {};
    }
    void_t draw( orbit::theme_in_t theme, bool_ref_t pretty,
        std::shared_ptr< orbit::core::status_t const > const & status,
        orbit::scene_renderer_in_t render = {} );

  private:

    struct snapshot : orbit::core::history_t
    {
        orbit::core::graph_layout_t graph;
        std::optional< std::size_t > head;
    };

    void_t request_history( std::size_t const limit );
    void_t update_history();
    void_t select_row( std::size_t const row );
    void_t draw_controls(
        orbit::theme_in_t theme, std::shared_ptr< orbit::core::status_t const > const & status );
    void_t draw_list( orbit::theme_in_t theme );
    void_t draw_split(
        orbit::theme_in_t theme, bool_ref_t pretty, orbit::scene_renderer_in_t render );
    void_t draw_graph(
        orbit::theme_in_t theme, orbit::scene_renderer_in_t render, bool_t const stacked );
    void_t draw_details( orbit::theme_in_t theme, bool_ref_t pretty );

    orbit::core::path_t root_;
    orbit::panel_reader< snapshot > log_reader_;
    orbit::panel_reader< orbit::patch_preview_t > patch_reader_;
    std::optional< snapshot > history_;
    orbit::core::history_scope scope_ = orbit::core::history_scope::all_branches;
    std::future< orbit::core::git_result_t > pulling_;
    orbit::core::git_result_t pull_result_;
    double_t notice_until_ = 0.0;
    motor::string_t load_error_;
    motor::string_t selected_;
    std::size_t row_ = 0;
    bool_t show_scene_ = false;
    orbit::scene_view_t scene_;
    std::optional< std::size_t > reveal_;
    orbit::patch_preview_t preview_;
};
motor_typedef( history_panel );
} // namespace orbit
