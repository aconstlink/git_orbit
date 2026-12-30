#include <workspace.hpp>

#include <motor/platform/global.h>
#include <motor/tool/imgui/imgui.h>

#include <string_view>

namespace
{
using namespace motor::core::types;

// Launching from inside a checkout should show its siblings as well.
orbit::core::path_t startup_folder()
{
    auto const current = motor::filesystem::current_path();
    std::error_code ec;
    for( auto path = current; path != path.root_path(); path = path.parent_path() )
    {
        if( motor::filesystem::exists( path / ".git", ec ) ) return path.parent_path();
    }
    return current;
}

class application final : public motor::application::app
{
    bool_t const smoke_test_;
    orbit::workspace_t workspace_;
    uint_t frames_ = 0;

  public:

    application( int_t const argc, char_cptr_t const * const argv )
        : smoke_test_( argc == 2 && std::string_view( argv[ 1 ] ) == "--smoke-test" ),
          workspace_(
              argc > 1 && !smoke_test_ ? motor::filesystem::path( argv[ 1 ] ) : startup_folder() )
    {
    }

    void_t on_init() noexcept override
    {
        motor::application::window_info_t info;
        info.window_name = "gitOrbit";
        info.dpi_aware = true;
        info.w = 1080;
        info.h = 680;
        info.x = 80;
        info.y = 60;
        info.gen = motor::application::graphics_generation::gen4_auto;

        send_window_message( create_window( info ),
            []( motor::application::app::window_view & window )
        {
            window.send_message( motor::application::show_message( { true } ) );
            window.send_message( motor::application::cursor_message_t( { true } ) );
            window.send_message( motor::application::vsync_message_t( { true } ) );
        } );
    }

    void_t on_event( motor::application::window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed ) close();
    }

    bool_t on_tool( motor::application::window_id_t const,
        motor::application::app::tool_data_ref_t data ) noexcept override
    {
        workspace_.draw();

        // Submit the application UI directly, without Motor's diagnostics overlay.
        data.imgui->render( data.fe );

        if( smoke_test_ && !workspace_.status_pending() && ++frames_ == 8 ) close();
        return false;
    }
};
} // namespace

int_t main( int_t const argc, char_ptr_t * const argv )
{
    return motor::platform::global_t::create_and_exec< application >( argc, argv );
}
