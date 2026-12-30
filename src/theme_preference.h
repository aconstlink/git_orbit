#pragma once

#include <motor/base/types.hpp>

namespace orbit
{
using namespace motor::core::types;

enum class theme_mode
{
    dark,
    light
};

// Missing or unreadable preferences leave the default dark theme in place.
orbit::theme_mode load_theme_preference();
bool_t save_theme_preference( orbit::theme_mode const mode );
} // namespace orbit
