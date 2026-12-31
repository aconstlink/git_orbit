#include <history_scene.h>

#include <algorithm>
#include <cmath>

namespace
{
using namespace motor::core::types;

motor::math::vec3f_t hue( std::size_t const lane, bool_t const light )
{
    static motor::math::vec3f_t const colors[] = { { .28f, .97f, .84f }, { .37f, .69f, 1.f },
        { 1.f, .73f, .34f }, { .80f, .59f, 1.f }, { 1.f, .47f, .61f } };
    return colors[ lane % 5 ] * ( light ? .79f : 1.f );
}

void_t backdrop( orbit::scene_mesh_ref_t mesh, bool_t const light )
{
    motor::math::vec4f_t const top = light ? motor::math::vec4f_t{ .87f, .93f, .98f, 1.f }
                                           : motor::math::vec4f_t{ .043f, .071f, .13f, 1.f };
    motor::math::vec4f_t const bottom = light ? motor::math::vec4f_t{ .98f, .99f, 1.f, 1.f }
                                              : motor::math::vec4f_t{ .085f, .13f, .20f, 1.f };
    constexpr float_t horizon = .999999f;
    orbit::scene_vertex_t const a{ { -1.f, 1.f, horizon, 1.f }, top },
        b{ { 1.f, 1.f, horizon, 1.f }, top }, c{ { 1.f, -1.f, horizon, 1.f }, bottom },
        d{ { -1.f, -1.f, horizon, 1.f }, bottom };
    mesh.triangle( a, b, c );
    mesh.triangle( a, c, d );
}

bool_t outside( orbit::scene_mesh_in_t mesh, motor::math::vec3f_in_t a, motor::math::vec3f_in_t b )
{
    if( std::max( a.z(), b.z() ) < .1f ) return true;
    auto const beyond = []( float_t const u, float_t const v, float_t const limit )
    {
        return std::min( u, v ) > limit || std::max( u, v ) < -limit;
    };
    auto const z = std::max( a.z(), b.z() );
    return beyond( a.x(), b.x(), z / mesh.scale_x + .2f ) ||
           beyond( a.y(), b.y(), z / mesh.scale_y + .2f );
}

// Smoothly diverge from a merge and join the parent at its actual node. A
// continuation past the last loaded row ends in a short, tapered segment.
void_t draw_link( orbit::scene_mesh_ref_t mesh, orbit::scene_camera_in_t camera,
    orbit::core::graph_layout_in_t layout, orbit::core::graph_edge_in_t edge,
    std::size_t const lane, motor::math::vec3f_in_t color )
{
    auto const first = layout.lanes[ edge.child ];
    bool_t const open = edge.parent == layout.lanes.size();
    auto const last = open ? lane : layout.lanes[ edge.parent ];
    auto const start = camera.view( orbit::scene_position( edge.child, first ) );
    auto const finish = camera.view( orbit::scene_position( edge.parent, last ) );
    auto const from = camera.view( orbit::scene_position( edge.child, lane ) );
    auto const to = camera.view( orbit::scene_position( edge.parent, lane ) );
    auto const span = float_t( edge.parent - edge.child );
    auto const depart = std::min( .48f, .75f / span );
    auto const run = to - from;
    auto const point = [ & ]( float_t const t )
    {
        auto const ease = []( float_t const x )
        {
            auto const v = std::clamp( x, 0.f, 1.f );
            return v * v * ( 3.f - 2.f * v );
        };
        return from + run * t + ( start - from ) * ease( 1.f - t / depart ) +
               ( finish - to ) * ease( 1.f - ( 1.f - t ) / depart );
    };
    auto previous = start;
    auto const segment = [ & ]( float_t const t )
    {
        auto const next = point( t );
        if( !outside( mesh, previous, next ) )
        {
            auto const thickness = std::clamp( ( previous.z() + next.z() ) * .0018f, .021f, .12f );
            mesh.tube( previous, next, thickness * ( open ? 1.f - t * .8f : 1.f ), color );
        }
        previous = next;
    };
    if( first != lane )
        for( int_t i = 1; i <= 8; ++i ) segment( depart * float_t( i ) / 8.f );
    if( last != lane )
        for( int_t i = 8; i > 0; --i ) segment( 1.f - depart * float_t( i ) / 8.f );
    segment( 1.f );
}
} // namespace

void_t orbit::history_scene::build( orbit::core::history_in_t log,
    orbit::core::graph_layout_in_t layout, orbit::scene_camera_in_t camera, float_t const width,
    float_t const height, std::size_t const selected, bool_t const light )
{
    mesh.vertices.clear();
    nodes.clear();
    if( width < 1.f || height < 1.f ) return;
    mesh.scale_y = 2.f * orbit::scene_camera::focal;
    mesh.scale_x = mesh.scale_y * height / width;
    backdrop( mesh, light );

    for( std::size_t lane = 0; lane < layout.tracks.size(); ++lane )
    {
        auto const color = hue( lane, light ) * .82f;
        for( auto const & edge : layout.tracks[ lane ] )
            draw_link( mesh, camera, layout, edge, lane, color );
    }
    for( std::size_t row = 0; row < layout.lanes.size(); ++row )
    {
        auto const & entry = log.entries[ row ];
        auto const lane = layout.lanes[ row ];
        auto const world = orbit::scene_position( row, lane );
        auto const view = camera.view( world );
        if( view.z() < .4f ) continue;
        auto const screen = camera.project( world, width, height );
        auto const scale = height * orbit::scene_camera::focal / view.z();
        auto const radius = entry.head ? .245f : entry.parents.size() > 1 ? .21f : .155f;
        auto const pixels = scale * radius;
        auto const margin = 1.8f * pixels;
        if( screen.x() < -margin || screen.x() > width + margin || screen.y() < -margin ||
            screen.y() > height + margin )
            continue;

        nodes.push_back( { row, screen, pixels } );
        auto const color = hue( lane, light );
        mesh.sphere( view, radius, color,
            pixels > 17  ? 32
            : pixels > 7 ? 20
            : pixels > 4 ? 12
                         : 8 );
        if( entry.head ) mesh.ring( view, 1.65f * radius, hue( 2, light ) );
        if( row == selected && !entry.head ) mesh.ring( view, 1.65f * radius, hue( 0, light ) );
    }
    std::ranges::sort( nodes, []( orbit::scene_node_in_t a, orbit::scene_node_in_t b )
    { return a.screen.z() < b.screen.z(); } );
}

std::optional< std::size_t > orbit::history_scene::pick( float_t const x, float_t const y ) const
{
    // Test the frontmost visible disc first. A small pick tolerance also
    // keeps distant commits reachable without obscuring closer neighbors.
    std::optional< std::size_t > closest;
    auto best = 7.f * 7.f;
    for( auto const & node : nodes )
    {
        auto const dx = node.screen.x() - x;
        auto const dy = node.screen.y() - y;
        auto const distance = dx * dx + dy * dy;
        if( distance <= node.radius * node.radius ) return node.row;
        if( distance < best )
        {
            closest = node.row;
            best = distance;
        }
    }
    return closest;
}
