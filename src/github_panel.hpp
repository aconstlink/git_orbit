#pragma once

#include <theme.hpp>

#include <orbit/core/github.hpp>
#include <orbit/core/github_remotes.hpp>

#include <motor/std/map>

#include <array>
#include <future>

namespace orbit
{
using namespace motor::core::types;

class github_panel
{
  public:

    ~github_panel();
    void_t clear_input();
    void_t invalidate_local();
    void_t poll();
    orbit::core::path_t draw( orbit::theme_in_t theme, orbit::core::scan_result_in_t scan );

  private:

    void_t sign_out();
    void_t load();
    void_t refilter();
    void_t draw_sign_in( orbit::theme_in_t theme );
    void_t draw_list( orbit::theme_in_t theme );
    orbit::core::path_t draw_details( orbit::theme_in_t theme, orbit::core::scan_result_in_t scan );

    std::array< char_t, 4097 > token_{};
    std::array< char_t, 256 > filter_{};
    orbit::core::github_get_t client_;
    orbit::core::github_catalog_t catalog_;
    motor::string_t notice_;
    motor::vector< std::size_t > visible_;
    std::size_t selected_ = 0;
    bool_t reset_scroll_ = false;

    motor::map< motor::string_t, motor::vector< orbit::core::path_t > > local_;
    std::size_t unreadable_ = 0;
    bool_t needs_match_ = true;

    std::stop_source cancel_request_;
    std::stop_source cancel_match_;
    std::future< orbit::core::github_catalog_t > reading_;
    std::future< orbit::core::github_matches_t > matching_;
};
motor_typedef( github_panel );
} // namespace orbit
