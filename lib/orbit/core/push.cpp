#include <orbit/core/push.hpp>

#include <algorithm>
#include <charconv>
#include <functional>
#include <initializer_list>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

struct checkout
{
    orbit::core::path_in_t root;
    std::stop_token const & stop;

    orbit::core::git_result_t run( std::initializer_list< motor::string_t > const args ) const
    {
        motor::vector< motor::string_t > command{
            "--git-dir=.git", "--work-tree=.", "--no-optional-locks" };
        command.insert( command.end(), args.begin(), args.end() );
        return orbit::core::run_git( root, command, stop );
    }
};

void_t trim_line( motor::string_ref_t value )
{
    while( value.ends_with( '\n' ) || value.ends_with( '\r' ) ) value.pop_back();
}

std::string_view consume( std::string_view & data, char_t const delimiter )
{
    auto const end = data.find( delimiter );
    auto const field = data.substr( 0, end );
    data.remove_prefix( end == data.npos ? data.size() : end + 1 );
    return field;
}

bool_t valid_remote( std::string_view const name )
{
    return !name.empty() && name.front() != '-' && name != "." &&
           name.find_first_of( ":@\\ \t\r\n" ) == name.npos && name.find( "//" ) == name.npos;
}

// Read only local configuration. In particular, never put a remote URL or
// raw Git diagnostic into a result that can reach the UI.
motor::string_t inspect_target( checkout const & repo, orbit::core::push_preview_ref_t preview,
    motor::string_in_t requested_remote, motor::string_in_t requested_destination )
{
    constexpr std::string_view prefix = "refs/heads/";
    auto head = repo.run( { "symbolic-ref", "--quiet", "HEAD" } );
    if( head.exit_code == 1 )
    {
        preview.detached = true;
        return "HEAD is detached. Check out a local branch to push.";
    }
    trim_line( head.output );
    if( head.exit_code != 0 || !head.output.starts_with( prefix ) )
        return "Cannot read the local branch. Check that the checkout is available.";

    preview.branch = head.output.substr( prefix.size() );
    auto const refs = repo.run( { "for-each-ref",
        "--format=%(refname)%00%(objectname)%00%(upstream:remotename)"
        "%00%(upstream:remoteref)%00%(upstream)",
        head.output } );
    if( refs.exit_code != 0 ) return "Cannot read the branch configuration.";

    motor::string_t tracking;
    std::string_view rows = refs.output;
    while( !rows.empty() )
    {
        auto row = consume( rows, '\n' );
        if( consume( row, '\0' ) != head.output ) continue;

        preview.head = consume( row, '\0' );
        auto const remote = consume( row, '\0' );
        auto const merge = consume( row, '\0' );
        if( !remote.empty() || !merge.empty() || !row.empty() )
        {
            if( !valid_remote( remote ) || !merge.starts_with( prefix ) || row.empty() )
                return "This upstream does not track a configured remote branch.";
            preview.has_upstream = true;
            preview.remote = remote;
            preview.destination = merge.substr( prefix.size() );
            tracking = row;
        }
        break;
    }
    if( preview.head.empty() ) return "Create the first commit before pushing.";

    auto const remotes = repo.run( { "remote" } );
    if( remotes.exit_code != 0 ) return "Cannot list the configured remotes.";

    rows = remotes.output;
    while( !rows.empty() )
    {
        auto const name = consume( rows, '\n' );
        if( valid_remote( name ) ) preview.remotes.emplace_back( name );
    }
    if( preview.remotes.empty() ) return "Add a Git remote to this checkout before pushing.";

    auto const configured = [ & ]( motor::string_in_t name )
    {
        return std::ranges::find( preview.remotes, name ) != preview.remotes.end();
    };
    if( !preview.has_upstream )
    {
        preview.remote = configured( "origin" ) ? "origin" : preview.remotes.front();
        if( !requested_remote.empty() )
        {
            if( !configured( requested_remote ) ) return "Choose a configured remote.";
            preview.remote = requested_remote;
        }
        preview.destination =
            requested_destination.empty() ? preview.branch : requested_destination;
        tracking = "refs/remotes/" + preview.remote + "/" + preview.destination;
    }

    if( !configured( preview.remote ) ) return "The upstream remote is no longer configured.";
    if( preview.destination.empty() || preview.destination.front() == '-' ||
        preview.destination == "HEAD" || preview.destination.starts_with( "refs/" ) ||
        repo.run( { "check-ref-format", "refs/heads/" + preview.destination } ).exit_code != 0 )
    {
        return "Enter a valid branch name such as main or feature/login.";
    }

    auto mirror =
        repo.run( { "config", "--bool", "--get", "remote." + preview.remote + ".mirror" } );
    trim_line( mirror.output );
    if( mirror.exit_code != 1 && ( mirror.exit_code != 0 || mirror.output != "false" ) )
        return "Choose a non-mirror remote to push a single branch.";

    auto urls = repo.run( { "remote", "get-url", "--push", "--all", preview.remote } );
    trim_line( urls.output );
    if( urls.exit_code != 0 || urls.output.empty() ||
        urls.output.find_first_of( "\r\n" ) != urls.output.npos )
        return "Choose a remote with a single configured push URL.";
    preview.endpoint_id = std::hash< std::string_view >{}( urls.output );

    auto upstream = repo.run(
        { "rev-parse", "--verify", "--quiet", "--end-of-options", tracking + "^{commit}" } );
    if( upstream.exit_code == 0 )
    {
        trim_line( upstream.output );
        preview.tracking_head = std::move( upstream.output );
        preview.known_destination = true;
    }
    else if( upstream.exit_code != 1 )
    {
        return "Cannot read the local remote-tracking branch.";
    }
    return {};
}

