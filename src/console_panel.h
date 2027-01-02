#pragma once

#include <theme.h>
#include <panel_reader.hpp>
#include <orbit/core/workspace_info.h>

#include <orbit/core/terminal.h>
#include <orbit/core/repositories.h>

#include <array>
#include <string_view>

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

    bool_t expanded() const noexcept
    {
        return expanded_;
    }

    void_t select( orbit::core::path_in_t path )
    {
        terminal_.select( path );
    }
    void_t toggle();
    void_t focus();
    std::string_view last_entry() const;
    float_t height() const;
    void_t draw( orbit::theme_in_t theme, orbit::core::repository_t const * const repo,
        bool_t const allow_submit );

  private:

    void_t draw_header( orbit::theme_in_t theme );
    void_t draw_output( orbit::theme_in_t theme );
    void_t draw_prompt( orbit::theme_in_t theme, orbit::core::repository_t const * const repo,
        bool_t const allow_submit );
    static int_t history_callback( ImGuiInputTextCallbackData * const data );

    bool_t confirm_submodule_command( orbit::theme_in_t theme, bool_t const submit );
    orbit::panel_reader< orbit::core::workspace_info_t > preview_;
    orbit::core::workspace_info_t reviewed_;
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
