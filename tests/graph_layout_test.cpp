#include <orbit/core/graph_layout.h>

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const condition, char_cptr_t const description )
{
    if( !condition ) throw std::runtime_error( description );
}

// Each input row lists the row numbers of its parents, in Git order.
// Grow the page one commit at a time to exercise every possible boundary.
motor::vector< std::size_t > check_layout(
    motor::vector< motor::vector< std::size_t > > const & parents )
{
    orbit::core::history_t log;
    motor::vector< std::size_t > lanes;
    for( std::size_t count = 0; count <= parents.size(); ++count )
    {
        if( count )
        {
            auto & entry = log.entries.emplace_back();
            entry.id = motor::to_string( count - 1 );
            for( auto const parent : parents[ count - 1 ] )
                entry.parents.push_back( motor::to_string( parent ) );
        }
        log.has_more = count < parents.size();
        auto const graph = orbit::core::layout_history( log );
        if( !count ) check( graph.tracks.empty(), "Empty history should have no tracks" );
        check( graph.lanes.size() == count, "Expected one node per commit" );
        check( std::equal( lanes.begin(), lanes.end(), graph.lanes.begin() ),
            "Loading older commits moved an existing node" );
        lanes = graph.lanes;

        motor::vector< motor::vector< std::size_t > > actual( count );
        motor::vector< std::size_t > first_parent( count, count + 1 );
        for( std::size_t lane = 0; lane < graph.tracks.size(); ++lane )
        {
            std::size_t end = 0;
            for( auto const & edge : graph.tracks[ lane ] )
            {
                check( end <= edge.child && edge.child < edge.parent && edge.parent <= count,
                    "Unordered, overlapping or out-of-range edge" );
                for( auto row = edge.child + 1; row < edge.parent; ++row )
                    check( lanes[ row ] != lane, "Edge passes through an unrelated commit" );
                end = edge.parent;
                actual[ edge.child ].push_back( edge.parent );
                if( lanes[ edge.child ] == lane ) first_parent[ edge.child ] = edge.parent;
            }
        }
        for( std::size_t row = 0; row < count; ++row )
        {
            auto expected = parents[ row ];
            for( auto & parent : expected ) parent = std::min( parent, count );
            if( !expected.empty() )
                check( first_parent[ row ] == expected.front(),
                    "The first parent should continue in the child's lane" );
            std::ranges::sort( expected );
            std::ranges::sort( actual[ row ] );
            check( actual[ row ] == expected, "Missing, duplicate or incorrect parent link" );
        }
    }

    std::stop_source stop;
    stop.request_stop();
    auto const cancelled = orbit::core::layout_history( log, stop.get_token() );
    check( cancelled.lanes.empty() && cancelled.tracks.empty(), "Cancelled layout leaked rows" );
    return lanes;
}
} // namespace

int_t main()
{
    try
    {
        check( check_layout( { { 1 }, { 2 }, {} } ) == motor::vector< std::size_t >{ 0, 0, 0 },
            "Linear history should stay in one lane" );
        check( check_layout( { { 3 }, {}, {}, {} } ) == motor::vector< std::size_t >{ 0, 1, 1, 0 },
            "Disconnected tips should reuse the first available lane" );
        check_layout( { { 2, 1 }, { 3 }, { 3 }, {} } );
        check_layout( { { 3, 1, 2 }, { 4 }, { 4 }, { 4 }, {} } );
        check_layout( { { 4 }, { 4 }, { 3 }, { 4 }, {} } );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
