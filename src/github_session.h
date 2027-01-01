#pragma once

#include <orbit/core/github_device.h>

#include <future>
#include <memory>
#include <optional>

namespace orbit
{
using namespace motor::core::types;

// Only the UI thread changes session state or writes a credential. Workers
// receive a snapshot and cannot restore a session after sign-out.
class github_session
{
  public:

    ~github_session();

    void_t restore();
    void_t sign_in( bool_t const remember );
    void_t sign_out();
    void_t cancel();
    void_t refresh();
    std::optional< orbit::core::github_catalog_t > poll();
    std::optional< orbit::core::github_challenge_t > take_challenge();

    bool_t configured() const
    {
        return !client_id_.empty();
    }
    bool_t connected() const
    {
        return bool_t( secret_ );
    }
    bool_t busy() const
    {
        return authorization_.valid() || reading_.valid();
    }
    bool_t stopping() const
    {
        return busy() && cancel_.stop_requested();
    }
    bool_t remembered() const
    {
        return remember_;
    }
    bool_t needs_cleanup() const
    {
        return needs_cleanup_;
    }
    motor::string_in_t warning() const
    {
        return warning_;
    }

  private:

    void_t read_catalog();
    void_t forget();

    motor::string_t client_id_;
    bool_t initialized_ = false;
    bool_t remember_ = false;
    bool_t needs_cleanup_ = false;
    bool_t renewed_ = false;
    motor::string_t warning_;
    std::shared_ptr< orbit::core::github_authorization_t const > secret_;
    std::stop_source cancel_;
    std::future< orbit::core::github_challenge_t > challenge_;
    std::future< orbit::core::github_authorization_t > authorization_;
    std::future< orbit::core::github_catalog_t > reading_;
};
motor_typedef( github_session );
} // namespace orbit
