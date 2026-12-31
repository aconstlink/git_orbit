#pragma once

#include <theme.h>

#include <orbit/core/push.h>

#include <array>
#include <future>
#include <memory>

namespace orbit
{
using namespace motor::core::types;

class push_panel
{
  public:

    void_t open( orbit::core::path_in_t root );
    void_t close();
    bool_t active() const noexcept
    {
        return !root_.empty();
    }
    bool_t busy() const noexcept
    {
        return reading_.valid() || pushing_.valid();
    }
    // Return true after a push or when returning to the previous panel.
    bool_t draw( orbit::theme_in_t theme, char_cptr_t const back_label );

  private:

    void_t load( motor::string_in_t remote = {}, motor::string_in_t destination = {},
        std::size_t const offset = 0 );
    bool_t finish();
    void_t draw_destination();
    void_t draw_history( orbit::theme_in_t theme );
    void_t confirm( orbit::theme_in_t theme );

    orbit::core::path_t root_;
    orbit::core::push_preview_t preview_;
    std::array< char_t, 1024 > destination_{};
    bool_t set_upstream_ = false;
    bool_t failed_ = false;
    motor::string_t notice_;
    double_t started_ = 0;

    std::shared_ptr< std::atomic< orbit::core::push_phase > > phase_;
    std::future< orbit::core::push_preview_t > reading_;
    std::future< orbit::core::git_result_t > pushing_;
};
motor_typedef( push_panel );
} // namespace orbit