template < typename T >
bool_t read_count( std::string_view const text, T & count )
{
    auto const end = text.data() + text.size();
    auto const parsed = std::from_chars( text.data(), end, count );
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

motor::string_t read_history(
    checkout const & repo, orbit::core::push_preview_ref_t preview, std::size_t const offset )
{
    auto const range =
        preview.known_destination ? preview.tracking_head + "..." + preview.head : preview.head;
    auto counts = repo.run( { "rev-list", "--left-right", "--count", range, "--" } );
    trim_line( counts.output );
    std::string_view numbers = counts.output;
    if( counts.exit_code != 0 || !read_count( consume( numbers, '\t' ), preview.behind ) ||
        !read_count( numbers, preview.outgoing_count ) )
    {
        return "Cannot compare local history with the destination. Check the local refs.";
    }
    if( preview.outgoing_count == 0 ) return {};

    preview.offset = offset < preview.outgoing_count ? offset : 0;
    auto const outgoing =
        preview.known_destination ? preview.tracking_head + ".." + preview.head : preview.head;
    auto const log = repo.run( { "log", "--encoding=UTF-8", "--no-show-signature", "--no-notes",
        "--no-color", "-z", "--format=%H%x00%s", "--skip=" + motor::to_string( preview.offset ),
        "--max-count=" + motor::to_string( orbit::core::push_page_size ), outgoing, "--" } );
    if( log.exit_code != 0 ) return "Cannot read the outgoing commits.";

    std::string_view records = log.output;
    while( !records.empty() )
    {
        auto const id = consume( records, '\0' );
        auto const subject = consume( records, '\0' );
        if( id.empty() ) return "Cannot read an outgoing commit ID.";
        auto & commit = preview.outgoing.emplace_back();
        commit.id = id;
        // A merge subject may contain a remote URL with embedded credentials.
        if( subject.find( "://" ) != subject.npos && subject.find( '@' ) != subject.npos )
            commit.subject = "(subject contains a private URL)";
        else
            commit.subject = subject;
    }
    if( preview.outgoing.empty() ) return "Cannot read the outgoing commits.";
    return {};
}

orbit::core::git_result_t failure( motor::string_in_t explanation )
{
    return { -1, {}, explanation };
}

motor::string_t push_error( orbit::core::git_result_in_t result )
{
    auto const contains = [ & ]( std::string_view const text )
    {
        return result.output.find( text ) != result.output.npos ||
               result.error.find( text ) != result.error.npos;
    };
    if( contains( "non-fast-forward" ) || contains( "fetch first" ) )
        return "Push rejected. Fetch and integrate the remote changes, then review again.";
    if( contains( "remote rejected" ) || contains( "hook declined" ) )
        return "Push rejected by the remote. Check branch protection, permissions and remote "
               "hooks.";
    if( contains( "!\t" ) || contains( "rejected" ) )
        return "Push rejected. Check permissions and fetch the latest remote changes before "
               "retrying.";
    if( contains( "Authentication" ) || contains( "Permission denied" ) ||
        contains( "could not read Username" ) || contains( "403" ) || contains( "401" ) )
        return "Git could not authenticate. Check your credential helper, SSH key and write "
               "access.";
    if( contains( "Could not resolve" ) || contains( "unable to access" ) ||
        contains( "does not appear to be a git repository" ) )
        return "Git could not reach the repository. Check the connection and remote configuration.";
    return "Git could not push. Check the remote, write access and pre-push hooks, then refresh.";
}
} // namespace

