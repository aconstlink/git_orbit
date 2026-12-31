#pragma once

#include <scene_mesh.h>

#include <motor/graphics/frontend/gen4/frontend.hpp>
#include <motor/graphics/object/framebuffer_object.h>
#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/render_object.h>
#include <motor/graphics/object/shader_object.h>
#include <motor/graphics/object/state_object.h>

namespace orbit
{
using namespace motor::core::types;

// Motor's frontend records references to these objects for the window's render thread.
class motor_scene
{
  public:

    motor_scene() noexcept;
    motor_scene( motor_scene const & ) = delete;
    motor_scene & operator=( motor_scene const & ) = delete;

    void_t render( motor::graphics::gen4::frontend_mtr_t const fe, orbit::scene_mesh_in_t mesh,
        uint_t const width, uint_t const height ) noexcept;
    void_t release( motor::graphics::gen4::frontend_mtr_t const fe ) noexcept;

  private:

    motor::graphics::framebuffer_object_t target_{ "orbit.history.scene" };
    motor::graphics::state_object_t state_{ "orbit.history.pass" };
    motor::graphics::geometry_object_t geometry_;
    motor::graphics::shader_object_t shader_{ "orbit.history.shader" };
    motor::graphics::render_object_t draw_{ "orbit.history.draw" };
    bool_t configured_ = false;
};
motor_typedef( motor_scene );
} // namespace orbit
