#include <history_scene.h>
#include <scene_camera.h>
#include <scene_mesh.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const ok, char_cptr_t const description )
{
    if( !ok ) throw std::runtime_error( description );
}

bool_t close_to( float_t const a, float_t const b )
{
    return std::abs( a - b ) < .001f;
}

void_t check_framing( orbit::core::history_in_t log )
{
    auto const layout = orbit::core::layout_history( log );
    orbit::scene_camera_t camera;
    orbit::scene_mesh_t mesh;
    orbit::history_scene_t scene;
    constexpr float_t width = 720.f, height = 400.f;
    mesh.scale_y = 2.f * orbit::scene_camera_t::focal;
    mesh.scale_x = mesh.scale_y * height / width;
    for( std::size_t row = 0; row < layout.lanes.size(); ++row )
    {
        camera.reset( layout, row );
        auto const world = orbit::scene_position( row, layout.lanes[ row ] );
        auto const screen = camera.project( world, width, height );
        check( screen.z() > .1f && screen.x() > 0 && screen.x() < width && screen.y() > 0 &&
                   screen.y() < height,
            "Selected commit out of view after reset" );

        // Picking must agree with the perspective divide used to draw the scene.
        auto const clip = mesh.vertex( camera.view( world ), {} ).position;
        check( close_to( screen.x(), ( 1.f + clip.x() / clip.w() ) * width * .5f ) &&
                   close_to( screen.y(), ( 1.f - clip.y() / clip.w() ) * height * .5f ) &&
                   close_to( screen.z(), clip.w() ),
            "Projected commit and mesh disagree" );

        scene.build( log, layout, camera, width, height, row, false );
        check( scene.nodes.size() == log.entries.size() && scene.mesh.vertices.size() > 6,
            "The local graph should fit within this viewport" );
        check(
            scene.pick( screen.x(), screen.y() ) == row, "Projected node picked the wrong commit" );
        check( !scene.pick( 0, 0 ), "Empty space should not select a commit" );
    }
}

void_t picking_test()
{
    orbit::history_scene_t scene;
    scene.nodes = { { 1, { 20.f, 50.f, 3.f }, 6.f }, { 0, { 20.f, 50.f, 8.f }, 9.f } };
    check( scene.pick( 20.f, 50.f ) == 1, "Nearest sphere must win at an overlap" );
    check( scene.pick( 28.f, 50.f ) == 0, "Exposed part of a distant sphere" );
}

void_t camera_test()
{
    orbit::core::history_t log;
    orbit::scene_camera_t camera;
    camera.reset( orbit::core::layout_history( log ), 0 );
    auto const empty = camera.project( {}, 640, 480 );
    check( close_to( empty.x(), 320 ) && close_to( empty.y(), 240 ) && empty.z() > 0,
        "Empty history camera" );

    for( uint_t i = 0; i < 4; ++i ) log.entries.emplace_back().id = motor::to_string( i );
    for( uint_t i = 0; i < 3; ++i ) log.entries[ i ].parents = { log.entries[ i + 1 ].id };
    check_framing( log );
    log.entries[ 0 ].parents = { "1", "2" };
    log.entries[ 1 ].parents = { "3" };
    check_framing( log );

    auto const graph = orbit::core::layout_history( log );
    camera.reset( graph, 0 );
    auto const target = orbit::scene_position( 2, graph.lanes[ 2 ] );
    auto const initial = camera.view( target );
    camera.orbit_by( 55.f, 0.f );
    check( !close_to( initial.x(), camera.view( target ).x() ), "Horizontal orbit" );
    camera.orbit_by( 0.f, 1000.f );
    auto const pole = camera.view( target );
    camera.orbit_by( 0.f, 1000.f );
    check( close_to( ( camera.view( target ) - pole ).length(), 0.f ), "Pitch limit" );

    camera.focus( target );
    check( camera.advance( .016f ) && camera.advance( .016f ), "Nearby focus should animate" );
    for( uint_t i = 0; i < 90; ++i ) camera.advance( .016f );
    auto const focus = camera.project( target, 640, 480 );
    check( !camera.advance( .016f ) && close_to( focus.x(), 320 ) && close_to( focus.y(), 240 ),
        "Focus did not settle on the commit" );
    camera.zoom( 100.f );
    check( close_to( camera.view( target ).z(), 2.f ), "Near zoom limit" );
    camera.zoom( -100.f );
    check( close_to( camera.view( target ).z(), 240.f ), "Far zoom limit" );
    camera.focus( {} );
    camera.pan( 22.f, -11.f, 480.f );
    auto const moved = camera.project( target, 640, 480 );
    check( !camera.advance( .016f ) && close_to( moved.x(), 342 ) && close_to( moved.y(), 229 ),
        "Pan should follow the pointer and cancel focus" );
    camera.reset( graph, 0 );
    check(
        close_to( ( camera.view( target ) - initial ).length(), 0.f ), "Reset after navigation" );
    auto const far_commit = orbit::scene_position( 5000, 0 );
    camera.focus( far_commit );
    camera.advance( .016f );
    auto const jump = camera.project( far_commit, 640, 480 );
    check( !camera.advance( .016f ) && close_to( jump.x(), 320 ) && close_to( jump.y(), 240 ),
        "Distant selection should jump directly to the target" );
}

void_t mesh_test()
{
    orbit::scene_mesh_t mesh;
    motor::math::vec3f_t const center{ 0, 0, 6 }, color{ .3f, .7f, .8f };
    mesh.sphere( center, 1.f, color, 8 );
    auto const coarse = mesh.vertices.size();
    mesh.vertices.clear();
    mesh.sphere( center, 1.f, color, 32 );
    check( coarse > 0 && coarse % 3 == 0 && mesh.vertices.size() > coarse &&
               mesh.vertices.size() % 3 == 0,
        "Sphere tessellation" );

    float_t front = 0.f, shadow = 1.f;
    for( auto const & v : mesh.vertices )
    {
        auto const & p = v.position;
        motor::math::vec3f_t const normal{ p.x(), p.y(), p.w() - center.z() };
        check( close_to( normal.length(), 1.f ), "Sphere radius" );
        if( close_to( p.w(), 5.f ) ) front = v.color.y();
        if( p.x() > .3f && p.y() < -.3f ) shadow = std::min( shadow, v.color.y() );
    }
    check( front > shadow + .2f, "Missing front lighting or shadow" );
    auto const sphere_end = mesh.vertices.size();
    mesh.tube( center, { 1, 2, 7 }, .05f, color );
    check( mesh.vertices.size() == sphere_end + 12, "Tube triangle count" );
    mesh.tube( center, center, .05f, color );
    auto const ring_start = mesh.vertices.size();
    mesh.ring( center, 1.65f, color );
    bool_t near_arc = false, far_arc = false;
    for( std::size_t i = 0; i < mesh.vertices.size(); ++i )
    {
        auto const & v = mesh.vertices[ i ];
        for( uint_t k = 0; k < 4; ++k )
            check( std::isfinite( v.position[ k ] ) && std::isfinite( v.color[ k ] ),
                "Invalid vertex" );
        check( v.position.z() > 0.f && v.position.z() < v.position.w(), "Clip depth" );
        if( i < ring_start ) continue;
        near_arc |= v.position.w() < 5.f;
        far_arc |= v.position.w() > 7.f;
    }
    check( near_arc && far_arc && mesh.vertices.size() % 3 == 0, "Ring must surround the sphere" );
}
} // namespace

int_t main()
{
    try
    {
        camera_test();
        picking_test();
        mesh_test();
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