orbit::core::push_preview_t orbit::core::read_push( orbit::core::path_in_t root,
    motor::string_in_t remote, motor::string_in_t destination, std::stop_token const & stop,
    std::size_t const offset )
{
    checkout const repo{ root, stop };
    orbit::core::push_preview_t preview;
    preview.error = inspect_target( repo, preview, remote, destination );
    if( preview.error.empty() ) preview.error = read_history( repo, preview, offset );
    return preview;
}

bool_t orbit::core::can_push( orbit::core::push_preview_in_t preview, bool_t const set_upstream )
{
    if( !preview.error.empty() || preview.detached || preview.head.empty() ||
        preview.remote.empty() || preview.destination.empty() || preview.behind != 0 )
    {
        return false;
    }

    if( preview.has_upstream ) return !preview.outgoing.empty();
    // Git can also establish tracking when both branches already point at the same commit.
    return set_upstream && ( !preview.outgoing.empty() || preview.tracking_head == preview.head );
}

orbit::core::git_result_t orbit::core::push_branch( orbit::core::path_in_t root,
    orbit::core::push_preview_in_t reviewed, bool_t const set_upstream,
    std::atomic< orbit::core::push_phase > * const phase )
{
    if( !orbit::core::can_push( reviewed, set_upstream ) )
        return failure( "Review the outgoing commits and confirm the upstream first." );

    if( phase ) phase->store( orbit::core::push_phase::verifying );
    orbit::core::push_preview_t current;
    std::stop_token const stop;
    auto const error =
        inspect_target( { root, stop }, current, reviewed.remote, reviewed.destination );
    if( !error.empty() ) return failure( error );

    if( current.branch != reviewed.branch || current.head != reviewed.head ||
        current.remote != reviewed.remote || current.destination != reviewed.destination ||
        current.has_upstream != reviewed.has_upstream ||
        current.tracking_head != reviewed.tracking_head ||
        current.endpoint_id != reviewed.endpoint_id )
    {
        return failure(
            "The branch, commits or destination changed. Review the refreshed preview." );
    }

    // An explicit refspec overrides push.default and configured push refspecs.
    // Git needs a named local branch for --set-upstream on the first push.
    motor::vector< motor::string_t > args{ "--git-dir=.git", "--work-tree=.", "push", "--porcelain",
        "--no-force", "--no-follow-tags", "--recurse-submodules=no" };
    if( !current.has_upstream ) args.emplace_back( "--set-upstream" );
    args.emplace_back( "--" );
    args.push_back( current.remote );
    auto const source = current.has_upstream ? current.head : "refs/heads/" + current.branch;
    args.push_back( source + ":refs/heads/" + current.destination );

    if( phase ) phase->store( orbit::core::push_phase::publishing );
    auto const result = orbit::core::run_git( root, args );
    if( result.exit_code != 0 ) return { result.exit_code, {}, push_error( result ) };

    return { 0, {}, {} };
}
