#include <orbit/core/git.h>

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

namespace
{
using namespace motor::core::types;

struct close_handle
{
    void_t operator()( HANDLE const handle ) const noexcept
    {
        CloseHandle( handle );
    }
};
using unique_handle_t = std::unique_ptr< void_t, close_handle >;

orbit::core::git_result_t windows_error(
    char_cptr_t const operation, DWORD const code = GetLastError() )
{
    return { -1, motor::string_t{},
        motor::string_t( operation ) + " (Windows error " + motor::to_string( code ) + ")." };
}

// Distributed builds must use the user's Git. Only consider absolute PATH
// entries so a checkout cannot supply git.exe through the current directory.
orbit::core::path_t find_git()
{
    auto const size = GetEnvironmentVariableW( L"PATH", nullptr, 0 );
    if( !size ) return {};
    std::wstring paths( size, L'\0' );
    auto const length = GetEnvironmentVariableW( L"PATH", paths.data(), size );
    if( !length || length >= size ) return {};

    std::wstring_view rest( paths.data(), length );
    while( !rest.empty() )
    {
        auto const end = rest.find( L';' );
        auto entry = rest.substr( 0, end );
        if( entry.size() >= 2 && entry.front() == L'"' && entry.back() == L'"' )
            entry = entry.substr( 1, entry.size() - 2 );

        orbit::core::path_t const directory( entry );
        if( directory.is_absolute() )
        {
            auto const candidate = directory / L"git.exe";
            std::error_code ec;
            if( motor::filesystem::is_regular_file( candidate, ec ) ) return candidate;
        }
        if( end == rest.npos ) break;
        rest.remove_prefix( end + 1 );
    }
    return {};
}

// CreateProcessW takes one command line. Escape quotes and the backslashes
// immediately preceding a quote, including the closing quote of each argument.
void_t append_argument( std::wstring & command, motor::string_in_t argument )
{
    auto const text =
        orbit::core::path_t( std::u8string( argument.begin(), argument.end() ) ).native();
    command += L" \"";
    std::size_t slashes = 0;
    for( auto const ch : text )
    {
        if( ch == L'\\' )
        {
            ++slashes;
            continue;
        }

        command.append( ch == L'"' ? 2 * slashes + 1 : slashes, L'\\' );
        command += ch;
        slashes = 0;
    }
    command.append( 2 * slashes, L'\\' );
    command += L'"';
}

// On early exit (including a throwing stream callback), stop Git and any
// helpers in its job. A successful command may leave background helpers alive.
struct child_process
{
    HANDLE process;
    HANDLE job = nullptr;
    bool_t finished = false;

    ~child_process()
    {
        if( finished ) return;
        if( !job || !TerminateJobObject( job, ERROR_CANCELLED ) )
            TerminateProcess( process, ERROR_CANCELLED );
        WaitForSingleObject( process, 2000 );
    }
};

struct output_pipe
{
    unique_handle_t reader;
    unique_handle_t writer;

    bool_t open( SECURITY_ATTRIBUTES & attributes )
    {
        HANDLE input = nullptr;
        HANDLE output = nullptr;
        if( !CreatePipe( &input, &output, &attributes, 0 ) ) return false;

        reader.reset( input );
        writer.reset( output );
        return SetHandleInformation( input, HANDLE_FLAG_INHERIT, 0 ) != FALSE;
    }

    // Drain at most one chunk so stderr and cancellation cannot starve.
    bool_t read(
        orbit::core::git_stream_t const & stream, bool_t const is_error, bool_ref_t progress ) const
    {
        DWORD available = 0;
        if( !PeekNamedPipe( reader.get(), nullptr, 0, nullptr, &available, nullptr ) )
        {
            return GetLastError() == ERROR_BROKEN_PIPE;
        }
        if( available == 0 ) return true;

        std::array< char_t, 32768 > buffer;
        DWORD count = 0;
        auto const size = std::min( available, DWORD( buffer.size() ) );
        if( !ReadFile( reader.get(), buffer.data(), size, &count, nullptr ) ) return false;

        if( stream ) stream( is_error, { buffer.data(), std::size_t( count ) } );
        progress = true;
        return true;
    }
};
} // namespace

