# gitOrbit user guide

[Navigation](#local-views) · [Workspaces](#parallel-workspaces) · [Changes](#review-and-commit-changes) · [History](#history) · [Branches](#branches) · [Pull](#pull-the-current-branch) · [3D](#explore-commits-in-3d) · [Submodules](#submodules) · [Push](#preview-and-push-a-branch) · [GitHub](#github-repositories) · [Console](#git-console) · [Appearance](#appearance)

## Open a repository

Press **Ctrl+0** to open the **Local** list in **Repositories**. Enter a
folder above the list and press **Scan** or Enter. Passing a single repository
folder shows that repository alone. Filter by name and select an entry to
return to the last detail view. Right-click a repository and choose
**Copy working directory** to copy its path without switching checkouts.

Use the header to switch between **Local** and [GitHub](#github-repositories).
In either view, **Scan** searches the folder you enter below the header.

Click the star beside a local checkout to pin it without opening it. Click
again to unpin it. The same actions are available from the context menu.
Favorites appear first, even when filtering. Both groups are sorted by name.
gitOrbit remembers each checkout by its full path across scans and restarts.

With no argument, gitOrbit scans the current directory. If you launch it
inside a checkout, it scans the checkout's parent so you can also open its
siblings. Pass a path to start in a specific folder.

```powershell
.\gitOrbit.exe "D:\Projects"
```

## Parallel workspaces

Use a separate working directory for each task. For example, open two
coding sessions in `Rendering` and `Network`. Each directory has its own
Git index and checked-out files. Launch your IDE in the matching folder
and configure a separate build there with `cmake -S . -B build`.

1. Press **Ctrl+0**, choose **Local** and select **Workspaces** beside the
   source repository. On narrow screens use **...** or the context menu.
2. Choose **Register existing** to name a checkout you already have.
   Enter its absolute path. Registration leaves the checkout untouched.
3. To create one, choose **New workspace**, give it a name and enter an
   absolute path to a new or empty directory outside existing checkouts.
   Keep **Independent clone** for separate refs and configuration, or choose
   **Linked worktree** to share Git objects, branches and configuration.
4. Type an existing local branch or select **New branch** and enter its
   name. A new parent branch starts at the source's committed HEAD.
   For each direct module, leave the field blank for the commit recorded
   by the selected parent branch, select an existing local branch by name,
   or start a new branch at that pin. Nested dependencies stay pinned.
5. Choose **Create workspace**. Open **Changes** for the parent or a
   submodule. Use **Copy path** to open that exact checkout in another tool.

Workspace names and paths are stored in `workspaces.tsv` in the
[settings folder](#appearance). If saving fails, the checkout stays on
disk and you can register it later. Filter by repository or workspace
name in **Repositories**. Select the indented row or use the header's
**... → Switch workspace** menu. Each checkout has separate commit drafts,
Changes selections, console history and output for this session. Switching
never checks out a different branch or runs a submodule update.

**Workspace details** compares each direct submodule's **Parent** commit
(recorded in HEAD), **Index** commit (what the next parent commit would
record) and **Checkout** commit (the actual module HEAD). Hover for the
full ID. **Modified** indicates changes inside the module. To advance a pin,
commit the module first, then explicitly stage its path in the parent.

### Setup and recovery

- Setup uses committed local data. Initialize all source dependencies first.
  Full local repositories are required for creation. Fetch missing commits
  in the source before retrying. Uncommitted files and local settings stay
  in the original checkout. Independent clones retain a supported, single
  credential-free origin with matching fetch and push URLs when possible.
  Check the remote and upstream before the first push.
- A linked workspace gets a separate worktree for the parent and each
  module. A branch can only be in use once per repository. Open the reported
  owner or choose a different branch. **Recursive submodule updates can break
  the original checkout** by rewriting shared worktree settings. Deinitializing
  a module can unregister it in other worktrees. Prefer independent clones
  when managing submodules. The built-in console shows a review before
  direct submodule update and configuration commands. External tools can
  still modify shared settings.
- If creation stops partway through, inspect the reported folder and
  branches. Register a usable checkout, finish setup manually or choose a
  fresh destination. gitOrbit never forces cleanup of a partial checkout.
- **Details → Forget workspace** removes only the saved entry. Files,
  branches, build output and Git's worktree registrations remain on disk.
  The folder can still appear in a normal repository scan. Git may refuse
  to move or remove worktrees containing submodules.

## Local views

The left sidebar shows icons and labels by default. Click the button beside
the gitOrbit logo or press **Ctrl+B** to hide or show the labels. Hover over
an icon to see its name and shortcut.

gitOrbit remembers your choice across restarts. When the window is narrower
than 800 logical pixels, the sidebar temporarily collapses to icons. You can
still toggle it. Below 490 logical pixels, expanding the sidebar temporarily
covers part of the view. Choosing a view or opening the console folds it back.
Widening the window restores your saved preference.

Switching views within a checkout keeps your filter, checked paths and
commit draft in place.

| View | Shortcut | What you can do |
| --- | --- | --- |
| Repositories | Ctrl+0 | Open the local list, scan a folder and choose a repository. |
| Changes | Ctrl+1 | Review local changes, stage, unstage and commit. |
| History | Ctrl+2 | Follow the commit graph and select a row or node to see the committed diff. |
| Branches | Ctrl+4 | Inspect branches and worktree ownership, switch or clean up branches. |
| Files | Ctrl+3 | Expand folders and select a file to read its current working copy, including local edits. The tree includes tracked files and untracked files that Git does not ignore. |

In **Changes**, **History**, **Branches** and **Files**, the header shows the active
checkout and branch. If the branch does not fit, find it in **...**.
Click the repository name to switch between a checkout
and its [submodules](#submodules). Open the **...** menu for **Refresh**,
**Push preview**, **Copy working directory** or **GitHub repositories**.

When **Changes** has no staged, unstaged or untracked files, gitOrbit shows
**History** automatically, including after a commit clears the last change.
You can still open **Changes** with **Ctrl+1**. Choosing **Files** or
**History** explicitly keeps that view when switching repositories.

History shows up to 1 MiB per patch. Files previews regular text files up to
1 MiB. Binary files, links and submodule folders have no text preview.

## Branches

Open **Branches** with **Ctrl+4**. Filter by branch name or remote. **Refresh**
rereads the local refs, including remote-tracking branches. Run `git fetch`
in the console when you need the latest remote state.

**Merged** means the branch tip is reachable from the commit shown above
the list. Hover over a row to see the last commit, upstream and worktree.
Click or right-click a row to open its actions. **New branch** starts from
the current commit. Tracking a remote branch creates a local branch and
switches to it.

Local and remote deletion have separate confirmations. gitOrbit blocks
deletion of unmerged branches, checked-out branches and known default
branches. For a remote deletion it checks the advertised tip and asks the
server to delete only that revision. The server enforces its protection rules.

## Review and commit changes

The file list loads the selected checkout in the background. After editing
files or staging in another client, choose **Refresh** from the **...** menu
in the header or the context menu in **Repositories**.
**Scan** also rediscovers repositories. Hover over a long path to see its full name.

Select a file row to review its diff. Drag the divider to resize the preview.
Narrow windows put it below the list.

Open **...** at the right of the header or right-click inside the preview
to toggle **Show diff** or **Pretty**. When the preview is hidden, click
**Show diff** beside **Changes** to reopen it.

### Read a diff

**Pretty** starts on in Changes and History. It shows line numbers, keeps
one line of context on each side and highlights the changed part of similar
lines. Additions keep their green background and `+`, deletions their red
background and `-`. Switch **Pretty** off to see the original Git output.
Both views share the setting for the session. Switching uses the loaded
patch. Combined, truncated or unusually large patches use the original view.
**Copy diff** copies the original patch in either mode and is unavailable for
truncated previews.

### Stage, unstage and commit

The label above the action button shows which branch will receive the commit
in the selected checkout. Hover over the label to see the full name.
**Detached HEAD** and a short commit ID indicate that no branch is checked out.

1. Each section shows its file count. **Staged** compares HEAD with the
   index. **Working tree** shows unstaged changes relative to the index.
   Untracked files carry a **New** label and are compared with an empty file.
   A partially staged file appears in both sections with separate diffs
   and checkboxes.
2. Check files under **Working tree**. The button beside the commit message
   changes to **Stage (N)**, where N is the number of checked working tree
   files. Press it to stage their full contents or deletions in one operation.
   This works with an empty message and keeps any draft.
3. Check one or more files under **Staged** to reveal the arrow beside the
   main button. Click the arrow and choose **Unstage selected (N)** to
   remove those changes from the index while keeping your local edits.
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

### Return to a branch

Pinned submodules often open at a detached commit. Browsing and staging
are available as usual. Click **Detached HEAD** beside the message or
press **Commit (N)** to choose what happens next.

- **Attach to branch** switches to a free local branch at this commit.
  gitOrbit suggests the last branch seen in this checkout during the session.
- **Create branch here** preserves the current commit under a new name.
  Use this when the branch you had in mind points at a different commit.
- **Open worktree** visits the checkout already using the selected branch.
  Your draft, staged files and local edits stay with the original checkout.
- **Commit detached** is available only after requesting a commit. It creates
  a commit without advancing a branch. Create a branch here before switching
  away to keep that commit reachable.

Attaching or creating a branch returns you to Changes with the draft intact.
Review the destination and press Commit again when ready.

### Select a range

Click a file to set a starting point. Shift-click an unchecked file or
checkbox to check the entire range, or a checked one to clear the range.
Both endpoints are included. This works in either direction within each
section and leaves all other checks unchanged. Ctrl-click or use a checkbox
to toggle a single file. A plain click updates the diff and sets a new
starting point without clearing checks.

**Select all** checks files in its section. When any files are checked,
**Clear selection** appears beside **Changes** and clears both sections.
Link labels may be shorter in narrow windows.

### Drafts and errors

Git errors appear in the panel. Each checkout keeps its own message draft
for the current session, including after a failed commit. A successful commit
clears that draft. The panel refreshes automatically after staging, unstaging
and committing. Publishing commits is a separate action.

## History

Open **History** with **Ctrl+2**. The graph starts with up to 100 commits.
**All branches** includes local branches, remote-tracking branches, tags
and HEAD. It reads the local repository without fetching. Choose
**Current branch** to follow only commits reachable from HEAD. Click **HEAD**
to jump to the checked-out commit when it is loaded.

In **2D**, click a row or use the arrow keys to select a commit. A filled
node marks a regular commit and a hollow node marks a merge. The first
parent continues in the same lane. The other lines trace additional parents.
Local branch labels use teal, remote branches blue and tags gold. Hover over
a row for the full commit ID and all refs.

In both **2D** and **3D**, the details appear to the right of the graph or
below it in narrow windows. Drag the divider to resize the panes. The details
show the subject, author and date. Click the short hash or its copy icon to
copy the full commit ID.

When available, the diff header shows the file count, additions and deletions.
For a merge, the diff compares the selected commit with its first parent.
Toggle [**Pretty**](#read-a-diff) to switch between the focused view and the
original Git output. **Copy diff** copies the original patch in either view.

When older commits are available, **Load more** below the list or scene adds
up to 100 at a time and keeps your selection.

### Pull the current branch

Click **Pull** next to **HEAD** in either History view to update the checked-out
branch from its configured upstream. Hover over the button to see both branch
names or why the action is unavailable. Selecting a commit or switching the
graph filter leaves the pull target unchanged.

gitOrbit runs a fast-forward-only pull in the background. If the branches
have diverged or incoming files would overwrite local edits, Git stops.
There is no automatic rebase, merge commit, stash or recursive submodule
update. The graph refreshes even after a failed fast-forward because Git may
have fetched new remote commits. The console records the command and exit code.

### Explore commits in 3D

Choose **3D** in the History toolbar to explore the graph in a Motor scene.
Switch back to **2D** to see the list. Both views share the loaded commits,
branch filter, selection and diff.

Each sphere represents one commit. Larger spheres indicate merges, and a
tilted ring marks HEAD. The lines connect each commit to its parents. Click
a sphere to see its details and diff.

- Drag with the left mouse button to orbit. Use the wheel to zoom.
- Drag with the right or middle button, or hold Shift while dragging, to pan.
- Double-click a sphere or choose **Focus** to center the camera on a commit.
- Choose **Reset** to restore the initial angle and zoom around the selection.
- Use Up and Down to follow the same commit order as the list.

## Submodules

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

## Preview and push a branch

1. Choose **Push preview** from the **...** menu in the header or right-click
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

## GitHub repositories

1. In **Repositories**, select **GitHub**. On Windows, check **Remember me**
   if you want to keep this sign-in in Windows Credential Manager. By default
   the session ends when you close gitOrbit.
2. Select **Sign in with GitHub**. Confirm that your browser is on
   [github.com/login/device](https://github.com/login/device), then enter the
   one-time code shown in gitOrbit. Only enter a code you just requested.
   Approve access on GitHub. You can use the link to reopen the page or
   **Cancel** to stop waiting. If the code expires, start sign-in again.
3. Check the connected account and filter by owner, name or `owner/name`.
   Select a repository to see its visibility and open or copy its GitHub link.
   **Refresh GitHub** reloads all pages. **Scan** rescans the local folder.
4. **Local** in the list counts matching checkouts. Use **Open checkout**
   next to the path you want. Matching looks at GitHub SSH and HTTPS remotes
   in the scanned folder. Listing repositories never clones them.

The browser lists repositories accessible to both your account and the
GitHub App. For missing private repositories, check the app installation
and any organization approval. The default GitHub App is **GitOrbitClient**.
See [GitHub App setup](development.md#github-app-setup) for custom builds.

Local browsing stays available during sign-in and offline. Reopen **GitHub**
to use a remembered account. **Sign out** clears the local session, list
and saved gitOrbit credential. Pull and push keep using Git's configured
HTTPS credential helper or SSH setup.

## Git console

Select **Console** at the bottom of the left sidebar, or press **Ctrl+L**
to open the console and focus the prompt. Drag its top edge to resize it.
Use **Close** to hide it. The session transcript records Git operations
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
per checkout in memory. It filters common credential patterns, but arbitrary file and
commit contents can still contain secrets. Use Git's configured credential
helper and review console output before sharing it.

## Appearance

Open **Settings** at the bottom of the left sidebar. Choose **Light** or
**Dark**, then use the preview to pick a typography preset.

- **Modern** uses a proportional interface with stronger headings. Diffs,
  file contents and console commands keep their fixed-width font.
- **Classic** restores the original monospace font throughout gitOrbit.

The default is **Dark** with **Modern** typography. gitOrbit uses Segoe UI
on Windows and falls back to Classic if the system font is unavailable.
Changing either setting keeps the current view, selections, draft and
console session.

gitOrbit stores the palette in `theme.txt`, typography in `typography.txt`,
the sidebar preference in `navigation.txt` and local favorites in
`favorites.txt`. The settings folder is
`%LOCALAPPDATA%\gitOrbit` on Windows or `$XDG_CONFIG_HOME/gitOrbit` on Linux,
falling back to `~/.config/gitOrbit`. If saving fails, changes still apply
to the current session.
