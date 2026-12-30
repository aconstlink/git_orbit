#pragma once

#include <changes_panel.hpp>
#include <console_panel.hpp>
#include <github_panel.hpp>
#include <push_panel.hpp>
#include <theme.hpp>

#include <orbit/core/repositories.hpp>
#include <orbit/core/status_loader.hpp>

#include <array>
#include <memory>

namespace orbit
{
using namespace motor::core::types;

class workspace
{
  public:

    explicit workspace( orbit::core::path_in_t root );
    void_t draw();

    bool_t status_pending() const noexcept
    {
        return !selection_.empty() && !changes_.loaded();
    }

  private:

    void_t refresh();
    void_t select_repository( orbit::core::repository_in_t repo );
    void_t draw_local();
    void_t draw_list();
    void_t draw_content();
    void_t command_finished( orbit::core::path_in_t path );
    void_t draw_details();

    std::array< char_t, 4096 > folder_{};
    orbit::core::scan_result_t scan_;
    motor::string_t selection_;
    std::unique_ptr< orbit::console_panel_t > console_ =
        std::make_unique< orbit::console_panel_t >();
    orbit::changes_panel_t changes_;
    orbit::push_panel_t push_;

    // Motor moves the app during startup. The worker needs a stable address.
    std::unique_ptr< orbit::core::status_loader_t > loader_ =
        std::make_unique< orbit::core::status_loader_t >();
    std::array< char_t, 128 > filter_{};
    orbit::theme_t theme_;
    bool_t theme_saved_ = true;
    bool_t configured_ = false;
    bool_t show_github_ = false;
    std::unique_ptr< orbit::github_panel_t > github_ = std::make_unique< orbit::github_panel_t >();
};
motor_typedef( workspace );
} // namespace orbit
