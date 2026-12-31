#pragma once

#include <orbit/core/history.h>

namespace orbit::core
{
struct graph_edge
{
    std::size_t child;
    // The row just beyond the loaded prefix represents a continuing edge.
    std::size_t parent;
};
motor_typedef( graph_edge );

struct graph_layout
{
    // One node per history entry. Each track stores its non-overlapping
    // edges in row order, so a viewport can seek straight to visible edges.
    motor::vector< std::size_t > lanes;
    motor::vector< motor::vector< orbit::core::graph_edge_t > > tracks;
};
motor_typedef( graph_layout );

ORBIT_CORE_API orbit::core::graph_layout_t layout_history(
    orbit::core::history_in_t log, std::stop_token const & stop = {} );
} // namespace orbit::core
