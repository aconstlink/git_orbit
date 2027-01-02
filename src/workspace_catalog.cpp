#include <workspace_catalog.h>
#include <preferences.hpp>

#include <algorithm>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;
constexpr char_cptr_t file_name = "workspaces.tsv";
constexpr std::size_t limit = 1024 * 1024;

bool_t valid( motor::string_in_t field )
{
    return field.find_first_not_of( ' ' ) != field.npos &&
           field.find_first_of( "\r\n\t\0", 0, 4 ) == field.npos;
}

bool_t same_path( orbit::core::path_in_t a, orbit::core::path_in_t b )
{
    if( a == b ) return true;
    std::error_code ec;
    return motor::filesystem::equivalent( a, b, ec );
}
} // namespace

motor::string_t orbit::workspace_text( orbit::core::path_in_t path )
{
    auto const bytes = path.u8string();
    return { bytes.begin(), bytes.end() };
}

orbit::core::path_t orbit::workspace_path( motor::string_in_t text )
{
    try
    {
        auto path =
            orbit::core::path_t( std::u8string( text.begin(), text.end() ) ).lexically_normal();
        if( !path.has_filename() && path != path.root_path() ) path = path.parent_path();
        return path;
    } catch( std::system_error const & )
    {
        return {};
    }
}

orbit::workspace_catalog::workspace_catalog()
    : original_( orbit::preferences::read( file_name, limit ) )
{
    std::string_view input = original_;
    while( !input.empty() )
    {
        auto const end = input.find( '\n' );
        auto const row = input.substr( 0, end );
        input.remove_prefix( end == input.npos ? input.size() : end + 1 );
        auto const first = row.find( '\t' );
        auto const last = row.rfind( '\t' );
        if( first == last || row.find_first_of( "\r\0", 0, 2 ) != row.npos ) continue;
        orbit::named_workspace_t item{
            orbit::workspace_path( motor::string_t( row.substr( 0, first ) ) ),
            orbit::workspace_path( motor::string_t( row.substr( first + 1, last - first - 1 ) ) ),
            motor::string_t( row.substr( last + 1 ) ) };
        // Loading preferences must not access potentially offline checkouts.
        if( item.path.is_absolute() && item.project.is_absolute() && item.path != item.project &&
            valid( item.name ) && !find( item.path ) )
            entries_.push_back( std::move( item ) );
    }
    std::ranges::stable_sort( entries_, {}, &orbit::named_workspace_t::project );
}

orbit::named_workspace_cptr_t orbit::workspace_catalog::find(
    orbit::core::path_in_t path ) const noexcept
{
    auto const it = std::ranges::find( entries_, path, &orbit::named_workspace_t::path );
    return it == entries_.end() ? nullptr : &*it;
}

motor::string_t orbit::workspace_catalog::validate( orbit::named_workspace_in_t item ) const
{
    if( !valid( item.name ) ) return "Enter a workspace name.";
    if( !item.path.is_absolute() || !item.project.is_absolute() ||
        !valid( orbit::workspace_text( item.path ) ) ||
        !valid( orbit::workspace_text( item.project ) ) )
        return "Choose an absolute checkout path.";
    if( same_path( item.path, item.project ) )
        return "Choose a separate checkout for this workspace.";
    for( auto const & other : entries_ )
    {
        if( same_path( item.path, other.path ) || same_path( item.path, other.project ) ||
            same_path( item.project, other.path ) )
            return "This checkout is already listed. Open it from Repositories.";
        if( item.name == other.name && same_path( item.project, other.project ) )
            return "Choose a unique workspace name for this repository.";
    }
    return {};
}

motor::string_t orbit::workspace_catalog::save( motor::vector< orbit::named_workspace_t > next )
{
    motor::sstring_t data;
    for( auto const & item : next )
    {
        auto const row = orbit::workspace_text( item.project ) + "\t" +
                         orbit::workspace_text( item.path ) + "\t" + item.name + "\n";
        if( row.size() > limit - data.size() ) return "Workspace list is full.";
        data.append( row.data(), row.size() );
    }
    if( orbit::preferences::read( file_name, limit ) != original_ )
        return "Another session changed the workspace list. Reopen gitOrbit to reload it.";
    if( !orbit::preferences::write( file_name, data ) )
        return "Could not save your workspace list. The checkouts are unchanged.";
    entries_ = std::move( next );
    original_ = std::move( data );
    return {};
}

motor::string_t orbit::workspace_catalog::add( orbit::named_workspace_in_t item )
{
    if( auto error = validate( item ); !error.empty() ) return error;
    auto next = entries_;
    next.push_back( item );
    std::ranges::stable_sort( next, {}, &orbit::named_workspace_t::project );
    return save( std::move( next ) );
}

motor::string_t orbit::workspace_catalog::forget( orbit::core::path_in_t path )
{
    auto next = entries_;
    if( !std::erase_if(
            next, [ & ]( orbit::named_workspace_in_t entry ) { return entry.path == path; } ) )
        return "Workspace is no longer listed.";
    return save( std::move( next ) );
}