orbit::core::git_result_t orbit::core::stream_git( orbit::core::path_in_t working_directory,
    motor::vector< motor::string_t > const & arguments, orbit::core::git_stream_t const & stream,
    std::stop_token const & stop )
{
    if( stop.stop_requested() ) return { -1, {}, "Git command cancelled." };

    if( working_directory.native().find( L'\0' ) != orbit::core::path_t::string_type::npos )
    {
        return { -1, {}, "Invalid Git working directory." };
    }

    static auto const executable = find_git();
    if( executable.empty() )
        return {
            -1, {}, "Cannot find git.exe on PATH. Install Git for Windows and restart gitOrbit." };
    std::wstring command = L"\"" + executable.native() + L"\"";
    for( auto const & argument : arguments )
    {
        if( argument.find( '\0' ) != argument.npos ) return { -1, {}, "Invalid Git argument." };
        append_argument( command, argument );
    }

    SECURITY_ATTRIBUTES security{ sizeof( SECURITY_ATTRIBUTES ), nullptr, TRUE };
    output_pipe out;
    output_pipe err;
    if( !out.open( security ) || !err.open( security ) )
    {
        return windows_error( "Cannot create Git output pipes" );
    }

    auto const input = CreateFileW( L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &security, OPEN_EXISTING, 0, nullptr );
    if( input == INVALID_HANDLE_VALUE ) return windows_error( "Cannot open Git input" );
    unique_handle_t const stdin_handle( input );

    // Assign cancellable jobs before git.exe can launch a helper. Keep ordinary
    // writes on the existing launch path, without a job or a suspended start.
    unique_handle_t const job(
        stop.stop_possible() ? CreateJobObjectW( nullptr, nullptr ) : nullptr );
    DWORD const flags =
        CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT | ( job ? CREATE_SUSPENDED : 0 );

    // Inherit only these three handles, even if other jobs are starting in parallel.
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof( startup );
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = input;
    startup.StartupInfo.hStdOutput = out.writer.get();
    startup.StartupInfo.hStdError = err.writer.get();

    SIZE_T size = 0;
    InitializeProcThreadAttributeList( nullptr, 1, 0, &size );
    motor::vector< byte_t > storage( size );
    startup.lpAttributeList = reinterpret_cast< LPPROC_THREAD_ATTRIBUTE_LIST >( storage.data() );
    if( !InitializeProcThreadAttributeList( startup.lpAttributeList, 1, 0, &size ) )
    {
        return windows_error( "Cannot prepare Git handles" );
    }
    HANDLE handles[] = { input, out.writer.get(), err.writer.get() };
    PROCESS_INFORMATION process{};
    auto const started =
        UpdateProcThreadAttribute( startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            handles, sizeof( handles ), nullptr, nullptr ) &&
        CreateProcessW( executable.c_str(), command.data(), nullptr, nullptr, TRUE, flags, nullptr,
            working_directory.c_str(), &startup.StartupInfo, &process );
    auto const launch_error = GetLastError();
    DeleteProcThreadAttributeList( startup.lpAttributeList );
    if( !started ) return windows_error( "Cannot start Git", launch_error );

    unique_handle_t const child( process.hProcess );
    unique_handle_t const thread( process.hThread );
    child_process running{ child.get() };
    out.writer.reset();
    err.writer.reset();

    if( job )
    {
        // Hosts with restrictive job policies can prevent nested jobs. In that
        // case cancellation still terminates the direct child.
        if( AssignProcessToJobObject( job.get(), child.get() ) ) running.job = job.get();
        if( ResumeThread( thread.get() ) == DWORD( -1 ) )
            return windows_error( "Cannot resume Git" );
    }

    orbit::core::git_result_t result;
    bool_t exited = false;
    for( ;; )
    {
        if( stop.stop_requested() ) return { -1, {}, "Git command cancelled." };

        bool_t progress = false;
        if( !out.read( stream, false, progress ) || !err.read( stream, true, progress ) )
            return windows_error( "Cannot read Git output" );
        if( progress ) continue;
        if( exited ) break;

        auto const wait = WaitForSingleObject( child.get(), 10 );
        if( wait == WAIT_FAILED ) return windows_error( "Cannot wait for Git" );
        exited = wait == WAIT_OBJECT_0;
    }

    running.finished = true;
    DWORD code = 0;
    if( !GetExitCodeProcess( child.get(), &code ) )
        return windows_error( "Cannot read Git exit code" );
    result.exit_code = int_t( code );
    return result;
}
