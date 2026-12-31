#include <scene_camera.h>

#include <algorithm>
#include <cmath>

namespace
{
using namespace motor::core::types;
constexpr float_t row_spacing = 1.2f;
} // namespace

motor::math::vec3f_t orbit::scene_position( std::size_t const row, std::size_t const lane )
{
    // A slight spiral gives even a linear history depth. Additional lanes
    // are separated horizontally and staggered in depth.
    auto const a = float_t( row ) * .68f;
    auto const l = float_t( lane );
    return { 2.15f * l + .78f * std::sin( a ), -row_spacing * float_t( row ),
        .82f * std::cos( a ) + 1.12f * std::sin( l * 2.04f ) };
}

void_t orbit::scene_camera::rotate()
{
    auto const c = std::cos( yaw_ );
    auto const s = std::sin( yaw_ );
    right_ = { c, 0.f, -s };
    forward_ = { s * std::cos( pitch_ ), std::sin( pitch_ ), c * std::cos( pitch_ ) };
    up_ = forward_.crossed( right_ );
}

void_t orbit::scene_camera::reset(
    orbit::core::graph_layout_in_t layout, std::size_t const selected )
{
    yaw_ = -.37f;
    pitch_ = -.14f;
    rotate();
    moving_ = false;
    pivot_ = {};
    distance_ = 8.8f;
    auto const count = layout.lanes.size();
    if( selected >= count ) return;

    // Frame the local neighborhood, keeping the tip away from the top edge.
    auto const span = std::min< std::size_t >( 5, count );
    auto const first = std::min( selected > 2 ? selected - 2 : 0, count - span );
    auto const node = orbit::scene_position( selected, layout.lanes[ selected ] );
    for( auto i = first; i < first + span; ++i )
        pivot_ += orbit::scene_position( i, layout.lanes[ i ] );
    pivot_ *= 1.f / float_t( span );
    pivot_.x() = std::clamp( pivot_.x(), node.x() - 1.2f, node.x() + 1.2f );
    distance_ = std::min( 8.8f, 4.f + float_t( count ) * .96f );
}

void_t orbit::scene_camera::focus( motor::math::vec3f_in_t position )
{
    destination_ = position;
    moving_ = true;
}

bool_t orbit::scene_camera::advance( float_t const seconds )
{
    if( !moving_ ) return false;
    auto const delta = destination_ - pivot_;
    // Skip long flyovers when jumping from a remote page back to HEAD.
    if( delta.length() < .005f || delta.length() > 2.f * distance_ )
    {
        pivot_ = destination_;
        moving_ = false;
    }
    else
        pivot_ += delta * ( 1.f - std::exp( -14.f * seconds ) );
    return true;
}

void_t orbit::scene_camera::orbit_by( float_t const dx, float_t const dy )
{
    yaw_ -= dx * .009f;
    pitch_ = std::clamp( pitch_ + dy * .008f, -1.32f, 1.32f );
    rotate();
}

void_t orbit::scene_camera::pan( float_t const dx, float_t const dy, float_t const height )
{
    moving_ = false;
    pivot_ += ( up_ * dy - right_ * dx ) * ( distance_ / ( focal * std::max( 1.f, height ) ) );
}

void_t orbit::scene_camera::zoom( float_t const steps )
{
    distance_ = std::clamp( distance_ * std::exp( -.16f * steps ), 2.f, 240.f );
}

motor::math::vec3f_t orbit::scene_camera::view( motor::math::vec3f_in_t world ) const
{
    auto const relative = world - pivot_;
    return { relative.dot( right_ ), relative.dot( up_ ), relative.dot( forward_ ) + distance_ };
}

motor::math::vec3f_t orbit::scene_camera::project(
    motor::math::vec3f_in_t world, float_t const width, float_t const height ) const
{
    auto const point = view( world );
    auto const scale = height * focal / std::max( .1f, point.z() );
    return { width * .5f + point.x() * scale, height * .5f - point.y() * scale, point.z() };
}
