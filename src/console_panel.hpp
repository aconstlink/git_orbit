#pragma once

#include <theme.hpp>

#include <orbit/core/terminal.hpp>
#include <orbit/core/repositories.hpp>

#include <array>

struct ImGuiInputTextCallbackData;

namespace orbit
{
using namespace motor::core::types;

class console_panel
{
  public:

    orbit::core::path_t poll()
    {
        return terminal_.poll();
    }
    bool_t busy() const
    {
        return terminal_.busy();
    }

    float_t height() const;
    void_t draw( orbit::theme_in_t theme, orbit::core::repository_t const * const repo,
        bool_t const allow_submit );

  private:

    void_t draw_header( orbit::theme_in_t theme );
    void_t draw_output( orbit::theme_in_t theme );
    void_t draw_prompt( orbit::theme_in_t theme, orbit::core::repository_t const * const repo,
        bool_t const allow_submit );
    static int_t history_callback( ImGuiInputTextCallbackData * const data );

    orbit::core::terminal_t terminal_;
    orbit::core::path_t checkout_;
    std::array< char_t, 4096 > input_{};
    motor::string_t output_;
    int_t history_index_ = -1;
    int_t input_id_ = 0;
    float_t preferred_height_ = 225.f;
    bool_t expanded_ = false;
    bool_t focus_ = false;
    bool_t follow_ = true;
};
motor_typedef( console_panel );
} // namespace orbit
