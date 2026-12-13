# Godot Rollback Core

A native Godot addon for recording typed rollback snapshots, restoring them by tick,
and sending them through your game's transport. C++ handles the snapshot layout,
history storage, and serialization. Your game supplies the state and runs the
simulation.

## Install

Download a [release](https://github.com/Garcia-Game-Jam/godot-rollback-core/releases)
for your target platform, verify the ZIP against `SHA256SUMS`, and copy
`addons/rollback_core/` into your Godot project. Reopen the project to load the
extension. For multiple target platforms, merge the binaries and manifest entries.

## Use

Define a typed `RollbackSnapshot`, configure one `RollbackSession` per stream,
then call `record()` and `read()` as the simulation advances.

```gdscript
class MotionSnapshot extends RollbackSnapshot:
    const SNAPSHOT_ID = "example.motion.v1"
    var position: Vector3

var history := RollbackSession.new()

func setup_history() -> Error:
    return history.configure(MotionSnapshot, 120)
```

Pass a `MotionSnapshot` to `history.record(tick, snapshot)`. Call
`history.read(tick)` to get a copy of the state recorded at that tick.
See the [gameplay API](docs/api.md) and the [transport adapter](docs/transport.md)
for details.

[Contributing](CONTRIBUTING.md) · [MIT license](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
