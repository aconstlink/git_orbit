#pragma once

#include <orbit/core/status.hpp>

#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace orbit::core
{
// One reader per workspace. A new request replaces any queued path and
// invalidates both running and already completed results, even for the same path.
class status_loader
{
  public:

    using reader_t =
        std::function< orbit::core::status_t( orbit::core::path_in_t, std::stop_token const & ) >;

    explicit status_loader( reader_t read = orbit::core::read_status )
        : worker_( [ this, read = std::move( read ) ]( std::stop_token const stop )
    { run( read, stop ); } )
    {
    }

    ~status_loader()
    {
        worker_.request_stop();
        current_.request_stop();
    }

    void_t request( orbit::core::path_in_t path )
    {
        std::lock_guard lock( mutex_ );
        current_.request_stop();
        current_ = std::stop_source{};
        ready_.reset();
        pending_ = path;
        wake_.notify_one();
    }

    std::optional< orbit::core::status_t > take()
    {
        std::lock_guard lock( mutex_ );
        return std::exchange( ready_, std::nullopt );
    }

  private:

    void_t run( reader_t const & read, std::stop_token const & stop )
    {
        std::unique_lock lock( mutex_ );
        while( wake_.wait( lock, stop, [ this ] { return !pending_.empty(); } ) )
        {
            auto const path = std::exchange( pending_, orbit::core::path_t{} );
            auto const token = current_.get_token();
            lock.unlock();

            orbit::core::status_t result;
            try
            {
                result = read( path, token );
            } catch( std::exception const & error )
            {
                result.error = error.what();
            }

            lock.lock();
            if( !token.stop_requested() ) ready_ = std::move( result );
        }
    }

    std::mutex mutex_;
    std::condition_variable_any wake_;
    orbit::core::path_t pending_;
    std::stop_source current_;
    std::optional< orbit::core::status_t > ready_;
    std::jthread worker_;
};
motor_typedef( status_loader );
} // namespace orbit::core
