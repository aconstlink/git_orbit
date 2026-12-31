# gitOrbit

I am trying to make a nice git client using ChatGPT and my game engine motor in C++20.

gitOrbit starts in **Local**. Open **Repositories** (Ctrl+0), enter a
folder and press **Scan** or Enter. Filter by name and select an entry
to return to the last detail view. Right-click a repository and choose
**Copy working directory** to copy its path without switching checkouts.
Passing a single repository folder shows that repository alone.

## Local views

The four icons on the left switch the main view. Hover for the name and
shortcut. The repository, filter, checked paths and commit draft stay in
place when you switch views within a checkout.

| View | Shortcut | What you can do |
| --- | --- | --- |
| Repositories | Ctrl+0 | Scan a folder, filter the local list and choose a repository. |
| Changes | Ctrl+1 | Review local changes, stage, unstage and commit. |
| History | Ctrl+2 | Follow the commit graph and select a row or node to see the committed diff. |
| Files | Ctrl+3 | Expand folders and select a file to read its current working copy, including local edits. The tree includes tracked files and untracked files that Git does not ignore. |

When **Changes** has no staged, unstaged or untracked files, GitOrbit shows
**History** automatically, including after a commit clears the last change.
You can still open **Changes** with **Ctrl+1**. Choosing **Files** or
**History** explicitly keeps that view when switching repositories.

History shows up to 1 MiB per patch. Files previews regular text files up to
1 MiB. Binary files, links and submodule folders have no text preview.
Choose **Refresh** from the active repository menu to pick up external changes.

## Explore the history graph

Open **History** with **Ctrl+2**. The graph starts with 100 commits. **All
branches** includes local branches, remote-tracking branches, tags and HEAD.
It reads the local repository without fetching. Choose **Current branch** to
follow only commits reachable from HEAD. A shared selection survives switching
views. **HEAD** jumps back to the checked-out commit when it is loaded.

Each row represents one commit. A filled node marks a regular commit and a
hollow node marks a merge. The first parent continues in the same lane. The
other lines trace additional parents. Local branch labels use teal, remote
branches blue and tags gold. Hover a row for the full commit ID and refs.
The diff below a merge compares it with its first parent.

Click the graph or use the arrow keys in the list to select a commit. Drag
the lower border of the list to resize it above the diff. **Load more** adds
up to 100 older commits while keeping the current patch and scroll position.

## Switch between a repository and its submodules

Click the active repository name above Changes, History or Files. Choose an
initialized submodule or one of its parents to see its **Changes** or, for a
clean checkout, its **History**.
Each level lists its direct submodules by path. Discovery reads the local
Git index and leaves missing checkouts alone.

The adjacent arrow button opens the named checkout. With one submodule you
can use it immediately. With several, choose one from the menu first. The
button and **Alt+Left** then switch between the parent and the last submodule
you visited. The console, history, file browser and Git operations follow
the selected checkout.

## Appearance

Choose **Light** or **Dark** in the top toolbar. Switching keeps the current
view, file selections, draft and console session. The default is **Dark**.
gitOrbit remembers your choice in `%LOCALAPPDATA%\gitOrbit\theme.txt` on
Windows or `$XDG_CONFIG_HOME/gitOrbit/theme.txt` on Linux, falling back to
`~/.config/gitOrbit/theme.txt`. If saving fails, the new theme still applies
to the current session.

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

The file list loads the selected checkout in the background. After editing
files or staging in another client, use **Refresh** in the active repository
menu or the context menu in **Repositories**.
**Scan** also rediscovers repositories. Hover over a long path to see its full name.

Select a file row to review its diff. **Diff** beside **Commit message**
hides or reopens the preview. Drag the divider to resize it. Narrow windows
put the preview below the list.

**Pretty** starts on in Changes and History. It shows line numbers, keeps
one line of context on each side and highlights the changed part of similar
lines. Additions keep their green background and `+`, deletions their red
background and `-`. Switch **Pretty** off to see the original Git output.
Both views share the setting for the session. Switching uses the loaded
patch. Combined, truncated or unusually large patches use the original view.
**Copy diff** copies the original patch in either mode and is unavailable for
truncated previews.

