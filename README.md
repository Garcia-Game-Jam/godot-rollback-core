# Godot Rollback Core

A C++ GDExtension for packing rollback state, encoding snapshots, and assembling network packets in Godot. Your game supplies the field schema, simulation, and networking. The extension exposes three Godot classes and can be used alongside a script implementation.

## Install in a Godot project

1. Choose a version from [Releases](https://github.com/Garcia-Game-Jam/godot-rollback-core/releases). Download the ZIP for each target platform and verify it against the release's `SHA256SUMS`.
2. Extract `addons/rollback_core/` into your project. On a shared checkout that exports to both platforms, combine the two binary directories and retain the entries for each target in the `.gdextension` manifest. Carry the license and third-party notices with redistributed binaries.
3. Reopen the project and follow the [Godot API quick start](docs/api.md#typed-rollback-session).

## Build and test the library

Use CMake 3.22 or newer, Python 3 for godot-cpp’s binding generator, and a C++17 compiler. CI targets x86_64 Windows and Linux and arm64 macOS on Apple Silicon. CI tests with Godot 4.6.3.

```sh
git submodule update --init
cmake -P cmake/fetch_godot.cmake
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_debug
cmake --build build/debug --config Release
ctest --test-dir build/debug -C Release --output-on-failure --no-tests=error
```

Use `-DROLLBACK_GODOT_EXECUTABLE=/path/to/godot` to test with an installed engine. `CMAKE_BUILD_TYPE` controls compiler optimization for single-configuration generators. `GODOTCPP_TARGET` selects the Godot binary flavor. To build the release flavor, use a separate build directory and set `-DGODOTCPP_TARGET=template_release`. Run `cmake --install <build-dir> --config Release --prefix dist` for each flavor to assemble a package.

## CI and releases

CI builds and tests both Godot binary flavors on Windows, Linux, and Apple Silicon macOS, checks the package contents, and runs the Linux debug library under UndefinedBehaviorSanitizer. Each job has a five-minute timeout.

Maintainers tag a tested commit on `main` as `vMAJOR.MINOR.PATCH` or use a prerelease suffix such as `-rc.1`. CI rebuilds from the tag, verifies the packages, and publishes platform ZIPs and their checksums.

See [AGENTS.md](AGENTS.md) for contributor rules and [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for licensing.
