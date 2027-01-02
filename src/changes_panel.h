#pragma once

#include <head_recovery.h>
#include <panel_reader.hpp>
#include <patch_preview.h>
#include <theme.h>

#include <orbit/core/changes.h>

#include <motor/std/map>

#include <array>
#include <future>
#include <memory>
#include <string_view>

namespace orbit
{
using namespace motor::core::types;

class changes_panel
{
  public:

    void_t select( orbit::core::path_in_t root );
    void_t update( orbit::core::status_rref_t status );
    bool_t loaded() const noexcept
    {
        return bool_t( status_ );
    }
    std::shared_ptr< orbit::core::status_t const > const & status() const noexcept
    {
        return status_;
    }
    bool_t can_skip() const noexcept
    {
        // A failed operation may still need attention even if no files remain.
        return status_ && status_->clean() && ( !failed_ || notice_.empty() );
    }
    bool_t busy() const noexcept
    {
        return pending_.valid();
    }

    orbit::core::repository_t take_worktree();
    void_t draw_options( bool_ref_t pretty );
    // Return true after a write so the workspace can reload status.
    bool_t draw( orbit::theme_in_t theme, bool_ref_t pretty );

  private:

    enum class action
    {
        stage,
        unstage,
        recover,
        commit
    };

    struct selection
    {
        motor::map< motor::string_t, orbit::core::change_kind > marked;
        std::size_t anchor = std::string_view::npos;
    };

    void_t start( action const operation, bool_t const allow_detached = false );
    bool_t finish();
    void_t invalidate_diff();
    void_t read_selection();
    void_t set_checked(
        bool_t const staged, std::size_t const row, bool_t const range, bool_t const checked );
    void_t draw_group( orbit::theme_in_t theme, bool_t const staged );
    void_t draw_title( orbit::theme_in_t theme, float_t const width );
    void_t draw_files( orbit::theme_in_t theme, bool_ref_t pretty );
    void_t draw_rows( orbit::theme_in_t theme );
    void_t draw_editor( orbit::theme_in_t theme );
    void_t draw_diff( orbit::theme_in_t theme, bool_ref_t pretty );

    orbit::core::path_t root_;
    std::shared_ptr< orbit::core::status_t const > status_;
    motor::map< orbit::core::path_t, std::array< char_t, 8192 > > drafts_;

    orbit::head_recovery_t recovery_;
    motor::map< orbit::core::path_t, motor::string_t > last_branch_;
    orbit::core::repository_t open_worktree_;
    action operation_ = action::stage;
    std::future< orbit::core::git_result_t > pending_;
    motor::string_t notice_;
    bool_t failed_ = false;

    struct checkout_selection
    {
        selection staged;
        selection worktree;
        orbit::core::change_kind kind = orbit::core::change_kind::staged;
        motor::string_t path;
    };
    motor::map< orbit::core::path_t, checkout_selection > selections_;
    selection staged_;
    selection worktree_;
    bool_t show_diff_ = true;
    orbit::core::change_kind selected_kind_ = orbit::core::change_kind::staged;
    motor::string_t selected_path_;
    orbit::patch_preview_t preview_;
    orbit::panel_reader< orbit::patch_preview_t > reading_;
};
motor_typedef( changes_panel );
} // namespace orbit
