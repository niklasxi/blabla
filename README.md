# blabla

Install C++ libraries in a macOS project and use their headers immediately. blabla creates a CMake project, resolves packages through a public registry, and links their CMake targets into your executable.

## Why I built blabla

I like writing C++. Installing a library and then digging through its docs to figure out what to put in `target_link_libraries` sucks. I wanted to type `blabla install raylib`, add `#include <raylib.h>`, and open a window. I built blabla so anyone can get that same experience with a library they publish.

## Install

### Homebrew

```sh
brew install niklasxi/tap/blabla
```

Homebrew installs CMake alongside blabla. To compile C++ projects, install the Xcode Command Line Tools with `xcode-select --install` if needed.

### Manual installation

For a manual install, make sure CMake 3.24 or newer is on your PATH.

Download the universal macOS binary (Apple silicon and Intel, macOS 13+) into a temporary directory, verify the release checksum, and install it for your account:

```sh
release_dir=$(mktemp -d)
(
  set -e
  cd "$release_dir"
  base=https://github.com/niklasxi/blabla/releases/download/v0.1.0
  curl -fsSLO "$base/blabla-macos-universal.tar.gz"
  curl -fsSLO "$base/SHA256SUMS"
  shasum -a 256 -c SHA256SUMS
  tar -xzf blabla-macos-universal.tar.gz
  mkdir -p "$HOME/.local/bin"
  install -m 755 blabla-macos-universal/blabla "$HOME/.local/bin/blabla"
)
export PATH="$HOME/.local/bin:$PATH"
blabla --version
```

The release is ad-hoc signed. You can also build from source:

```sh
git clone https://github.com/niklasxi/blabla.git
cmake -S blabla -B blabla/build -DCMAKE_BUILD_TYPE=Release
cmake --build blabla/build --parallel
cmake --install blabla/build --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
```

Add the `export` line to your shell profile to keep the command on your PATH.

## Create a project

```sh
blabla init my-game
cd my-game
blabla install raylib
```

Put this in `src/main.cpp` and run `blabla run`:

```cpp
#include <raylib.h>

int main() {
    InitWindow(640, 360, "My first blabla project");
    SetTargetFPS(60);
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground(RAYWHITE);
        DrawText("Hello from raylib!", 32, 48, 28, BLACK);
        EndDrawing();
    }
    CloseWindow();
}
```

## Commands

| Command | Behavior |
| --- | --- |
| `blabla init <name>` | Create a C++17 executable, starter source, manifest, and editable CMake project. |
| `blabla install <package>...` | Resolve the latest registered numeric version for each new dependency and configure the project. Repeated installs keep the existing pin. |
| `blabla install fmt@12.2.0` | Select an exact registered version. |
| `blabla build` | Restore dependencies, compile the executable, and print its path. |
| `blabla run -- arg1 "two words"` | Build and run with the given arguments and return the program's exit status. |

Run install, build, and run from the project directory or a subdirectory. Commit `src/`, `CMakeLists.txt`, and `blabla.toml`. Each direct dependency records its release and registry commit. Transitive recipes resolve at that same commit. A fresh checkout regenerates its build files with `blabla build`. Install commits the new manifest after CMake configuration succeeds.

## Packages and publishing

The [public registry](https://github.com/niklasxi/blabla-registry) includes raylib, GLFW, FTXUI, fmt, Eigen, SDK libpcap, and namespaced source libraries. For example:

```sh
blabla install fmt eigen libpcap niklasxi/greeting neargye/magic-enum
```

Publish your library by submitting a versioned TOML file to the registry. A source recipe specifies the archive URL, SHA-256, public CMake targets, and optional dependencies. After merge, anyone can install it by name using the existing CLI. See the [publishing guide](https://github.com/niklasxi/blabla-registry#publish-your-c-library) and [sample library](examples/greeting).

blabla bootstraps a pinned vcpkg checkout for vcpkg-backed packages. The first install downloads and compiles any uncached ports. SDK packages use the macOS SDK, and source packages use their upstream CMake projects. The CLI currently targets one executable per project and resolves exact versions. Installing an unregistered port requires a registry entry.

## Development

Use `BLABLA_REGISTRY` to test a committed local Git registry or an HTTPS fork. `BLABLA_CACHE` overrides the default `~/Library/Caches/blabla` directory. If set, `VCPKG_ROOT` must point to a bootstrapped checkout at the registry recipe's exact baseline.

With the built CLI on PATH, run `tests/smoke.sh` for the registry integration test. Set `BLABLA_TEST_WINDOW=1` to include opening and drawing a raylib window.
