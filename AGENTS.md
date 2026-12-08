# AGENTS.md

## Overview
Musica Plugin Publisher: a native desktop tool that publishes plugins for
[Musica](https://github.com/musica-org/musica) to its plugin catalog
([musica-org/plugins](https://github.com/musica-org/plugins)), for Windows,
macOS and Linux. Fully native: no web UI, no Electron, no Tauri.

The plan and its steps are in `PLAN.md`.

## Tech stack
- Language: C++20 (and C: miniz)
- UI: Qt Quick (QML), Qt >= 6.5
- Build system: CMake + Ninja
- Musica is a git submodule (`third_party/musica`, pinned to a commit): the
  look (`app/Themes`, `ui/Theme.qml`, the controls, fonts, icons, built-in
  themes), `app/Paths`, Lua and miniz are built from it, never copied. A
  change those files need is made in Musica's repository first, then the pin
  moves here.
- The checks follow the catalog's `tools/check.py` and Musica's
  `app/Plugins.cpp`: keep them in step when either changes.

## Build and run
```sh
git submodule update --init
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/musica-plugin-publisher
```

## Layout
- `src/` — entry point (`main.cpp`), the plugin being published
  (`PluginPackage`: checks, zip, catalog details and entry; publishing it,
  the pull request to the catalog, is in `Publish.cpp`), signing in to
  GitHub and its API (`GitHub`: device flow, through musica-org's OAuth App)
- `publisher/` — the publisher's QML (module `Musica`, like Musica's, so
  Musica's QML and theme files keep their paths); Musica's shared QML is
  listed in `CMakeLists.txt` (`musica_qml`)
- `third_party/musica` — Musica (submodule)

## CONTRIBUTING.md: read it, especially "AI usage"
**LOOK VERY CAREFULLY at what `CONTRIBUTING.md` says about AI usage before
every commit, and follow it to the letter.** It is the project's rule, it
applies to AI agents as much as to people, and it overrides any default
habit of yours. Re-read the file each session rather than relying on memory
of it, since it may change. The rest of its rules (conventional commits,
split commits by area, cross-platform changes, no new classes unless needed)
apply to agents too.

## Conventions
- The app's name is written "Musica Plugin Publisher"; Musica is written
  "Musica" (or "MUSICA" in the UI), never "MÜSICA".
- The UI is built from Musica's controls and layout (there is no Figma for
  the publisher); keep it looking like Musica's Options pages.
- No hard-coded colours or sizes in QML: colours and shared design values are
  `Theme.*` keys, any other layout number is `Theme.get("File.object.property", n)`,
  as in Musica.
- New UI text goes through `qsTr()` in QML (`tr()` in C++), as whole
  sentences with `%1` for values. Use "..." rather than "…": Musica's font
  draws "…" as a single dot.
- Keep platform-specific code isolated under `platform/`.
- Doc comments in headers use `///` (or `///<` after a member).
- Record every bundled third-party asset in `CREDITS.md`.
