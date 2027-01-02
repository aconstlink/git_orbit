#include <orbit/core/terminal.h>
#include <orbit/core/activity.h>
#include <orbit/core/console.h>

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
    orbit::core::path_in_t path;
    motor::string_t prefix;
    motor::string_t pending;
    bool_t oversized = false;

    void_t flush()
    {
        if( oversized )
            transcript.write( path, prefix + "[long line omitted]" );
        else if( !pending.empty() )
            transcript.write( path, prefix + orbit::core::safe_console_text( pending ) );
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
    struct buffer
    {
        motor::string_t text;
        motor::vector< motor::string_t > history;
    };
    motor::map< orbit::core::path_t, buffer > buffers;
    orbit::core::path_t selected;
    bool_t scoped = false;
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

void_t orbit::core::terminal::select( orbit::core::path_in_t path )
{
    state_->scoped = true;
    state_->log->scope_by_checkout();
    state_->selected = path;
}

void_t orbit::core::terminal::submit(
    orbit::core::repository_in_t repo, std::string_view const line )
{
    if( busy() || repo.path.empty() ) return;
    if( state_->scoped && state_->selected != repo.path ) return;
    auto command = orbit::core::parse_console_command( line );
    auto const tag = orbit::core::detail::checkout_label( repo.path );
    auto & session = *state_;
    if( !command.error.empty() )
    {
        session.log->write( repo.path, tag + "! " + command.error );
        return;
    }

    auto & commands = session.buffers[ session.selected ].history;
    auto const input = orbit::core::safe_console_text( line );
    if( commands.empty() || commands.back() != input )
    {
        if( commands.size() >= 100 ) commands.erase( commands.begin() );
        commands.push_back( input );
    }
    session.log->write( repo.path, tag + "$ " + input );
    session.root = repo.path;
    session.stop = std::stop_source{};
    session.job = std::async( std::launch::async,
        [ root = session.root, log = session.log, stop = session.stop.get_token(), tag,
            args = std::move( command.arguments ) ]() mutable
    {
        args.insert( args.begin(), { "--git-dir=.git", "--work-tree=.", "--no-pager" } );
        line_reader output{ *log, root, tag + "  ", {} };
        line_reader error{ *log, root, tag + "! ", {} };
        auto const result = orbit::core::stream_git( root, args,
            [ & ]( bool_t const is_error, std::string_view const chunk )
        { ( is_error ? error : output ).append( chunk ); }, stop );
        output.flush();
        error.flush();
        if( !result.error.empty() )
            log->write( root, tag + "! " + orbit::core::safe_console_text( result.error ) );
        log->write( root, tag + "[exit " + motor::to_string( result.exit_code ) + "]" );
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
            session.log->write( session.root,
                orbit::core::detail::checkout_label( session.root ) + "! Git command failed." );
        }
        completed = std::exchange( session.root, {} );
    }
    session.log->drain( session.selected, session.buffers[ session.selected ].text );
    return completed;
}

motor::string_in_t orbit::core::terminal::text() const
{
    return state_->buffers[ state_->selected ].text;
}

motor::vector< motor::string_t > const & orbit::core::terminal::history() const
{
    return state_->buffers[ state_->selected ].history;
}

void_t orbit::core::terminal::clear()
{
    auto & text = state_->buffers[ state_->selected ].text;
    state_->log->drain( state_->selected, text );
    text.clear();
}
