# Musica Plugin Publisher

Publish a [Musica](https://github.com/musica-org/musica) plugin to the
[plugin catalog](https://github.com/musica-org/plugins), so people find it
in Musica's **get new plugins** page. Work in progress: see [PLAN.md](PLAN.md).

What it does: pick a plugin (from Musica's plugins folder, or any folder),
see whether the catalog will take it (`plugin.json`, Lua errors, links,
sizes), change its `plugin.json` (each field, or the whole file), fill in
the catalog details, sign in with GitHub, and publish: it
opens a pull request in the catalog with the plugin's files and its entry,
from your fork of it. Publishing again updates that pull request.

## Download
Windows: every push to `main` builds a zip that runs on its own, with Qt
inside. Open the latest run of the
[windows workflow](https://github.com/musica-org/plugin-publisher/actions/workflows/windows.yml),
download `musica-plugin-publisher-windows-x64` from its "Artifacts", unzip
it anywhere and run `bin\musica-plugin-publisher.exe`.

## Build
Musica is a git submodule, so clone with it:

```sh
git clone --recurse-submodules https://github.com/musica-org/plugin-publisher.git
```

Then, with Qt 6.5 or newer (Quick, Svg, Widgets and Network), CMake, Ninja
and a C compiler:

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/musica-plugin-publisher
```

To build against a Musica checkout with changes that aren't pushed yet, add
`-DMUSICA_SOURCE_DIR=/path/to/musica` to the first command.

On Windows (and macOS), `cmake --install build --prefix <absolute path>`
makes a folder that runs on its own, with Qt's libraries and plugins in it.

## License
MIT, like Musica: see [LICENSE](LICENSE).
