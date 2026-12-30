#include <orbit/core/repositories.hpp>

#include <motor/memory/global.h>

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const message )
{
    if( !passed ) throw std::runtime_error( message );
}

void_t write_file( orbit::core::path_in_t path, motor::string_in_t contents )
{
    motor::filesystem::create_directories( path.parent_path() );

    std::ofstream out( path, std::ios::binary );
    out << contents;
    out.close();

    check( out.good(), "Cannot write fixture" );
}

void_t test_scan( orbit::core::path_in_t root )
{
    check( !orbit::core::scan_repositories( root / "missing" ).error.empty(), "Missing root" );
    auto const empty = orbit::core::scan_repositories( root );
    check( empty.error.empty() && empty.repositories.empty(), "Empty root" );

    auto const checkout = root / "alpha";
    write_file( checkout / ".git/HEAD", "ref: refs/heads/feature/one\r\n" );
    write_file( checkout / "nested/.git/HEAD", "ref: refs/heads/nested\n" );
    write_file( root / "plain/deeper/.git/HEAD", "ref: refs/heads/ignored\n" );
    write_file( root / "broken/.git", "gitdir: ../missing\n" );
    write_file( root / "invalid/.git/HEAD", "not a branch\n" );

    write_file( root / "beta/.git", "gitdir: ../alpha/.git/worktrees/beta\r\n" );
    write_file( checkout / ".git/worktrees/beta/HEAD", motor::string_t( 40, 'b' ) + "\n" );

    auto const metadata = checkout / ".git/worktrees/work tree";
    auto const utf8 = metadata.u8string();
    write_file( metadata / "HEAD", "ref: refs/heads/gr\xc3\xbcn\n" );
    write_file(
        root / u8"z-\u00fc" / ".git", "gitdir: " + motor::string_t( utf8.begin(), utf8.end() ) );

    auto const result = orbit::core::scan_repositories( root );
    auto const & repos = result.repositories;
    check( result.error.empty() && repos.size() == 3, "Only direct repositories" );
    check( repos[ 0 ].path == checkout && repos[ 0 ].name == "alpha" &&
               repos[ 0 ].branch == "feature/one" && !repos[ 0 ].detached,
        "Named branch" );
    check( repos[ 1 ].name == "beta" && repos[ 1 ].detached && repos[ 1 ].branch == "bbbbbbb",
        "Relative gitdir with detached HEAD" );
    check( repos[ 2 ].name == "z-\xc3\xbc" && repos[ 2 ].branch == "gr\xc3\xbcn",
        "Absolute gitdir with UTF-8 repository and branch names" );

    auto const single = orbit::core::scan_repositories( checkout / "" );
    check( single.error.empty() && single.repositories.size() == 1 &&
               single.repositories.front().path == checkout,
        "Repository root takes precedence" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-test-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        auto const before = motor::memory::global_t::get_sib();
        test_scan( root );
        check(
            motor::memory::global_t::get_sib() == before, "Scan released its Motor allocations" );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
