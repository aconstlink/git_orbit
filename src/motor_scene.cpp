#include <motor_scene.h>

#include <motor/graphics/variable/variable_set.hpp>

#include <algorithm>
#include <utility>

namespace
{
using namespace motor::core::types;

// The camera and picking code use 0 <= z <= w. Only OpenGL needs a
// conversion to -w <= z <= w. Keep w for perspective-correct interpolation.
motor::graphics::shader_set_t glsl_shaders( motor::string_in_t version )
{
    motor::graphics::shader_set_t shaders;
    shaders.set_vertex_shader( motor::graphics::shader_t( version + R"(
        in vec4 in_pos;
        in vec4 in_color;
        out vec4 color;

        void main()
        {
            gl_Position = vec4(in_pos.xy, 2.0 * in_pos.z - in_pos.w, in_pos.w);
            color = in_color;
        }
    )" ) );
    shaders.set_pixel_shader( motor::graphics::shader_t( version + R"(
        #ifdef GL_ES
        precision highp float;
        #endif

        in vec4 color;
        out vec4 out_color;

        void main()
        {
            out_color = color;
        }
    )" ) );
    return shaders;
}

motor::graphics::shader_set_t hlsl_shaders()
{
    motor::graphics::shader_set_t shaders;
    shaders.set_vertex_shader( motor::graphics::shader_t( R"(
        struct Vertex
        {
            float4 position : SV_POSITION;
            float4 color : COLOR0;
        };

        Vertex VS(float4 in_pos : POSITION, float4 in_color : COLOR0)
        {
            Vertex v;
            v.position = in_pos;
            v.color = in_color;
            return v;
        }
    )" ) );
    shaders.set_pixel_shader( motor::graphics::shader_t( R"(
        // Keep the vertex output order so COLOR0 is read from register 1.
        float4 PS(float4 position : SV_POSITION, float4 color : COLOR0) : SV_Target
        {
            return color;
        }
    )" ) );
    return shaders;
}

motor::graphics::render_state_sets_t scene_state( uint_t const width, uint_t const height )
{
    motor::graphics::render_state_sets_t state;
    state.view_s.do_change = true;
    state.view_s.ss.do_activate = true;
    state.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, width, height );

    state.depth_s.do_change = true;
    state.depth_s.ss.do_activate = true;
    state.depth_s.ss.do_depth_write = true;
    state.clear_s.do_change = true;
    state.clear_s.ss.do_activate = true;
    state.clear_s.ss.do_color_clear = true;
    state.clear_s.ss.do_depth_clear = true;
    state.clear_s.ss.clear_color = motor::math::vec4f_t( 0.f );

    state.scissor_s.do_change = true;
    state.scissor_s.ss.do_activate = false;
    state.polygon_s.do_change = true;
    state.polygon_s.ss.do_activate = false;
    state.blend_s.do_change = true;
    state.blend_s.ss.do_activate = false;
    return state;
}
} // namespace

orbit::motor_scene::motor_scene() noexcept
{
    target_.set_target( motor::graphics::color_target_type::rgba_uint_8 )
        .set_target( motor::graphics::depth_stencil_target_type::depth32 );
    state_.resize( 1 );

    static_assert( sizeof( orbit::scene_vertex_t ) == 8 * sizeof( float_t ) );
    motor::graphics::vertex_buffer_t vertices( motor::graphics::usage_type::buffer_dynamic );
    vertices.add_layout_element( motor::graphics::vertex_attribute::position,
        motor::graphics::type::tfloat, motor::graphics::type_struct::vec4 );
    vertices.add_layout_element( motor::graphics::vertex_attribute::color0,
        motor::graphics::type::tfloat, motor::graphics::type_struct::vec4 );
    geometry_ = motor::graphics::geometry_object_t( "orbit.history.triangles",
        motor::graphics::primitive_type::triangles, std::move( vertices ) );

    shader_.insert( motor::graphics::shader_api_type::glsl_4_0, glsl_shaders( "#version 140\n" ) );
    shader_.insert(
        motor::graphics::shader_api_type::glsles_3_0, glsl_shaders( "#version 300 es\n" ) );
    shader_.insert( motor::graphics::shader_api_type::hlsl_5_0, hlsl_shaders() );
    shader_.shader_bindings()
        .add_vertex_input_binding( motor::graphics::vertex_attribute::position, "in_pos" )
        .add_vertex_input_binding( motor::graphics::vertex_attribute::color0, "in_color" );
    draw_.link_geometry( geometry_.name() );
    draw_.link_shader( shader_.name() );
    draw_.add_variable_set( motor::shared( motor::graphics::variable_set_t() ) );
}

void_t orbit::motor_scene::render( motor::graphics::gen4::frontend_mtr_t const fe,
    orbit::scene_mesh_in_t mesh, uint_t const width, uint_t const height ) noexcept
{
    if( !width || !height ) return;
    auto const dims = target_.get_dims();
    if( !configured_ || dims.x() != width || dims.y() != height )
    {
        // Keep the attachment name stable for the ImGui texture binding on resize.
        target_.resize( width, height );
        state_.set_render_states_set( 0, scene_state( width, height ) );
        fe->configure< motor::graphics::framebuffer_object_t >( &target_ );
        fe->configure< motor::graphics::state_object_t >( &state_ );
    }

    auto const count = mesh.vertices.size();
    if( count )
    {
        geometry_.vertex_buffer().resize( count ).update< orbit::scene_vertex_t >(
            [ &mesh ]( orbit::scene_vertex_ptr_t const vertices, size_t const )
        { std::copy( mesh.vertices.begin(), mesh.vertices.end(), vertices ); } );
    }
    if( !configured_ )
    {
        fe->configure< motor::graphics::geometry_object_t >( &geometry_ );
        fe->configure< motor::graphics::shader_object_t >( &shader_ );
        fe->configure< motor::graphics::render_object_t >( &draw_ );
        configured_ = true;
    }
    else if( count )
        fe->update( &geometry_ );

    fe->use( &target_ );
    fe->push( &state_ );
    if( count )
    {
        // The vertex buffer can retain its capacity when the visible mesh shrinks.
        motor::graphics::gen4::backend_t::render_detail_t detail;
        detail.num_elems = count;
        fe->render( &draw_, detail );
    }
    fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
    fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
}

void_t orbit::motor_scene::release( motor::graphics::gen4::frontend_mtr_t const fe ) noexcept
{
    if( !configured_ ) return;
    fe->release< motor::graphics::render_object_t >( &draw_ );
    fe->release< motor::graphics::shader_object_t >( &shader_ );
    fe->release< motor::graphics::geometry_object_t >( &geometry_ );
    fe->release< motor::graphics::state_object_t >( &state_ );
    fe->release< motor::graphics::framebuffer_object_t >( &target_ );
    configured_ = false;
}
