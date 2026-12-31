#pragma once

#include <motor/math/vector/vector3.hpp>
#include <motor/math/vector/vector4.hpp>
#include <motor/std/vector>

namespace orbit
{
using namespace motor::core::types;

struct scene_vertex
{
    motor::math::vec4f_t position;
    motor::math::vec4f_t color;
};
motor_typedef( scene_vertex );

struct scene_mesh
{
    motor::vector< orbit::scene_vertex_t > vertices;
    float_t scale_x = 1.f;
    float_t scale_y = 1.f;

    // Camera space looks along +Z. Use a near plane at 0.1 and an infinite far plane.
    orbit::scene_vertex_t vertex(
        motor::math::vec3f_in_t position, motor::math::vec3f_in_t color ) const
    {
        return {
            { position.x() * scale_x, position.y() * scale_y, position.z() - .1f, position.z() },
            motor::math::vec4f_t( color, 1.f ) };
    }

    void_t triangle(
        orbit::scene_vertex_in_t a, orbit::scene_vertex_in_t b, orbit::scene_vertex_in_t c )
    {
        vertices.push_back( a );
        vertices.push_back( b );
        vertices.push_back( c );
    }

    void_t sphere( motor::math::vec3f_in_t center, float_t const radius,
        motor::math::vec3f_in_t color, uint_t const segments );
    void_t tube( motor::math::vec3f_in_t a, motor::math::vec3f_in_t b, float_t const radius,
        motor::math::vec3f_in_t color );
    void_t ring(
        motor::math::vec3f_in_t center, float_t const radius, motor::math::vec3f_in_t color );
};
motor_typedef( scene_mesh );
} // namespace orbit