1. Choose the section you want to inspect. **Staged** compares HEAD with
   the index. **Working tree** contains **Unstaged** changes relative to the
   index and **Untracked** files compared with an empty file. A partially
   staged file appears in both sections with separate diffs and checkboxes.
2. Check files under **Working tree**. The button beside the commit message
   changes to **Stage (N)**, where N is the number of checked working tree
   files. Press it to stage their full contents or deletions in one operation.
   This works with an empty message and keeps any draft.
3. To unstage files, check them under **Staged**, open the small arrow beside
   the button and choose **Unstage selected (N)**. This keeps local edits.
   Unstaging a rename includes its original path. For a staged file replaced
   by a directory, select all affected paths together. If both sections have
   checks, the main button stages the working tree selection and the arrow
   still acts on the staged selection.
4. With no working tree files checked, **Commit (N)** shows the total number
   of staged files. It commits **all staged changes**, including unchecked
   files and changes staged in other clients. Review **Staged** and enter a
   message. A commit needs staged changes, a nonblank message and no unresolved
   conflicts. gitOrbit checks the branch, HEAD and staged content again
   before committing. If they changed, review the updated list and retry.

Click a file to set a starting point. Shift-click an unchecked file or
checkbox to check the entire range, or a checked one to clear the range.
Both endpoints are included. This works in either direction within each
section and leaves all other checks unchanged. Ctrl-click or use a checkbox
to toggle a single file. A plain click updates the diff and sets a new
starting point without clearing checks. **Select all** applies to its
section. **Clear selection** appears beside **Diff** when any boxes are checked.
It clears both sections and becomes an **×** button in narrow windows.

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

