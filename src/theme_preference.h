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

enum class typography_mode
{
    modern,
    classic
};

// Missing or unreadable preferences leave the default dark theme in place.
orbit::theme_mode load_theme_preference();
bool_t save_theme_preference( orbit::theme_mode const mode );

// Typography defaults to modern and is independent of the color theme.
orbit::typography_mode load_typography_preference();
bool_t save_typography_preference( orbit::typography_mode const mode );

// Only an explicit user choice should persist a collapsed sidebar.
bool_t load_navigation_collapsed();
bool_t save_navigation_collapsed( bool_t const collapsed );
} // namespace orbit
