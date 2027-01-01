#pragma once

#include <theme.h>

#include <orbit/core/graph_layout.h>

namespace orbit
{
using namespace motor::core::types;

// Coordinates are relative to the first row in the scrollable commit list.
struct history_graph
{
    ImVec2 origin;
    float_t stride;
    float_t pitch;
    float_t width;

    history_graph( std::size_t const lanes, float_t const row_height );
    void_t draw_row( orbit::theme_in_t theme, orbit::core::history_entry_in_t entry,
        float_t const row_width, bool_t const selected ) const;
    void_t draw_tracks( orbit::theme_in_t theme, orbit::core::history_in_t log,
        orbit::core::graph_layout_in_t layout, motor::string_in_t selected ) const;
};
motor_typedef( history_graph );
} // namespace orbit
