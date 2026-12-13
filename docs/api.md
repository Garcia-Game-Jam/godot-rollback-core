# Godot gameplay API

A `RollbackSession` keeps typed snapshots in native history. Your game decides
what state to record and when to restore it.

## Quick start

Use one session per state stream. Declare a data-only GDScript class directly
extending `RollbackSnapshot`, with a stable string `SNAPSHOT_ID` and typed fields.
The class must be constructible without arguments.

```gdscript
class MotionSnapshot extends RollbackSnapshot:
    const SNAPSHOT_ID = "example.motion.v1"
    var position: Vector3
    var sequence: int

var history := RollbackSession.new()

func setup_history() -> Error:
    return history.configure(MotionSnapshot, 120)

func save_position(tick: int, position: Vector3) -> Error:
    var snapshot := MotionSnapshot.new()
    snapshot.position = position
    snapshot.sequence = tick
    return history.record(tick, snapshot)

func read_position(tick: int) -> MotionSnapshot:
    return history.read(tick) as MotionSnapshot
```

Configure the session once in your game and retain it across ticks.

| Method | Behavior |
|---|---|
| `configure(snapshot_script, capacity) -> Error` | Validate and cache the field layout and allocate history for the requested number of ticks. Successful reconfiguration clears history. |
| `record(tick, snapshot) -> Error` | Copy the typed field values into history. Recording the same tick again replaces its snapshot. |
| `read(tick) -> RollbackSnapshot` | Return a fresh typed copy, or `null` if the tick is missing or expired. |

The supported fields are `bool`, `int`, `float`, `Vector2`, and `Vector3`.
Keep the snapshot ID stable across builds that share the same schema and
meaning. Use a new ID for a change in meaning.

See the [transport adapter reference](transport.md) to replicate snapshots.

`RollbackSession.API_VERSION` is 4 for this interface. Integrations upgrading
from API 3 should define a `RollbackSnapshot` for each state stream and adopt the
typed session on both peers. API 3 packets and the typed session's packets use
different wire formats.

The manifest declares Godot 4.5 as its minimum. CI uses Godot 4.6.3. Prebuilt
binaries rely on Godot and the platform's standard system libraries. See the
[build instructions](../CONTRIBUTING.md#build-and-test-the-library) for source builds.
