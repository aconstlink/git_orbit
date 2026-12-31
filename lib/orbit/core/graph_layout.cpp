#include <orbit/core/graph_layout.h>

#include <motor/std/hash_map>

#include <algorithm>
#include <functional>
#include <queue>
#include <string_view>

orbit::core::graph_layout_t orbit::core::layout_history(
    orbit::core::history_in_t log, std::stop_token const & stop )
{
    orbit::core::graph_layout_t result;
    auto const count = log.entries.size();
    result.lanes.reserve( count );

    // Each pending edge owns its lane until it reaches its actual parent.
    // Keep distinct paths to a common ancestor separate until that row.
    motor::hash_map< std::string_view, motor::vector< std::size_t > > incoming;
    std::priority_queue< std::size_t, motor::vector< std::size_t >, std::greater<> > free_lanes;
    auto const acquire = [ & ]()
    {
        if( free_lanes.empty() )
        {
            result.tracks.emplace_back();
            return result.tracks.size() - 1;
        }
        auto const lane = free_lanes.top();
        free_lanes.pop();
        return lane;
    };

    for( std::size_t row = 0; row < count; ++row )
    {
        if( stop.stop_requested() ) return {};
        auto const & entry = log.entries[ row ];
        std::size_t lane;
        if( auto it = incoming.find( entry.id ); it != incoming.end() )
        {
            auto const & paths = it->second;
            lane = *std::min_element( paths.begin(), paths.end() );
            for( auto const path : paths )
            {
                result.tracks[ path ].back().parent = row;
                if( path != lane ) free_lanes.push( path );
            }
            incoming.erase( it );
        }
        else
            lane = acquire();

        result.lanes.push_back( lane );
        if( entry.parents.empty() ) free_lanes.push( lane );
        for( std::size_t i = 0; i < entry.parents.size(); ++i )
        {
            // Continue the first parent straight through a merge. Every other
            // parent starts a separate path, including multi-parent merges.
            auto const path = i ? acquire() : lane;
            result.tracks[ path ].push_back( { row, count } );
            incoming[ entry.parents[ i ] ].push_back( path );
        }
    }
    return result;
}
