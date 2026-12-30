#include <orbit/core/terminal.hpp>
#include <orbit/core/activity.hpp>
#include <orbit/core/console.hpp>

#include <chrono>
#include <exception>
#include <future>
#include <utility>

namespace
{
using namespace motor::core::types;

// Pipe reads can split a UTF-8 character or a credential across chunks.
// Scrub complete lines before making any portion visible in the transcript.
struct line_reader
{
    orbit::core::detail::transcript_ref_t transcript;
    motor::string_t prefix;
    motor::string_t pending;
    bool_t oversized = false;

    void_t flush()
    {
        if( oversized )
            transcript.write( prefix + "[long line omitted]" );
        else if( !pending.empty() )
            transcript.write( prefix + orbit::core::safe_console_text( pending ) );
        pending.clear();
        oversized = false;
    }

    void_t append( std::string_view const chunk )
    {
        for( auto const ch : chunk )
        {
            if( ch == '\r' || ch == '\n' || ch == '\0' )
                flush();
            else if( pending.size() < 16384 )
                pending += ch;
            else
                oversized = true;
        }
    }
};
} // namespace

struct orbit::core::terminal::state
{
    std::shared_ptr< orbit::core::detail::transcript_t > log = orbit::core::detail::watch_git();
    motor::string_t text;
    motor::vector< motor::string_t > history;
    orbit::core::path_t root;
    std::stop_source stop;
    std::future< void_t > job;
};

orbit::core::terminal::terminal() : state_( std::make_unique< state >() ) {}

orbit::core::terminal::~terminal()
{
    // Let an intentional write finish on shutdown. Only Cancel interrupts Git.
    if( busy() ) state_->job.wait();
}

void_t orbit::core::terminal::submit(
    orbit::core::repository_in_t repo, std::string_view const line )
{
    if( busy() || repo.path.empty() ) return;
    auto command = orbit::core::parse_console_command( line );
    auto const tag = orbit::core::detail::checkout_label( repo.path );
    auto & session = *state_;
    if( !command.error.empty() )
    {
        session.log->write( tag + "! " + command.error );
        return;
    }

    auto const input = orbit::core::safe_console_text( line );
    if( session.history.empty() || session.history.back() != input )
    {
        if( session.history.size() >= 100 ) session.history.erase( session.history.begin() );
        session.history.push_back( input );
    }
    session.log->write( tag + "$ " + input );
    session.root = repo.path;
    session.stop = std::stop_source{};
    session.job = std::async( std::launch::async,
        [ root = session.root, log = session.log, stop = session.stop.get_token(), tag,
            args = std::move( command.arguments ) ]() mutable
    {
        args.insert( args.begin(), { "--git-dir=.git", "--work-tree=.", "--no-pager" } );
        line_reader output{ *log, tag + "  ", {} };
        line_reader error{ *log, tag + "! ", {} };
        auto const result = orbit::core::stream_git( root, args,
            [ & ]( bool_t const is_error, std::string_view const chunk )
        { ( is_error ? error : output ).append( chunk ); }, stop );
        output.flush();
        error.flush();
        if( !result.error.empty() )
            log->write( tag + "! " + orbit::core::safe_console_text( result.error ) );
        log->write( tag + "[exit " + motor::to_string( result.exit_code ) + "]" );
    } );
}

bool_t orbit::core::terminal::busy() const
{
    return state_->job.valid();
}

void_t orbit::core::terminal::cancel()
{
    if( busy() ) state_->stop.request_stop();
}

orbit::core::path_t orbit::core::terminal::poll()
{
    auto & session = *state_;
    orbit::core::path_t completed;
    if( busy() && session.job.wait_for( std::chrono::seconds( 0 ) ) == std::future_status::ready )
    {
        try
        {
            session.job.get();
        } catch( std::exception const & )
        {
            session.log->write(
                orbit::core::detail::checkout_label( session.root ) + "! Git command failed." );
        }
        completed = std::exchange( session.root, {} );
    }
    session.log->drain( session.text );
    return completed;
}

motor::string_in_t orbit::core::terminal::text() const
{
    return state_->text;
}

motor::vector< motor::string_t > const & orbit::core::terminal::history() const
{
    return state_->history;
}

void_t orbit::core::terminal::clear()
{
    state_->log->drain( state_->text );
    state_->text.clear();
}
