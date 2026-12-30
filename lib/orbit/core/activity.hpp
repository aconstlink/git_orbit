#pragma once

#include <orbit/core/git.hpp>

#include <memory>
#include <mutex>

namespace orbit::core::detail
{
// Worker threads publish complete lines. Only the UI polls the session buffer.
class transcript
{
  public:

    void_t write( motor::string_in_t line );
    void_t drain( motor::string_ref_t destination );

  private:

    std::mutex mutex_;
    motor::string_t pending_;
};
motor_typedef( transcript );

std::shared_ptr< orbit::core::detail::transcript_t > watch_git();
motor::string_t checkout_label( orbit::core::path_in_t root );
} // namespace orbit::core::detail
