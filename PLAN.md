# Plan: Musica Plugin Publisher

A separate program that publishes a [Musica](https://github.com/musica-org/musica)
plugin to the [plugin catalog](https://github.com/musica-org/plugins), so
people find it in Musica's **get new plugins** page, without knowing how the
catalog works: **Musica Plugin Publisher** (`musica-plugin-publisher`).

What publishing a plugin takes, by hand (the catalog's README): pack the
plugin's folder as `<id>.zip`, put the zip in a GitHub release, write
`entries/<id>.json` with the zip's sha256 and the plugin's version, api and
permissions, fork the catalog and open a pull request. The publisher does all
of it from one window.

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
- **The plugin's code goes to a repository of yours**: a new public
  `musica-plugin-<id>` (created for you), or one you already have. The
  release (`v<version>`, with `<id>.zip`) is made there, and the catalog
  entry points at it.
- **The same checks as the catalog**, before anything is sent: the
  catalog's CI (`tools/check.py`) must pass on what the publisher sends.

## What it does
1. **Pick a plugin**: one of Musica's plugins folder, or any folder.
2. **Check it**: `plugin.json` (id, name, author, description, version, api,
   permissions), `main.lua` there, every `.lua` file compiles, no links,
   nothing hidden (`.git`, `.DS_Store` are left out of the zip), size limits
   (5 MB zipped, 20 MB unpacked). Problems block publishing; warnings don't.
3. **Catalog details**: license (SPDX id), homepage, screenshot (optional),
   the oldest Musica it works with. Remembered per plugin.
4. **Sign in with GitHub.**
5. **Publish**: create or pick the repository, commit the plugin's files,
   make the release with the zip, fork the catalog, write the entry, open the
   pull request, and show its link.
6. **Update**: a plugin already in the catalog (read from its published
   `index.json`) is offered as an update: its details are filled in, the
   version must go up, and the pull request changes the entry.

## Steps
1. **The window and the zip** (done): skeleton (Musica's look), pick a plugin, the
   checks, catalog details, "save zip" with its sha256 and the entry it
   would send. Useful on its own for publishing by hand.
2. **GitHub sign-in** (device flow), and who you are (done; the client ID is
   Ov23ligZhSZYTUQkFRLU, in `src/GitHub.cpp`).
3. **Repository and release**: create or pick the repository, commit the
   files (Git data API: one commit), make the release, upload the zip.
4. **The catalog pull request**: fork, branch, entry, pull request; updates
   of an existing entry.
5. **Release builds**: Linux tarball, Windows zip from CI, as Musica's.

## Open questions
- [ ] Remember the sign-in between sessions (in the system's keychain:
  Secret Service, Windows Credential Manager, macOS Keychain)?
- [ ] Share the GitHub part with Musica Theme Creator's "share" (themes), as
  a library both build?
