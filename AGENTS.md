# Instructions for contributors and agents

- Rollback Core is a standalone Godot GDExtension. Use CMake to build and CTest
  to run the synthetic Godot tests. Follow the build commands in README.md.
- Keep gameplay code, assets, private project references, packet captures, and
  game-specific schemas and fixtures out of this repository. Fixtures use made-up
  field names and values.
- Preserve the extension API and wire format unless the change explicitly
  versions them. Test a wire-format change with exact bytes, boundary cases, and
  the real Godot engine.
- Keep every CI job under five minutes. Set a job timeout of five minutes or
  less. Use read-only token permissions for builds and tests, pin external
  actions to commit SHAs, and verify the engine archive against its pinned hash.
- Keep the Godot C++ binding profile limited to the classes the extension and
  generated bindings use. Test Linux and Windows artifacts before changing
  supported platforms or the package layout.
- Submit changes to main through a pull request. Require one approving review and
  passing Linux, Windows, and Linux sanitizer checks.
- Changes to repository visibility, publishing, or licensing require maintainer
  approval. Preserve third-party notices in every distributed package.
