# Developing gitOrbit

[Windows build](#windows-build) · [Tests](#tests-without-the-desktop-app) · [Packaging](#package-a-windows-build) · [Releases](#release-a-version) · [Source map](#source-map)

## Pull requests

Start each change on a separate `feature/<issue>-<short-name>` branch.
Open a pull request against `main`, link the issue and include the checks
you ran. For dependent changes, target the prerequisite feature branch
so each review shows only its own changes. CI runs on both target types.
Merge dependencies first and check the remaining pull requests again
against `main` before merging them.

## Windows build

Install Git for Windows with `git.exe` on `PATH`, CMake 3.20 or newer and
Visual Studio with **Desktop development with C++** and a Windows SDK.
Use a recent CMake version that recognizes your Visual Studio installation.
Run these commands in PowerShell from the checkout root.

```powershell
git submodule update --init --recursive
cmake -S . -B build -A x64 -DBUILD_TESTING=ON -DGIT_ORBIT_BUILD_APP=ON -DMOTOR_LIBRARY_BUILD_SHARED=ON
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure --no-tests=error -j 2
.\build\bin\Release\gitOrbit.exe ..
```

The default build includes the desktop app and test executables. In Visual
Studio, open the generated solution in `build` and start `git_orbit`.
The **Tests** solution folder groups the test projects defined in
[tests/CMakeLists.txt](../tests/CMakeLists.txt). Their executables go in
`build/tests/Release/`. Run them through CTest or the Visual Studio debugger
so they can find the shared DLLs in `build/bin/Release/`.

Keep the executable and its DLLs together. The Windows build uses WinHTTP
and resolves Git from absolute entries on the user's `PATH` at runtime.
On other platforms the desktop target uses libcurl 7.61 or later with its
development headers. Configure again if the Git executable moves on those
platforms.

[CI](../.github/workflows/ci.yml) runs the Windows x64 Release build, tests
and packaging on pushes to `main`, pull requests to `main` and manual runs.
The **windows-x64** artifact is available for seven days. The desktop smoke
test requires a graphics device and runs separately on a local desktop.

```powershell
.\build\bin\Release\gitOrbit.exe --smoke-test
```

This waits for repository status, draws eight frames and exits. Check
interactive behavior such as graph navigation and staging manually.

## GitHub App setup

gitOrbit uses the public client ID of **GitOrbitClient** by default. Local
Git features and tests work without signing in. To use your own registration,
create a [GitHub App](https://github.com/settings/apps/new).
Use the repository URL for the homepage, enable **Device Flow**, leave
the callback URL empty and disable the webhook. Keep token expiration enabled.
Grant only [read access to repository metadata](https://docs.github.com/en/rest/repos/repos#list-repositories-for-the-authenticated-user).
For a private test, choose **Only on this account**. Use **Install App** to
select repositories. Other accounts need an app they can install.

If GitHub returns `device_flow_disabled`, open the [app settings](https://github.com/settings/apps),
choose **Edit** for your app, enable **Enable Device Flow** under
**Identifying and authorizing users**, and save the change. Retry sign-in
without rebuilding gitOrbit. [GitHub's registration guide](https://docs.github.com/en/apps/maintaining-github-apps/modifying-a-github-app-registration)
describes the setting for personal and organization accounts.

Copy the **Client ID** from the app's **General** page. This is a public
identifier. Never use an app ID, client secret, private key or personal
access token here. For a local run in PowerShell, set the environment
variable before launching gitOrbit.

```powershell
$env:GIT_ORBIT_GITHUB_CLIENT_ID = "YOUR_PUBLIC_CLIENT_ID"
.\build\bin\Release\gitOrbit.exe ..
```

For a distributable build, pass `-DGIT_ORBIT_GITHUB_CLIENT_ID=YOUR_PUBLIC_CLIENT_ID`
to CMake when configuring. The runtime variable overrides that default.
CI and release builds can override the default with the **Actions repository
variable** `GIT_ORBIT_GITHUB_CLIENT_ID`. Leave it unset to use GitOrbitClient.

The [device flow](https://docs.github.com/en/apps/creating-github-apps/authenticating-with-a-github-app/generating-a-user-access-token-for-a-github-app)
uses no client secret or OAuth scopes. After an authentication failure,
gitOrbit tries to [renew the authorization](https://docs.github.com/en/apps/creating-github-apps/authenticating-with-a-github-app/refreshing-user-access-tokens)
once if a refresh token is available. Windows stores a remembered token pair
in a single generic credential named `gitOrbit:github.com:<client-id>`.
Sign-out removes that entry. Git's credential helpers and SSH are independent.

## Tests without the desktop app

After initializing the submodules, build just the tests and their dependencies.
They run without a window or graphics device. Pull and push tests use disposable local
remotes. GitHub tests use sample responses. The Windows vault test creates
and removes a synthetic credential under a unique test ID. CTest skips it
if the Windows user session has no persistent credential store.

```powershell
cmake -S . -B build-core -A x64 -DGIT_ORBIT_BUILD_APP=OFF -DBUILD_TESTING=ON
cmake --build build-core --config Release --parallel 2
ctest --test-dir build-core -C Release --output-on-failure --no-tests=error
```

## Package a Windows build

Use a fresh **shared** Release build to avoid packaging stale DLLs. After the
tests pass, run the [packaging script](../scripts/package-windows.ps1) with
PowerShell 7. Use `-BuildDir` for a different build directory.

```powershell
./scripts/package-windows.ps1 -BuildDir build
```

The script checks the executable's version and writes three files to
`build/packages/`.

| File | Contents |
| --- | --- |
| `gitOrbit-<version>-windows-x64.zip` | App, runtime DLLs, user guide and license notices |
| `openal-soft-<revision>-source.zip` | Source of the bundled OpenAL Soft DLL at the checked-out revision |
| `SHA256SUMS.txt` | SHA-256 checksums of both archives |

To verify a download, compare the hash from `Get-FileHash -Algorithm SHA256`
with the line for that file in `SHA256SUMS.txt`.

## Release a version

[VERSION.txt](../VERSION.txt) is the source of truth for CMake, the Windows
file and product versions and the package name. Use three decimal components
in the form `MAJOR.MINOR.PATCH`. Increment the patch for fixes, the minor
version for features and the major version for breaking changes. During
initial development, use `0.x.y`. Tags use the same value with a leading
`v`, for example `v0.1.0`.

1. Set the version in `VERSION.txt`, commit the change and merge it into
   `main`. Wait for CI to pass.
2. Check out the exact tested commit and verify the version and working tree.
3. When ready to publish, create and push the one release tag.

```powershell
$tag = 'v' + (Get-Content -Raw VERSION.txt).Trim()
git tag -a $tag -m "gitOrbit $tag"
git push origin "refs/tags/$tag"
```

The [release workflow](../.github/workflows/release.yml) checks a newly pushed
`v*` tag against `VERSION.txt` and calls the same CI workflow on that commit.
After a successful build, a separate publishing job verifies the hashes and
attaches the tested files to a GitHub Release with generated notes. Only
this job has write access. For a correction after publication, increment the
version and create a new tag.

## Source map

### Desktop application

- [main.cpp](../src/main.cpp) owns the Motor window and application lifecycle.
- [workspace.cpp](../src/workspace.cpp) coordinates the active checkout and ImGui panels.
- [navigation.cpp](../src/navigation.cpp) implements sidebar navigation and the header for the workspace.
- [theme.cpp](../src/theme.cpp) defines both palettes, including Git colors and action buttons.
- [typography.cpp](../src/typography.cpp) loads the system interface fonts and embedded monospace font.
- [theme_preference.cpp](../src/theme_preference.cpp) stores palette, typography and sidebar preferences separately.
- [favorites.cpp](../src/favorites.cpp) stores favorite checkout paths and sorts the repository list.
- [preferences.hpp](../src/preferences.hpp) handles local settings files.
- [checkout_switcher.cpp](../src/checkout_switcher.cpp) switches between a checkout and its submodules.
- [changes_panel.cpp](../src/changes_panel.cpp) shows diffs, file actions and the commit editor.
- [history_panel.cpp](../src/history_panel.cpp) loads history pages and the selected patch.
- [history_graph.cpp](../src/history_graph.cpp) draws visible commit nodes, connections and labels.
- [scene_view.cpp](../src/scene_view.cpp) handles input and labels in the 3D view.
- [scene_camera.cpp](../src/scene_camera.cpp) positions commits and controls the camera.
- [history_scene.cpp](../src/history_scene.cpp) projects the graph and picks visible nodes.
- [scene_mesh.cpp](../src/scene_mesh.cpp) builds shaded geometry for the graph.
- [motor_scene.cpp](../src/motor_scene.cpp) renders the scene to a Motor framebuffer.
- [files_panel.cpp](../src/files_panel.cpp) presents the project tree and a read-only file preview.
- [panel_reader.hpp](../src/panel_reader.hpp) keeps only the newest pending preview request.
- [text_preview.cpp](../src/text_preview.cpp) draws visible lines of files and original patches.
- [pretty_diff.cpp](../src/pretty_diff.cpp) indexes line ranges and inline changes on the reader thread.
- [patch_preview.cpp](../src/patch_preview.cpp) draws the shared diff controls and focused view.
- [console_panel.cpp](../src/console_panel.cpp) draws the prompt, controls and selectable transcript.
- [push_panel.cpp](../src/push_panel.cpp) manages destination selection, review, confirmation and progress.
- [github_panel.cpp](../src/github_panel.cpp) manages sign-in, filtering and local checkout selection.
- [github_session.cpp](../src/github_session.cpp) manages sign-in, renewal, cancellation and sign-out.
- [github_credentials.cpp](../src/github_credentials.cpp) stores optional Windows credentials.
- [github_http.h](../src/github_http.h) restricts authenticated requests to the catalog endpoints.

### Core library

The application and tests link to `orbit::core`. This target publishes the
include root for `#include <orbit/core/repositories.h>` and the Motor
dependencies used by its types. The library follows `MOTOR_LIBRARY_BUILD_SHARED`.
To test static linking, configure a separate build directory with
`-DMOTOR_LIBRARY_BUILD_SHARED=OFF`.

- [github_device.cpp](../lib/orbit/core/github_device.cpp) handles device codes, polling and renewal.
- [github.cpp](../lib/orbit/core/github.cpp) reads the GitHub account and paginated repository list.
- [github_remotes.cpp](../lib/orbit/core/github_remotes.cpp) matches GitHub remotes to local checkouts.
- [repositories.cpp](../lib/orbit/core/repositories.cpp) reads the folder and Git HEAD.
- [git.h](../lib/orbit/core/git.h) runs Git with an explicit working directory and separate output streams.
- [git.cpp](../lib/orbit/core/git.cpp) captures UI requests and records their results.
- [console.cpp](../lib/orbit/core/console.cpp) parses console arguments and filters sensitive lines.
- [terminal.cpp](../lib/orbit/core/terminal.cpp) runs commands, streams output and keeps session history.
- [submodules.cpp](../lib/orbit/core/submodules.cpp) discovers initialized submodules from index entries.
- [status.cpp](../lib/orbit/core/status.cpp) reads NUL-delimited Git status records.
- [changes.cpp](../lib/orbit/core/changes.cpp) checks the reviewed index, reads diffs and runs stage, unstage and commit operations.
- [history.cpp](../lib/orbit/core/history.cpp) reads ordered parents, local refs and commit patches.
- [graph_layout.cpp](../lib/orbit/core/graph_layout.cpp) assigns nodes and parent edges to graph lanes.
- [files.cpp](../lib/orbit/core/files.cpp) lists project paths and reads bounded working copies.
- [pull.cpp](../lib/orbit/core/pull.cpp) rechecks the branch, HEAD and upstream before a fast-forward-only pull.
- [push.cpp](../lib/orbit/core/push.cpp) compares refs, checks the reviewed target and pushes one branch.
- [status_loader.hpp](../lib/orbit/core/status_loader.hpp) manages background requests and cancellation.

### Tests

- [git_status_test.cpp](../tests/git_status_test.cpp) tests status, diffs, staging, commits and selection changes with disposable checkouts.
- [git_stage_test.cpp](../tests/git_stage_test.cpp) tests multi-file staging and stale selections.
- [history_test.cpp](../tests/history_test.cpp) compares history with Git and tests refs, paging and patch limits.
- [graph_layout_test.cpp](../tests/graph_layout_test.cpp) tests parent links, lane reuse and layout stability when loading more.
- [scene_test.cpp](../tests/scene_test.cpp) tests the 3D camera, geometry and picking.
- [files_test.cpp](../tests/files_test.cpp) tests the project tree and working copy previews.
- [submodules_test.cpp](../tests/submodules_test.cpp) tests local submodule discovery, paths and detached HEAD.
- [console_test.cpp](../tests/console_test.cpp) checks argument parsing and secret filtering.
- [terminal_test.cpp](../tests/terminal_test.cpp) verifies UI logging and command execution across checkouts.
- [git_pull_test.cpp](../tests/git_pull_test.cpp) tests fast-forwards, stale targets, local edits, divergence and remote errors.
- [git_push_test.cpp](../tests/git_push_test.cpp) tests first pushes, follow-ups and rejections against local bare remotes.
- [github_device_test.cpp](../tests/github_device_test.cpp) tests the device flow and refresh responses.
- [github_session_test.cpp](../tests/github_session_test.cpp) tests the account lifecycle with a fake store and transport.
- [github_credentials_test.cpp](../tests/github_credentials_test.cpp) checks the platform credential store.
- [github_test.cpp](../tests/github_test.cpp) tests pagination, filtering, cancellation and API errors.
- [github_remotes_test.cpp](../tests/github_remotes_test.cpp) tests SSH and HTTPS matching across checkouts.
- [pretty_diff_test.cpp](../tests/pretty_diff_test.cpp) tests context folding, line numbers, UTF-8 highlights and fallback to the original patch.
- [favorites_test.cpp](../tests/favorites_test.cpp) tests checkout identity, sorting and persistence.
- [typography_test.cpp](../tests/typography_test.cpp) checks the interface and code fonts at two display scales.
- [theme_preference_test.cpp](../tests/theme_preference_test.cpp) checks persistence and fallback for palette, typography and sidebar preferences.
- [theme_colors_test.cpp](../tests/theme_colors_test.cpp) checks light and dark text contrast with ImGui.
- [repositories_test.cpp](../tests/repositories_test.cpp) tests the scanner with temporary fixtures.
