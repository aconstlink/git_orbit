#pragma once

#include <scene_camera.h>
#include <scene_mesh.h>

#include <optional>

namespace orbit
{
using namespace motor::core::types;

struct scene_node
{
    std::size_t row;
    motor::math::vec3f_t screen;
    float_t radius;
};
motor_typedef( scene_node );

struct history_scene
{
    orbit::scene_mesh_t mesh;
    motor::vector< orbit::scene_node_t > nodes;

    void_t build( orbit::core::history_in_t log, orbit::core::graph_layout_in_t layout,
        orbit::scene_camera_in_t camera, float_t const width, float_t const height,
        std::size_t const selected, bool_t const light );
    std::optional< std::size_t > pick( float_t const x, float_t const y ) const;
};
motor_typedef( history_scene );
} // namespace orbit
