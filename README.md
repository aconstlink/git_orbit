# gitOrbit

I am trying to make a nice git client using ChatGPT and my game engine motor in C++20.

gitOrbit starts in **Local**. Enter the folder that holds your
repositories and press **Scan** or Enter. Filter by name and select an entry to
see its current branch or detached HEAD and copy its path. Passing a single
repository folder shows that repository alone.

## Browse GitHub repositories

1. Select **GitHub** and sign in with a personal access token. The sign-in
   screen links to [GitHub's token settings](https://github.com/settings/personal-access-tokens/new).
   For a fine-grained token, choose the owner and repositories you need.
   [Read access to repository metadata](https://docs.github.com/en/rest/repos/repos#list-repositories-for-the-authenticated-user)
   is sufficient for the list. The token determines which repositories appear.
2. Check the connected account and filter by owner, name or `owner/name`.
   Select a repository to see its visibility and open or copy its GitHub link.
   **Refresh GitHub** reloads all pages. **Scan** rescans the local folder.
3. **Local** in the list counts matching checkouts. Use **Open checkout**
   next to the path you want. Matching looks at GitHub SSH and HTTPS remotes
   in the scanned folder. Listing repositories never clones them.

The token stays in memory for the session. **Sign out** clears the account
and list. Local browsing remains available offline, even during a request.
Push uses Git's own credential handling independently of this sign-in.

## Review and commit changes

The **Changes** panel reads the selected checkout in the background. Use
**Refresh** after editing files or staging in another client. **Scan** also
rediscovers repositories. Hover over a long path to see its full name.

Select a file row to see its colorized diff. Drag the divider to resize the
preview or turn off **Show diff** for a wider file list. Narrow windows put
the diff below the list. **Copy diff** copies the selected patch.

1. Choose the section you want to inspect. **Staged** compares HEAD with
   the index. **Working tree** contains **Unstaged** changes relative to the
   index and **Untracked** files compared with an empty file. A partially
   staged file appears in both sections with separate diffs and checkboxes.
2. Use **Stage** to add the current file contents or deletion to the index.
   **Unstage** removes that file's changes from the index and keeps your
   working copy intact. Both actions apply to the whole file.
   Click a file and Shift-click another to check both endpoints and all
   eligible rows between them in the same section. This works in either
   direction, including across unstaged and untracked files. Toggle single
   rows with Ctrl-click or a checkbox. A plain click updates the diff and
   sets a new starting point without clearing checks.
   **Select all** applies to its section. **Clear selection** clears both.
   **Unstage selected** acts on checked staged files and **Stage selected**
   acts on checked working tree files. Each uses one Git command and leaves
   unrelated changes intact. Unstaging a rename includes its original path.
   For a staged file replaced by a directory, select all affected paths together.
3. Review **Staged**, including anything staged in other clients. Enter a
   message and select **Commit** to commit the entire index locally. The
   button requires staged changes, a nonblank message and no unresolved
   conflicts. gitOrbit checks the branch, HEAD and staged content again
   before committing. If they changed, review the updated list and retry.

Git errors appear in the panel. Each checkout keeps its own message draft
for the current session, including after a failed commit. A successful commit
clears that draft. The panel refreshes automatically after staging, unstaging
and committing. Publishing commits is a separate action.

## Git console

Select **Console** at the bottom of the window, or press **Ctrl+L** to open
it and focus the prompt. Drag its top edge to resize it. The collapsed console
shows the most recent line. The session transcript records Git operations
from the UI with the checkout name and exit code. UI entries summarize the
command and omit raw payloads, transport details and commit message text.

With a local repository selected, enter a Git command and press Enter or
**Run**. For example, try `git status`, `git log -5 --oneline` or
`git add -- "path with spaces.txt"`. Git receives arguments directly.
The `git` prefix is optional. Shell pipelines and command chaining are
unavailable. Commands run in the checkout shown in the prompt when submitted.
Switching repositories does not redirect an active command.

Use the Up and Down keys for session history. Output and errors appear as
complete lines. Select text to copy it, use **Copy all** for the transcript,
or **Clear** to clear the display. **Follow** keeps the newest output visible.
**Cancel** interrupts a running console command. Git writes take effect when
executed and cancellation cannot undo them.

The console keeps up to 100 input history entries and a bounded transcript
in memory. It filters common credential patterns, but arbitrary file and
commit contents can still contain secrets. Use Git's configured credential
helper and review console output before sharing it.

## Preview and push a branch

1. Open **Push preview** beside **Refresh**. Check the local branch, its tip,
   the remote name and destination branch. The list compares local commits
   with the last known remote-tracking ref. Use **Previous** and **Next** to
   review more than 100 commits.
2. On a branch without an upstream, choose a configured remote and enter a
   destination branch. Press **Preview** or Enter after editing the name.
   Check **Set upstream on first push** to record this destination in Git.
3. Choose **Push...** and review the destination again. **Confirm push**
   starts the background operation. **Cancel** returns to the preview.

The preview and **Refresh** read local refs. They do not fetch. For a
destination with no local tracking ref, the list includes all commits reachable
from the local tip. The server may already have some of them.

gitOrbit runs a normal single-branch push through Git and its configured
credential handling. It shows progress and refreshes the branch after the
operation. If the remote has advanced, fetch and integrate those changes
before trying again. gitOrbit never retries with force. Mirror remotes and
remotes with multiple push URLs are excluded from this single-target workflow.

## Build and run on Windows

Install Git and CMake 3.20 or newer with a generator that supports your C++20
compiler. CMake records the location of the Git executable in the core library.
If Git moves, configure again with `-DGIT_EXECUTABLE=<new-path>` and rebuild.
Run these commands in PowerShell from the checkout root.

```powershell
git submodule update --init --recursive
cmake -S . -B build -A x64
cmake --build build --config Release --target git_orbit orbit_tests orbit_status_tests orbit_push_tests orbit_github_tests orbit_remote_tests orbit_stage_tests orbit_console_tests orbit_terminal_tests --parallel 2
ctest --test-dir build -C Release --output-on-failure -R "^(repository_scan|git_status|git_push|github_catalog|github_remotes|git_stage|console_commands|git_terminal)$"
.\build\bin\Release\gitOrbit.exe ..
```

With a Visual Studio generator, open the generated solution in `build` and
start the `git_orbit` target. For a shared build keep the executable alongside
`orbit_core.dll` and the Motor DLLs.
Without an argument the app starts in the working directory. When launched
inside a checkout it scans that checkout's parent instead.
`--smoke-test` waits for the selected repository's status (if any), draws eight
UI frames and exits.

Windows uses WinHTTP from the Windows SDK. On other platforms the desktop
target requires libcurl 7.61 or later with its development headers. The core
tests run without either HTTP transport.

## Core library

The application and tests link to `orbit::core`. This target supplies the
include root for `#include <orbit/core/repositories.hpp>` and the public
Motor dependencies used by its types. The library follows
`MOTOR_LIBRARY_BUILD_SHARED` (on by default). For a static build, configure a
separate build directory with `-DMOTOR_LIBRARY_BUILD_SHARED=OFF`.

## Run the core tests without the desktop app

Initialize the recursive submodules as above. The tests use Motor's types and
memory manager. They run without a window or graphics device. The push
test permits only local file transport and creates disposable bare remotes.
The GitHub tests use sample responses and local Git fixtures without credentials.

```powershell
cmake -S . -B build-core -A x64 -DGIT_ORBIT_BUILD_APP=OFF
cmake --build build-core --target orbit_tests orbit_status_tests orbit_push_tests orbit_github_tests orbit_remote_tests orbit_stage_tests orbit_console_tests orbit_terminal_tests --config Release
ctest --test-dir build-core -C Release --output-on-failure
```

## Source map

- [main.cpp](src/main.cpp) owns the Motor window and application lifecycle.
- [workspace.cpp](src/workspace.cpp) renders the ImGui interface.
- [changes_panel.cpp](src/changes_panel.cpp) shows diffs, file actions and the commit editor.
- [console_panel.cpp](src/console_panel.cpp) draws the prompt, controls and selectable transcript.
- [push_panel.cpp](src/push_panel.cpp) manages destination selection, review, confirmation and progress.
- [github_panel.cpp](src/github_panel.cpp) manages sign-in, filtering and local checkout selection.
- [github_http.hpp](src/github_http.hpp) creates a session for the WinHTTP and libcurl transports.
- [github.cpp](lib/orbit/core/github.cpp) reads the GitHub account and paginated repository list.
- [github_remotes.cpp](lib/orbit/core/github_remotes.cpp) matches GitHub remotes to local checkouts.
- [repositories.cpp](lib/orbit/core/repositories.cpp) reads the folder and Git HEAD.
- [git.hpp](lib/orbit/core/git.hpp) runs Git with an explicit working directory and separate output streams.
- [git.cpp](lib/orbit/core/git.cpp) captures UI requests and records their results.
- [console.cpp](lib/orbit/core/console.cpp) parses console arguments and filters sensitive lines.
- [terminal.cpp](lib/orbit/core/terminal.cpp) runs commands, streams output and keeps session history.
- [status.cpp](lib/orbit/core/status.cpp) reads NUL-delimited Git status records.
- [changes.cpp](lib/orbit/core/changes.cpp) checks the reviewed index, reads diffs and runs stage, unstage and commit operations.
- [push.cpp](lib/orbit/core/push.cpp) compares refs, checks the reviewed target and pushes one branch.
- [status_loader.hpp](lib/orbit/core/status_loader.hpp) manages background requests and cancellation.
- [git_status_test.cpp](tests/git_status_test.cpp) tests status, diffs, staging, commits and selection changes with disposable checkouts.
- [git_stage_test.cpp](tests/git_stage_test.cpp) tests multi-file staging and stale selections.
- [console_test.cpp](tests/console_test.cpp) checks argument parsing and secret filtering.
- [terminal_test.cpp](tests/terminal_test.cpp) verifies UI logging and command execution across checkouts.
- [git_push_test.cpp](tests/git_push_test.cpp) tests first pushes, follow-ups and rejections against local bare remotes.
- [github_test.cpp](tests/github_test.cpp) tests pagination, filtering, cancellation and API errors.
- [github_remotes_test.cpp](tests/github_remotes_test.cpp) tests SSH and HTTPS matching across checkouts.
- [repositories_test.cpp](tests/repositories_test.cpp) tests the scanner with temporary fixtures.
