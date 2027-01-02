#include <orbit/core/activity.h>
#include <orbit/core/console.h>

#include <utility>

namespace
{
using namespace motor::core::types;

// The desktop workspace owns one transcript. The runner must remain usable
// by headless clients and workers finishing after the window has closed.
std::mutex observer_mutex;
std::weak_ptr< orbit::core::detail::transcript_t > observer;

std::shared_ptr< orbit::core::detail::transcript_t > current_observer()
{
    std::lock_guard lock( observer_mutex );
    return observer.lock();
}

void_t trim( motor::string_ref_t text )
{
    constexpr std::size_t limit = 256 * 1024;
    if( text.size() <= limit ) return;
    auto const first = text.find( '\n', text.size() - limit * 3 / 4 );
    if( first != text.npos ) text.erase( 0, first + 1 );
}

motor::string_t display_command( motor::vector< motor::string_t > const & arguments )
{
    motor::string_t command = "git";
    bool_t config_value = false;
    bool_t committing = false;
    bool_t message = false;
    for( auto const & arg : arguments )
    {
        if( message )
        {
            command += " [message]";
            message = false;
            continue;
        }
        // Keep the user-facing operation visible. Checkout, config and transport
        // options used by the runner are implementation details.
        if( command == "git" )
        {
            if( config_value )
            {
                config_value = false;
                continue;
            }
            if( arg == "-c" )
            {
                config_value = true;
                continue;
            }
            if( arg == "--git-dir=.git" || arg == "--work-tree=." || arg == "--no-optional-locks" ||
                arg == "--literal-pathspecs" )
                continue;
            committing = arg == "commit";
        }
        message = committing && arg == "-m";

        command += ' ';
        bool_t const quote = arg.find_first_of( " \t\r\n\"" ) != arg.npos;
        if( quote ) command += '"';
        for( auto const ch : arg )
        {
            if( ch == '\n' )
                command += "\\n";
            else if( ch == '\r' )
                command += "\\r";
            else if( ch == '"' )
                command += "\\\"";
            else
                command += ch;
        }
        if( quote ) command += '"';
    }
    return orbit::core::safe_console_text( command );
}
} // namespace

std::shared_ptr< orbit::core::detail::transcript_t > orbit::core::detail::watch_git()
{
    auto stream = std::make_shared< orbit::core::detail::transcript_t >();
    std::lock_guard lock( observer_mutex );
    observer = stream;
    return stream;
}

motor::string_t orbit::core::detail::checkout_label( orbit::core::path_in_t root )
{
    auto const name = root.filename().u8string();
    motor::string_t result( name.begin(), name.end() );
    for( auto & c : result )
        if( c == '\r' || c == '\n' ) c = ' ';
    return "[" + orbit::core::safe_console_text( result ) + "] ";
}

void_t orbit::core::detail::transcript::scope_by_checkout()
{
    std::lock_guard lock( mutex_ );
    scoped_ = true;
}

void_t orbit::core::detail::transcript::write(
    orbit::core::path_in_t path, motor::string_in_t line )
{
    std::lock_guard lock( mutex_ );
    auto & pending = pending_[ scoped_ ? path : orbit::core::path_t{} ];
    if( line.size() > 65536 )
        pending += "[long line omitted]";
    else
        pending += line;
    pending += '\n';
    trim( pending );
}

void_t orbit::core::detail::transcript::drain(
    orbit::core::path_in_t path, motor::string_ref_t destination )
{
    std::lock_guard lock( mutex_ );
    auto const it = pending_.find( path );
    if( it == pending_.end() ) return;
    destination += it->second;
    pending_.erase( it );
    trim( destination );
}

orbit::core::git_result_t orbit::core::run_git( orbit::core::path_in_t working_directory,
    motor::vector< motor::string_t > const & arguments, std::stop_token const & stop,
    std::size_t const output_limit )
{
    auto const log = current_observer();
    orbit::core::git_result_t result;
    auto const status = orbit::core::stream_git( working_directory, arguments,
        [ & ]( bool_t const error, std::string_view const chunk )
    {
        if( error )
        {
            result.error.append( chunk );
            return;
        }
        auto const room = output_limit - result.output.size();
        if( chunk.size() > room ) result.truncated = true;
        result.output.append( chunk.substr( 0, room ) );
    }, stop );

    if( log )
    {
        // Never mirror raw UI output: even a successful Git operation can print
        // a credential-bearing URL, file contents or binary porcelain records.
        auto const outcome = stop.stop_requested() ? motor::string_t( "cancelled" )
                                                   : "exit " + motor::to_string( status.exit_code );
        log->write( working_directory, orbit::core::detail::checkout_label( working_directory ) +
                                           "UI  " + display_command( arguments ) + "  [" + outcome +
                                           "]" );
    }
    if( status.exit_code < 0 ) return status;
    result.exit_code = status.exit_code;
    return result;
}
