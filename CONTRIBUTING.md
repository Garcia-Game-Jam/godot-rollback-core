# Contributing to Godot Rollback Core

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

Set the release version in `VERSION` and merge it to `main`. Tag the tested
commit with that version prefixed by `v`. For example, `VERSION` of `0.2.0-rc.1`
requires tag `v0.2.0-rc.1`. CI rejects a mismatched tag before publishing. The
same version is returned by `RollbackSession.api_version()` in Godot.

See [AGENTS.md](AGENTS.md) for contributor rules and [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for licensing.
