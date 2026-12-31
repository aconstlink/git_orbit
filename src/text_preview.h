#pragma once

#include <theme.h>

#include <motor/std/string>
#include <motor/std/vector>

#include <stop_token>

namespace orbit
{
using namespace motor::core::types;

struct text_preview
{
    enum class format
    {
        file,
        patch
    };

    motor::string_t text;

    void_t index( format const mode, std::stop_token const & stop = {} );
    void_t draw( orbit::theme_in_t theme ) const;

  private:

    struct line_info
    {
        std::size_t offset;
        std::size_t prefix;
    };

    format mode_ = format::file;
    motor::vector< line_info > lines_;
};
motor_typedef( text_preview );
} // namespace orbit
