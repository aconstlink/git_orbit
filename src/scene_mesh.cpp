#include <scene_mesh.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
using namespace motor::core::types;

constexpr float_t tau = 2.f * std::numbers::pi_v< float_t >;

// Local Z points from the commit towards the eye. Both the key light and the
// rim stay fixed in this frame, so all commits can reuse the same lighting.
struct surface_sample
{
    motor::math::vec3f_t normal;
    float_t diffuse;
    motor::math::vec3f_t reflected;
};

surface_sample enamel( motor::math::vec3f_in_t normal )
{
    motor::math::vec3f_t const light{ -.48f, .64f, .60f };
    motor::math::vec3f_t const halfway = ( light + motor::math::vec3f_t::forward ).normalized();
    auto const wrap = .5f + .5f * normal.dot( light );
    auto const shine = std::max( 0.f, normal.dot( halfway ) );
    auto const specular = .48f * std::pow( shine, 42.f ) + .14f * std::pow( shine, 9.f );
    auto const rim = std::pow( 1.f - normal.z(), 3.f );
    auto const diffuse = ( .28f + .72f * wrap * wrap ) * ( 1.f - specular ) * ( 1.f - .15f * rim );
    motor::math::vec3f_t const reflected = motor::math::vec3f_t{ .96f, .99f, 1.f } * specular +
                                           motor::math::vec3f_t{ .10f, .17f, .24f } * rim;
    return { normal, diffuse, reflected };
}

// Only the hemisphere facing the eye can contribute to the depth buffer.
template < uint_t segments >
void_t dome( orbit::scene_mesh_ref_t mesh, motor::math::vec3f_in_t center, float_t const radius,
    motor::math::vec3f_in_t color )
{
    constexpr uint_t rings = segments / 4 + 1;
    static auto const samples = []()
    {
        std::array< surface_sample, 1 + segments * rings > table;
        table[ 0 ] = enamel( motor::math::vec3f_t::forward );
        for( uint_t j = 0; j < rings; ++j )
        {
            auto const angle = tau * .25f * float_t( j + 1 ) / float_t( rings );
            auto const radial = std::sin( angle );
            for( uint_t i = 0; i < segments; ++i )
            {
                auto const phi = tau * float_t( i ) / float_t( segments );
                table[ 1 + j * segments + i ] = enamel(
                    { radial * std::cos( phi ), radial * std::sin( phi ), std::cos( angle ) } );
            }
        }
        return table;
    }();

    auto const eye = ( -center ).normalized();
    auto const right = eye.crossed( motor::math::vec3f_t::up ).normalized();
    auto const up = right.crossed( eye );
    auto const point = [ & ]( surface_sample const & sample )
    {
        auto const & n = sample.normal;
        auto const offset = right * n.x() + up * n.y() + eye * n.z();
        return mesh.vertex( center + offset * radius, color * sample.diffuse + sample.reflected );
    };

    std::array< orbit::scene_vertex_t, segments > previous, current;
    previous.fill( point( samples[ 0 ] ) );
    for( uint_t j = 0; j < rings; ++j )
    {
        for( uint_t i = 0; i < segments; ++i )
            current[ i ] = point( samples[ 1 + j * segments + i ] );
        for( uint_t i = 0; i < segments; ++i )
        {
            auto const next = ( i + 1 ) % segments;
            mesh.triangle( previous[ i ], current[ i ], current[ next ] );
            if( j ) mesh.triangle( previous[ i ], current[ next ], previous[ next ] );
        }
        previous = current;
    }
}
} // namespace

void_t orbit::scene_mesh::sphere( motor::math::vec3f_in_t center, float_t const radius,
    motor::math::vec3f_in_t color, uint_t const segments )
{
    if( radius <= 0.f || center.z() <= 0.f ) return;
    if( segments <= 8 )
        dome< 8 >( *this, center, radius, color );
    else if( segments <= 12 )
        dome< 12 >( *this, center, radius, color );
    else if( segments <= 20 )
        dome< 20 >( *this, center, radius, color );
    else
        dome< 32 >( *this, center, radius, color );
}

void_t orbit::scene_mesh::tube( motor::math::vec3f_in_t a, motor::math::vec3f_in_t b,
    float_t const radius, motor::math::vec3f_in_t color )
{
    if( radius <= 0.f ) return;
    auto const axis = ( b - a ).normalized();
    auto const side = a.crossed( axis ).normalized();
    if( side.dot( side ) < .5f )
    {
        sphere( a.z() < b.z() ? a : b, radius, color, 8 );
        return;
    }

    // Two camera-facing strips share a raised highlight. Overlap the ends
    // slightly so adjacent segments of a curved link leave no hairline gaps.
    auto const start = a - axis * ( radius * .32f );
    auto const end = b + axis * ( radius * .32f );
    auto const front = side.crossed( axis ) * radius;
    auto const highlight = color * .78f + motor::math::vec3f_t{ .19f, .21f, .22f };
    auto const v0 = vertex( start + front, highlight );
    auto const v1 = vertex( end + front, highlight );
    for( float_t const sign : { -1.f, 1.f } )
    {
        auto const normal = side * sign;
        auto const edge = color * ( .65f + .14f * ( normal.y() - normal.x() ) );
        auto const e0 = vertex( start + normal * radius, edge );
        auto const e1 = vertex( end + normal * radius, edge );
        triangle( v0, e0, e1 );
        triangle( v0, e1, v1 );
    }
}

void_t orbit::scene_mesh::ring(
    motor::math::vec3f_in_t center, float_t const radius, motor::math::vec3f_in_t color )
{
    if( radius <= 0.f || center.z() <= 0.f ) return;
    // The upper arc passes behind the sphere. The lower arc crosses its face.
    auto const eye = ( -center ).normalized();
    auto const right = eye.crossed( motor::math::vec3f_t::up ).normalized();
    auto const up = right.crossed( eye );
    auto const major = ( right * .92f + up * .392f ) * radius;
    auto const minor = ( ( up * .92f - right * .392f ) * .28f - eye * .96f ) * radius;
    constexpr uint_t count = 64;
    auto last = center + major;
    for( uint_t i = 1; i <= count; ++i )
    {
        auto const angle = tau * float_t( i ) / float_t( count );
        auto const depth = std::sin( angle );
        auto const next = center + major * std::cos( angle ) + minor * depth;
        tube( last, next, radius * .0225f, color * ( .86f - .14f * depth ) );
        last = next;
    }
}
