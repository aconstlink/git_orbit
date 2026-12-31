#pragma once

#include <history_scene.h>
#include <theme.h>

#include <functional>

namespace orbit
{
using namespace motor::core::types;

// The native window owns GPU resources. The panel only requests a new
// texture when the camera, selected commit, graph or viewport changes.
using scene_renderer_t = std::function< ImTextureID( orbit::scene_mesh_in_t, uint_t, uint_t ) >;
using scene_renderer_in_t = orbit::scene_renderer_t const &;

class scene_view
{
  public:

    void_t invalidate( bool_t const reset );
    void_t focus( orbit::core::graph_layout_in_t layout, std::size_t const row );
    std::optional< std::size_t > draw( orbit::theme_in_t theme, orbit::core::history_in_t log,
        orbit::core::graph_layout_in_t layout, std::size_t const selected,
        orbit::scene_renderer_in_t render );

  private:

    orbit::scene_camera_t camera_;
    orbit::history_scene_t scene_;
    std::optional< ImTextureID > texture_;
    bool_t reset_ = true;
    bool_t dirty_ = true;
    bool_t light_ = false;
    ImVec2 size_{};
    uint_t pixels_x_ = 0;
    uint_t pixels_y_ = 0;
    std::size_t selected_ = 0;
};
motor_typedef( scene_view );
} // namespace orbit
