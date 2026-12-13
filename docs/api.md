# Godot API contract

Rollback Core packs and restores game-owned state and encodes outgoing snapshots.
The host game owns field definitions, simulation, tick scheduling, history,
transport, and the receiving decoder.

## Typed rollback session

Use one session per state stream. Declare a data-only GDScript class directly
extending `RollbackSnapshot`. Give it a stable `SNAPSHOT_ID` string and typed
fields. The class must be constructible without arguments.

```gdscript
class MotionSnapshot extends RollbackSnapshot:
    const SNAPSHOT_ID = "example.motion.v1"
    var position: Vector3
    var sequence: int

var history := RollbackSession.new()

func configure_history(outbound: Callable) -> Error:
    return history.configure(MotionSnapshot, 120, outbound)
```

- `configure(snapshot_script, capacity, transport = Callable()) -> Error` caches
  the reflected layout and allocates history storage. A transport callback takes
  one `PackedByteArray`; it can return an `Error`.
- `record(tick, snapshot) -> Error` copies field values into a native ring slot.
  Re-recording a tick in the retained window replaces that slot.
- `read(tick) -> RollbackSnapshot` returns a fresh typed copy or `null` if that
  tick is missing or expired.
- `send(tick) -> Error` passes an encoded snapshot to the configured adapter.
  Recording is local. The game decides when to send and which peers receive it.
- `receive(packet) -> Error` validates the snapshot before storing it under its
  tick. The game routes packets to the correct stream and enforces peer authority.

The first format supports bool (1 byte), int and float (8 each), Vector2 (8),
and Vector3 (12). Fields are ordered by name and encoded in little endian. The
packet adds a 16-byte header containing a layout fingerprint and tick. Use a new
snapshot ID for a semantic change. The layout fingerprint detects incompatibility;
transport authentication remains the host game's responsibility. C++ reuses its
history slots and encode scratch space. `read()` creates an object and `send()`
copies bytes across the adapter boundary.

## Existing codec and writer APIs

### Optional loading and version check

Godot registers the classes when it loads the addon's `.gdextension` manifest.
Check API version 3 before creating a codec. Keep one codec per field table and
reuse it across snapshots.

```gdscript
func make_position_codec(body: Node2D) -> Object:
    if not ClassDB.class_exists(&"RollbackCore"):
        return null
    if ClassDB.class_call_static(&"RollbackCore", &"api_version") != 3:
        return null
    var codec := ClassDB.instantiate(&"PackedStateCodec") as Object
    codec.call(&"setup", [[body, &"position", TYPE_VECTOR2]])
    return codec
```

With a valid codec, call `pack()` to save bytes and `unpack(data)` to restore
them. Check the returned bool before continuing simulation. The API version
identifies the local extension interface. The game manages schema compatibility
between peers.

## PackedStateCodec

| Method | Behavior |
|---|---|
| `setup(fields: Array) -> void` | Replace the table with ordered `[object, property, Variant.Type]` rows. Invalid row shapes and dead objects are logged and skipped. |
| `field_count() -> int` | Return the number of registered rows. Compare it with the input size when setup must accept every row. |
| `pack() -> PackedByteArray` | Read the registered properties into a sparse snapshot. |
| `unpack(data: PackedByteArray) -> bool` | Apply a snapshot. Empty input resets supported fields to zero values. False can follow partial application. |
| `clear() -> void` | Release the field table and scratch storage. |

Use identical field order and types to read and write a snapshot. The supported
types are bool, int, float, Vector2, Vector3, Color, String, and StringName.
String values must fit in 65,535 UTF-8 bytes. The codec stores object IDs.
Keep the objects alive while you need their state.

Use trusted snapshots and keep a recovery path for a failed restore. Setters run
during restore, so earlier writes and their side effects may already have
occurred when a malformed value is detected.

## SchemaWriter

Use this encoder when the receiver implements the matching snapshot protocol.
Its wire layout is compatible with the corresponding netfox encoding. A netfox
installation is optional.

- `encode_body(properties, values, kinds, serializers, fallback, sparse) -> PackedByteArray`
  takes ordered property keys. The dictionaries use those same keys. Provide a
  value for each key in dense mode. Sparse mode includes keys present in
  `values`. Use `SchemaWriter.KIND_*` constants such as `KIND_INT32` and
  `KIND_BYTES`. Omitting a kind selects `KIND_SCRIPT`, which calls
  `encode(value, buffer: StreamPeerBuffer)` on the per-key serializer or the
  fallback. An unknown kind or missing serializer returns empty bytes.
- `write_packets(tick, max_size, ids, names, bodies) -> Array[PackedByteArray]`
  takes equally sized ID, name, and nonempty encoded-body lists. Use positive IDs
  for registered subjects or negative IDs for names. Zero is reserved on the
  wire. The tick is written as an unsigned 32-bit value. A nonpositive
  `max_size` disables batching by size. A single oversized frame is sent on
  its own. Invalid lists, ID zero, or an empty body return no packets.

Use each codec or writer instance on the Godot main thread. Keep property and
serializer callbacks from re-entering the active instance.
`RollbackCore.ping()` and `echo()` are diagnostics.

## Compatibility

The manifest declares Godot 4.5 as its minimum. CI exercises Godot 4.6.3.
Prebuilt binaries use Godot and the platform's standard system libraries.
See the [build instructions](../README.md#build-and-test-the-library) for source
build dependencies.