1. Choose **Push preview** from the active repository menu or right-click
   a checkout in **Repositories**. Check the local branch, its tip, the remote
   name and destination branch. The list compares local commits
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
cmake --build build --config Release --target git_orbit orbit_tests orbit_status_tests orbit_push_tests orbit_github_tests orbit_remote_tests orbit_stage_tests orbit_history_tests orbit_graph_tests orbit_files_tests orbit_submodules_tests orbit_console_tests orbit_terminal_tests orbit_pretty_tests orbit_theme_tests orbit_color_tests --parallel 2
ctest --test-dir build -C Release --output-on-failure -R "^(repository_scan|git_status|git_push|github_catalog|github_remotes|git_stage|git_history|graph_layout|git_files|git_submodules|console_commands|git_terminal|pretty_diff|theme_preference|theme_colors)$"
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
include root for `#include <orbit/core/repositories.h>` and the public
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
cmake --build build-core --target orbit_tests orbit_status_tests orbit_push_tests orbit_github_tests orbit_remote_tests orbit_stage_tests orbit_history_tests orbit_graph_tests orbit_files_tests orbit_submodules_tests orbit_console_tests orbit_terminal_tests orbit_pretty_tests orbit_theme_tests --config Release
ctest --test-dir build-core -C Release --output-on-failure
```

## Source map

- [main.cpp](src/main.cpp) owns the Motor window and application lifecycle.
- [workspace.cpp](src/workspace.cpp) renders the ImGui interface.
- [theme.cpp](src/theme.cpp) defines both palettes, including Git colors and action buttons.
- [theme_preference.cpp](src/theme_preference.cpp) stores the per-user light or dark setting.
- [checkout_switcher.cpp](src/checkout_switcher.cpp) switches between a checkout and its submodules.
- [changes_panel.cpp](src/changes_panel.cpp) shows diffs, file actions and the commit editor.
- [history_panel.cpp](src/history_panel.cpp) loads history pages and the selected patch.
- [history_graph.cpp](src/history_graph.cpp) draws visible commit nodes, connections and labels.
- [files_panel.cpp](src/files_panel.cpp) presents the project tree and a read-only file preview.
- [panel_reader.hpp](src/panel_reader.hpp) keeps only the newest pending preview request.
- [text_preview.cpp](src/text_preview.cpp) draws visible lines of files and original patches.
- [pretty_diff.cpp](src/pretty_diff.cpp) indexes line ranges and inline changes on the reader thread.
- [patch_preview.cpp](src/patch_preview.cpp) draws the shared diff controls and focused view.
- [console_panel.cpp](src/console_panel.cpp) draws the prompt, controls and selectable transcript.
- [push_panel.cpp](src/push_panel.cpp) manages destination selection, review, confirmation and progress.
- [github_panel.cpp](src/github_panel.cpp) manages sign-in, filtering and local checkout selection.
- [github_http.h](src/github_http.h) creates a session for the WinHTTP and libcurl transports.
- [github.cpp](lib/orbit/core/github.cpp) reads the GitHub account and paginated repository list.
- [github_remotes.cpp](lib/orbit/core/github_remotes.cpp) matches GitHub remotes to local checkouts.
- [repositories.cpp](lib/orbit/core/repositories.cpp) reads the folder and Git HEAD.
- [git.h](lib/orbit/core/git.h) runs Git with an explicit working directory and separate output streams.
- [git.cpp](lib/orbit/core/git.cpp) captures UI requests and records their results.
- [console.cpp](lib/orbit/core/console.cpp) parses console arguments and filters sensitive lines.
- [terminal.cpp](lib/orbit/core/terminal.cpp) runs commands, streams output and keeps session history.
- [submodules.cpp](lib/orbit/core/submodules.cpp) discovers initialized submodules from index entries.
- [status.cpp](lib/orbit/core/status.cpp) reads NUL-delimited Git status records.
- [changes.cpp](lib/orbit/core/changes.cpp) checks the reviewed index, reads diffs and runs stage, unstage and commit operations.
- [history.cpp](lib/orbit/core/history.cpp) reads ordered parents, local refs and commit patches.
- [graph_layout.cpp](lib/orbit/core/graph_layout.cpp) assigns nodes and parent edges to graph lanes.
- [files.cpp](lib/orbit/core/files.cpp) lists project paths and reads bounded working copies.
- [push.cpp](lib/orbit/core/push.cpp) compares refs, checks the reviewed target and pushes one branch.
- [status_loader.hpp](lib/orbit/core/status_loader.hpp) manages background requests and cancellation.
- [git_status_test.cpp](tests/git_status_test.cpp) tests status, diffs, staging, commits and selection changes with disposable checkouts.
- [git_stage_test.cpp](tests/git_stage_test.cpp) tests multi-file staging and stale selections.
- [history_test.cpp](tests/history_test.cpp) compares history with Git and tests refs, paging and patch limits.
- [graph_layout_test.cpp](tests/graph_layout_test.cpp) tests parent links, lane reuse and layout stability when loading more.
- [files_test.cpp](tests/files_test.cpp) tests the project tree and working copy previews.
- [submodules_test.cpp](tests/submodules_test.cpp) tests local submodule discovery, paths and detached HEAD.
- [console_test.cpp](tests/console_test.cpp) checks argument parsing and secret filtering.
- [terminal_test.cpp](tests/terminal_test.cpp) verifies UI logging and command execution across checkouts.
- [git_push_test.cpp](tests/git_push_test.cpp) tests first pushes, follow-ups and rejections against local bare remotes.
- [github_test.cpp](tests/github_test.cpp) tests pagination, filtering, cancellation and API errors.
- [github_remotes_test.cpp](tests/github_remotes_test.cpp) tests SSH and HTTPS matching across checkouts.
- [pretty_diff_test.cpp](tests/pretty_diff_test.cpp) tests context folding, line numbers, UTF-8 highlights and fallback to the original patch.
- [theme_preference_test.cpp](tests/theme_preference_test.cpp) tests local settings in temporary folders.
- [theme_colors_test.cpp](tests/theme_colors_test.cpp) checks light and dark text contrast with ImGui.
- [repositories_test.cpp](tests/repositories_test.cpp) tests the scanner with temporary fixtures.
