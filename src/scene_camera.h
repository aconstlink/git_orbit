#pragma once

#include <orbit/core/graph_layout.h>

#include <motor/math/vector/vector3.hpp>

namespace orbit
{
using namespace motor::core::types;

// Coordinates depend only on row and lane, so older pages never move existing commits.
motor::math::vec3f_t scene_position( std::size_t const row, std::size_t const lane );

class scene_camera
{
  public:

    void_t reset( orbit::core::graph_layout_in_t layout, std::size_t const selected );
    void_t focus( motor::math::vec3f_in_t position );
    bool_t advance( float_t const seconds );
    void_t orbit_by( float_t const dx, float_t const dy );
    void_t pan( float_t const dx, float_t const dy, float_t const height );
    void_t zoom( float_t const steps );

    motor::math::vec3f_t view( motor::math::vec3f_in_t world ) const;
    motor::math::vec3f_t project(
        motor::math::vec3f_in_t world, float_t const width, float_t const height ) const;

    // Vertical focal length in viewport heights.
    static constexpr float_t focal = 1.22f;

  private:

    void_t rotate();
    motor::math::vec3f_t right_, up_, forward_;
    motor::math::vec3f_t pivot_, destination_;
    float_t yaw_ = 0.f;
    float_t pitch_ = 0.f;
    float_t distance_ = 8.f;
    bool_t moving_ = false;
};
motor_typedef( scene_camera );
} // namespace orbit
