#pragma once

#include <motor/base/types.hpp>

#include <chrono>
#include <exception>
#include <functional>
#include <future>
#include <optional>
#include <stop_token>
#include <utility>

namespace orbit
{
using namespace motor::core::types;

// Only the UI thread manages the queue. A job owns its input, so Motor may
// move the workspace at startup without invalidating a running read.
template < typename Result >
class panel_reader
{
    using job_t = std::function< Result( std::stop_token const & ) >;

  public:

    panel_reader() = default;
    panel_reader( panel_reader && ) = default;
    ~panel_reader()
    {
        stop_.request_stop();
    }

    void_t cancel()
    {
        stop_.request_stop();
        next_ = {};
    }

    bool_t busy() const noexcept
    {
        return next_ || ( running_.valid() && !stop_.stop_requested() );
    }

    void_t request( job_t job )
    {
        // Replacing a running async future would block on its destructor.
        // Keep only the most recent request until take() can reap that future.
        cancel();
        next_ = std::move( job );
        if( !running_.valid() ) launch();
    }

    std::optional< Result > take()
    {
        if( !running_.valid() ||
            running_.wait_for( std::chrono::seconds( 0 ) ) != std::future_status::ready )
            return std::nullopt;

        try
        {
            auto result = running_.get();
            if( !stop_.stop_requested() ) return result;
        } catch( std::exception const & error )
        {
            if( !stop_.stop_requested() )
            {
                Result result;
                result.error = error.what();
                return result;
            }
        }
        if( next_ ) launch();
        return std::nullopt;
    }

  private:

    void_t launch()
    {
        stop_ = std::stop_source{};
        running_ = std::async( std::launch::async, std::exchange( next_, {} ), stop_.get_token() );
    }

    std::stop_source stop_;
    std::future< Result > running_;
    job_t next_;
};
} // namespace orbit
