#include <github_credentials.h>

#if defined( _WIN32 )
#include <windows.h>
#include <wincred.h>

#include <array>
#include <cstring>
#include <memory>

namespace
{
using namespace motor::core::types;

std::wstring target_name( std::string_view const client_id )
{
    constexpr std::string_view allowed =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.";
    if( client_id.empty() || client_id.size() > 256 ||
        client_id.find_first_not_of( allowed ) != client_id.npos )
        return {};

    std::wstring name = L"gitOrbit:github.com:";
    name.append( client_id.begin(), client_id.end() );
    return name;
}

orbit::github_credentials::result credential_error()
{
    return GetLastError() == ERROR_NOT_FOUND ? orbit::github_credentials::result::missing
                                             : orbit::github_credentials::result::unavailable;
}

struct free_credential
{
    void_t operator()( PCREDENTIALW const entry ) const noexcept
    {
        if( entry->CredentialBlob )
            SecureZeroMemory( entry->CredentialBlob, entry->CredentialBlobSize );
        CredFree( entry );
    }
};
} // namespace

orbit::github_credentials::result orbit::github_credentials::read(
    std::string_view const client_id, motor::string_out_t token, motor::string_out_t refresh_token )
{
    SecureZeroMemory( token.data(), token.size() );
    SecureZeroMemory( refresh_token.data(), refresh_token.size() );
    token.clear();
    refresh_token.clear();
    auto const target = target_name( client_id );
    if( target.empty() ) return orbit::github_credentials::result::unavailable;

    PCREDENTIALW entry = nullptr;
    if( !CredReadW( target.c_str(), CRED_TYPE_GENERIC, 0, &entry ) ) return credential_error();
    std::unique_ptr< CREDENTIALW, free_credential > const credential( entry );
    if( !credential->CredentialBlob ) return orbit::github_credentials::result::unavailable;

    std::string_view const blob( reinterpret_cast< char_cptr_t >( credential->CredentialBlob ),
        credential->CredentialBlobSize );
    auto const separator = blob.find( '\0' );
    if( separator == blob.npos || separator == 0 || blob.find( '\0', separator + 1 ) != blob.npos )
        return orbit::github_credentials::result::unavailable;

    token.assign( blob.substr( 0, separator ) );
    refresh_token.assign( blob.substr( separator + 1 ) );
    return orbit::github_credentials::result::success;
}

orbit::github_credentials::result orbit::github_credentials::save( std::string_view const client_id,
    std::string_view const token, std::string_view const refresh_token )
{
    auto target = target_name( client_id );
    std::array< BYTE, CRED_MAX_CREDENTIAL_BLOB_SIZE > bytes{};
    if( target.empty() || token.empty() || token.size() >= bytes.size() ||
        refresh_token.size() >= bytes.size() - token.size() || token.find( '\0' ) != token.npos ||
        refresh_token.find( '\0' ) != refresh_token.npos )
        return orbit::github_credentials::result::unavailable;

    // Store both values in a single write so a rotated token pair cannot be split.
    std::memcpy( bytes.data(), token.data(), token.size() );
    if( !refresh_token.empty() )
        std::memcpy( bytes.data() + token.size() + 1, refresh_token.data(), refresh_token.size() );

    CREDENTIALW entry{};
    entry.Type = CRED_TYPE_GENERIC;
    entry.TargetName = target.data();
    entry.Persist = CRED_PERSIST_LOCAL_MACHINE;
    entry.CredentialBlob = bytes.data();
    entry.CredentialBlobSize = DWORD( token.size() + 1 + refresh_token.size() );
    auto const saved = CredWriteW( &entry, 0 );
    SecureZeroMemory( bytes.data(), bytes.size() );
    return saved ? orbit::github_credentials::result::success
                 : orbit::github_credentials::result::unavailable;
}

orbit::github_credentials::result orbit::github_credentials::erase(
    std::string_view const client_id )
{
    auto const target = target_name( client_id );
    if( target.empty() ) return orbit::github_credentials::result::unavailable;

    if( !CredDeleteW( target.c_str(), CRED_TYPE_GENERIC, 0 ) ) return credential_error();
    return orbit::github_credentials::result::success;
}
#else
orbit::github_credentials::result orbit::github_credentials::read(
    std::string_view, motor::string_out_t token, motor::string_out_t refresh_token )
{
    token.clear();
    refresh_token.clear();
    return orbit::github_credentials::result::unavailable;
}

orbit::github_credentials::result orbit::github_credentials::save(
    std::string_view, std::string_view, std::string_view )
{
    return orbit::github_credentials::result::unavailable;
}

orbit::github_credentials::result orbit::github_credentials::erase( std::string_view )
{
    return orbit::github_credentials::result::unavailable;
}
#endif
