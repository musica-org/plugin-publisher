# Plan: Musica Plugin Publisher

A separate program that publishes a [Musica](https://github.com/musica-org/musica)
plugin to the [plugin catalog](https://github.com/musica-org/plugins), so
people find it in Musica's **get new plugins** page, without knowing how the
catalog works: **Musica Plugin Publisher** (`musica-plugin-publisher`).

What publishing a plugin takes, by hand (the catalog's README): fork the
catalog, copy the plugin's folder to `plugins/<id>/`, write
`entries/<id>.json` with the plugin's version, api and permissions and the
catalog details, and open a pull request. Once it's merged, the catalog's CI
packs the zip and publishes it. The publisher does all of it from one
window.

Decisions:
- **A standalone tool in its own repository** (`musica-org/plugin-publisher`),
  like Musica Theme Creator, not a page inside Musica: Musica stays a music
  player, and GitHub sign-in stays out of it.
- **Musica as a git submodule** (`third_party/musica`, pinned to a commit):
  the look (`ui/Theme.qml`, the controls, the font, the themes), `Paths`,
  Lua (to check the plugin's code compiles) and miniz (to write the zip) are
  built from it, never copied.
- **GitHub sign-in with the device flow**: the publisher shows a code, you
  approve it on github.com. It needs a GitHub OAuth App owned by musica-org
  with the device flow turned on; its client ID is public and built in (no
  secret). The token asks for `public_repo` only and is kept for the session.
- **Community plugins live in the catalog itself** (`plugins/<id>/` in
  musica-org/plugins), not in their authors' repositories: no repository or
  release of your own, and what's reviewed is what's published. The pull
  request comes from your fork of the catalog, branch `plugin/<id>`;
  publishing again updates the same pull request.
- **The same checks as the catalog**, before anything is sent: the
  catalog's CI (`tools/check.py`) must pass on what the publisher sends.

## What it does
1. **Pick a plugin**: one of Musica's plugins folder, or any folder.
2. **Check it**: `plugin.json` (id, name, author, description, version, api,
   permissions), `main.lua` there, every `.lua` file compiles, no links,
   nothing hidden (`.git`, `.DS_Store` are left out of the zip), size limits
   (5 MB zipped, 20 MB unpacked). Problems block publishing; warnings don't.
3. **Change it**: every field of `plugin.json` (id, name, author,
   description, version, api, permissions as boxes), each saved in the file
   when it's left, or the file itself in an editor; checked again after.
   Changing the id takes the catalog details along.
4. **Catalog details**: license (SPDX id), homepage, screenshot (optional),
   the oldest Musica it works with. Remembered per plugin.
5. **Sign in with GitHub.**
6. **Publish**: fork the catalog (or reuse the fork), make one commit on the
   catalog's master with `plugins/<id>/` and `entries/<id>.json` (Git data
   API), put it on the branch `plugin/<id>`, open the pull request, and show
   its link.
7. **Update**: for a plugin already in the catalog the version must go up;
   the commit replaces its files (removing ones that are gone) and entry.

## Steps
1. **The window and the zip** (done): skeleton (Musica's look), pick a plugin, the
   checks, catalog details, "save zip" with its sha256 and the entry it
   would send. Useful on its own for publishing by hand.
2. **GitHub sign-in** (device flow), and who you are (done; the client ID is
   Ov23ligZhSZYTUQkFRLU, in `src/GitHub.cpp`).
3. **The catalog pull request** (done, first real run 14 December 2026:
   musica-org/plugins#3): fork, one commit, branch, pull request; updates of
   an existing entry.
4. **Changing plugin.json** (done): its fields in the details, the
   permissions as boxes, and the file itself in an editor.
5. **Filling in the details of a plugin already in the catalog** from its
   entry (done: license, homepage, screenshot and the oldest Musica, unless
   set in the publisher already; its catalog version is shown too).
6. **Release builds**: Linux tarball (done, by hand), Windows zip from CI, as
   Musica's (the `windows` workflow: `cmake --install` makes a folder with
   Qt, its TLS backend and the Visual C++ runtime, started once with Qt off
   the PATH, then uploaded as `musica-plugin-publisher-windows-x64`).

## Open questions
- [ ] Remember the sign-in between sessions (in the system's keychain:
  Secret Service, Windows Credential Manager, macOS Keychain)?
- [ ] Share the GitHub part with Musica Theme Creator's "share" (themes), as
  a library both build?
