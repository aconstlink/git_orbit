#pragma once

#include <orbit/core/git.h>

#include <motor/std/map>
#include <memory>
#include <mutex>

namespace orbit::core::detail
{
// Worker threads publish complete lines. Only the UI polls the session buffer.
class transcript
{
  public:

    void_t scope_by_checkout();
    void_t write( orbit::core::path_in_t path, motor::string_in_t line );
    void_t drain( orbit::core::path_in_t path, motor::string_ref_t destination );

  private:

    std::mutex mutex_;
    bool_t scoped_ = false;
    motor::map< orbit::core::path_t, motor::string_t > pending_;
};
motor_typedef( transcript );

std::shared_ptr< orbit::core::detail::transcript_t > watch_git();
motor::string_t checkout_label( orbit::core::path_in_t root );
} // namespace orbit::core::detail
