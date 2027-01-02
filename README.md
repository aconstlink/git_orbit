# gitOrbit

[![CI](https://github.com/aconstlink/git_orbit/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/aconstlink/git_orbit/actions/workflows/ci.yml)
[![Windows x64](https://img.shields.io/badge/Windows-x64-2675ba)](https://github.com/aconstlink/git_orbit/releases)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-4b6395)](CMakeLists.txt)
[![Open issues](https://img.shields.io/github/issues/aconstlink/git_orbit?label=issues)](https://github.com/aconstlink/git_orbit/issues)
[![License](https://img.shields.io/badge/license-MIT-368573)](LICENSE)

A desktop Git client for reviewing changes, committing files and exploring
history in **2D and 3D**. Work locally without signing in. Connect GitHub
when you want to find repositories and open matching checkouts.

I'm building gitOrbit in C++20 with my [Motor](https://github.com/aconstlink/motor)
game engine and ChatGPT.

[User guide](docs/user-guide.md) · [Build and test](docs/development.md) · [Releases](https://github.com/aconstlink/git_orbit/releases)

<picture>
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/history-3d-light.png">
  <img src="docs/screenshots/history-3d-dark.png" alt="gitOrbit showing the 3D commit graph of the starfield demo alongside the diff for the merge of star-glow into main">
</picture>

<details>
<summary>More screenshots of Changes, 2D History, Files and the Git console</summary>

**Changes** — Review the staged edits to `camera.cpp` before committing four files.

![Four staged files and six working tree changes beside a focused diff of the camera controls](docs/screenshots/changes.png)

**2D History** — Follow the `star-glow` branch and inspect the shader change.

![The selected commit in the light theme with its additions and deletions in stars.frag](docs/screenshots/history-2d.png)

**Files and Console** — Browse `camera.h` with the recent Git history in view.

![The repository tree and camera header above the output of git log in the built-in console](docs/screenshots/files-console.png)

</details>

## Get started on Windows

1. Install [Git for Windows](https://gitforwindows.org/) with Git on `PATH`
   and the [Visual C++ x64 runtime](https://aka.ms/vc14/vc_redist.x64.exe).
2. Extract the entire `gitOrbit-<version>-windows-x64.zip` from
   [Releases](https://github.com/aconstlink/git_orbit/releases) and start
   `gitOrbit.exe`. If no release is available yet, [build from source](#build-from-source).
3. Press **Ctrl+0**, choose a folder and select **Scan**. Open a checkout to
   see its changes. A clean checkout opens in History.

## Find your way around

| View | Shortcut | What to try |
| --- | --- | --- |
| [Repositories](docs/user-guide.md#open-a-repository) | Ctrl+0 | Filter checkouts or copy a working directory. |
| [Workspaces](docs/user-guide.md#parallel-workspaces) | Ctrl+0 | Give each task a separate checkout with its own submodule branches. |
| [Changes](docs/user-guide.md#review-and-commit-changes) | Ctrl+1 | Review a focused diff, Shift-click a range and stage it. |
| [History](docs/user-guide.md#history) | Ctrl+2 | Select a commit, then toggle **3D** to follow its parents. |
| [Files](docs/user-guide.md#local-views) | Ctrl+3 | Browse tracked and untracked files with local edits. |
| [Console](docs/user-guide.md#git-console) | Ctrl+L | Run Git commands and review actions taken through the UI. |

**Commit** includes all staged changes. To publish them, open
[Push preview](docs/user-guide.md#preview-and-push-a-branch) from the
**...** menu in the header and check the destination.

## Build from source

Use PowerShell with CMake and Visual Studio's C++ desktop tools installed.

```powershell
git clone --recurse-submodules https://github.com/aconstlink/git_orbit.git
Set-Location git_orbit
cmake -S . -B build -A x64
cmake --build build --config Release --target git_orbit --parallel 2
.\build\bin\Release\gitOrbit.exe ..
```

See the [development guide](docs/development.md) for tests, the source map
and [versioned releases](docs/development.md#release-a-version).
