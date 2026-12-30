#include <orbit/core/git.hpp>

#include <array>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

namespace
{
using namespace motor::core::types;

struct output_pipe
{
    int_t handles[ 2 ] = { -1, -1 };

    bool_t open()
    {
#ifdef __linux__
        if( ::pipe2( handles, O_CLOEXEC ) != 0 ) return false;
#else
        if( ::pipe( handles ) != 0 ) return false;
#endif
        // Keep the pipes clear of stdin/out/err even if the app started without them.
        for( auto & fd : handles )
        {
            if( fd <= STDERR_FILENO )
            {
                auto const copy = ::fcntl( fd, F_DUPFD_CLOEXEC, STDERR_FILENO + 1 );
                if( copy < 0 ) return false;
                ::close( fd );
                fd = copy;
            }
#ifndef __linux__
            else if( ::fcntl( fd, F_SETFD, FD_CLOEXEC ) < 0 )
                return false;
#endif
        }
        return true;
    }

    void_t close_writer()
    {
        ::close( handles[ 1 ] );
        handles[ 1 ] = -1;
    }

    ~output_pipe()
    {
        for( auto const fd : handles )
            if( fd >= 0 ) ::close( fd );
    }
};

struct child_process
{
    ::pid_t pid;

    ~child_process()
    {
        if( pid <= 0 ) return;

        // On cancellation or read failure, include helpers in Git's process group.
        if( ::kill( -pid, SIGKILL ) < 0 ) ::kill( pid, SIGKILL );
        while( ::waitpid( pid, nullptr, 0 ) < 0 && errno == EINTR )
        {
        }
    }
};
} // namespace

orbit::core::git_result_t orbit::core::stream_git( orbit::core::path_in_t working_directory,
    motor::vector< motor::string_t > const & arguments, orbit::core::git_stream_t const & stream,
    std::stop_token const & stop )
{
    if( stop.stop_requested() ) return { -1, {}, "Git command cancelled." };
    if( working_directory.native().find( '\0' ) != orbit::core::path_t::string_type::npos )
        return { -1, {}, "Invalid Git working directory." };

    char_t executable[] = ORBIT_GIT_EXECUTABLE;
    motor::vector< char_ptr_t > argv{ executable };
    for( auto const & argument : arguments )
    {
        if( argument.find( '\0' ) != argument.npos ) return { -1, {}, "Invalid Git argument." };
        argv.push_back( const_cast< char_ptr_t >( argument.c_str() ) );
    }
    argv.push_back( nullptr );

    output_pipe out;
    output_pipe err;
    output_pipe launch;
    if( !out.open() || !err.open() || !launch.open() )
        return { -1, {}, "Cannot create Git pipes." };

    // No allocations or library locks between fork and exec in the child.
    auto const directory = working_directory.c_str();
    auto const args = argv.data();
    child_process child{ ::fork() };
    if( child.pid < 0 ) return { -1, {}, "Cannot fork Git process." };
    if( child.pid == 0 )
    {
        ::close( STDIN_FILENO );
        if( ::setpgid( 0, 0 ) == 0 && ::open( "/dev/null", O_RDONLY ) == STDIN_FILENO &&
            ::dup2( out.handles[ 1 ], STDOUT_FILENO ) >= 0 &&
            ::dup2( err.handles[ 1 ], STDERR_FILENO ) >= 0 && ::chdir( directory ) == 0 )
        {
            ::execv( executable, args );
        }
        // Successful exec closes this pipe. Distinguish launch failure from Git exit 127.
        while( ::write( launch.handles[ 1 ], "!", 1 ) < 0 && errno == EINTR )
        {
        }
        ::_exit( 127 );
    }

    out.close_writer();
    err.close_writer();
    launch.close_writer();
    ::pollfd streams[] = { { out.handles[ 0 ], POLLIN, 0 }, { err.handles[ 0 ], POLLIN, 0 },
        { launch.handles[ 0 ], POLLIN, 0 } };

    orbit::core::git_result_t result;
    std::array< char_t, 32768 > buffer;
    int_t status = 0;
    for( ;; )
    {
        if( stop.stop_requested() ) return { -1, {}, "Git command cancelled." };

        auto const ready = ::poll( streams, 3, child.pid > 0 ? 20 : 0 );
        if( ready < 0 )
        {
            if( errno == EINTR ) continue;
            return { -1, {}, "Cannot poll Git pipes." };
        }
        if( ready == 0 && child.pid < 0 ) break;

        // Drain one chunk per stream to keep stderr and cancellation responsive.
        for( std::size_t i = 0; i < 3; ++i )
        {
            auto & source = streams[ i ];
            if( !source.revents ) continue;

            auto const count = ::read( source.fd, buffer.data(), buffer.size() );
            if( count < 0 )
            {
                if( errno == EINTR ) continue;
                return { -1, {}, "Cannot read Git output." };
            }
            if( count == 0 )
            {
                source.fd = -1;
                continue;
            }
            if( i == 2 ) return { -1, {}, "Cannot start Git in the selected folder." };
            if( stream ) stream( i == 1, { buffer.data(), std::size_t( count ) } );
        }

        if( child.pid <= 0 ) continue;
        auto const waited = ::waitpid( child.pid, &status, WNOHANG );
        if( waited < 0 && errno == EINTR ) continue;
        if( waited != 0 ) child.pid = -1;
        if( waited < 0 ) return { -1, {}, "Cannot wait for Git." };
    }

    if( WIFEXITED( status ) )
        result.exit_code = WEXITSTATUS( status );
    else if( WIFSIGNALED( status ) )
        result.exit_code = 128 + WTERMSIG( status );
    return result;
}
