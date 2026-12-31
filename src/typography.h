#pragma once

#include <theme_preference.h>

#include <motor/base/macros/typedef.h>
#include <motor/std/string>
#include <imgui.h>

namespace orbit
{
using namespace motor::core::types;

// Fit a single-line name to the current font, preserving the distinguishing end.
motor::string_t fit_name( motor::string_in_t name, float_t const width );

// ImGui owns the fonts. Keep their handles local to the workspace's atlas.
class typography
{
  public:

    void_t load( ImFontAtlas & atlas );

    orbit::typography_mode mode = orbit::typography_mode::modern;
    bool_t supports_modern() const noexcept
    {
        return regular_ != nullptr;
    }
    ImFont * body() const noexcept
    {
        return mode == orbit::typography_mode::modern && regular_ ? regular_ : mono_;
    }
    ImFont * strong() const noexcept
    {
        return mode == orbit::typography_mode::modern && semibold_ ? semibold_ : body();
    }
    ImFont * code() const noexcept
    {
        return mono_;
    }

  private:

    ImFont * regular_ = nullptr;
    ImFont * semibold_ = nullptr;
    ImFont * mono_ = nullptr;
};
motor_typedef( typography );
} // namespace orbit
