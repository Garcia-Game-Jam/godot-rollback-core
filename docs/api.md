# Godot API contract

Godot loads the GDExtension from `addons/rollback_core/rollback_core.gdextension`.
The game owns simulation, tick scheduling, rollback history, transport, and the
list of fields to retain. The extension handles packing, restoring, snapshot
encoding, and packet assembly.

## Version and loading

`RollbackCore.api_version() -> int` currently returns **3**. Check that
`ClassDB.class_exists(&"RollbackCore")` is true and the API version matches the
integration before instantiating the native classes. A project that supports
running without the addon can then select its script implementation. The API
version describes the script interface. It does not identify the caller's schema
or negotiate compatibility with a remote peer.

`RollbackCore.ping(int) -> int` and `echo(PackedByteArray) -> PackedByteArray`
are diagnostics for checking the extension and measuring call overhead.

## PackedStateCodec

| Method | Contract |
|---|---|
| `setup(fields: Array) -> void` | Replace the field table. Each entry is `[object, property, Variant.Type]`. The order is part of the binary format. |
| `field_count() -> int` | Return the number of registered entries. Malformed rows and objects already freed are skipped during setup. |
| `pack() -> PackedByteArray` | Read the registered properties and write a sparse snapshot. |
| `unpack(bytes: PackedByteArray) -> bool` | Apply the snapshot. Empty input resets supported fields to their zero values. False indicates rejected data and can follow partial application. |
| `clear() -> void` | Forget the field table and release the instance's scratch storage. |

Use the same field order, property types, and schema on producer and consumer.
The count byte is a format hint. It cannot validate a schema. Supported types
are bool, int, float, Vector2, Vector3, Color, String, and StringName. Strings
must fit in 65,535 UTF-8 bytes. The codec keeps object IDs, so it does not keep
registered objects alive. Keep the objects alive while you need their state.
Use trusted snapshots. Restore is not transactional, and serialized writes can
call a property's setter.

## SchemaWriter

- `encode_body(properties, values, kinds, serializers, fallback, sparse) -> PackedByteArray`
  takes an ordered array of property keys and dictionaries keyed by those same
  identifiers. A sparse snapshot includes keys present in `values`. A dense
  snapshot sends every listed field, so supply a value for every key.
- `write_packets(tick, max_size, ids, names, bodies) -> Array[PackedByteArray]`
  takes equally sized ID, name, and encoded-body lists in wire order. Use the
  name field for a negative ID. The size limit is a batching target. An
  individual frame that exceeds it is sent on its own.

The numeric wire kinds are defined in [schema_writer.h](../src/schema_writer.h).
Kind 0 uses the matching script serializer or fallback, whose method is
`encode(value, buffer: StreamPeerBuffer)`. This is a specific wire encoding.
The caller needs a matching protocol and decoder. The writer can run without
netfox installed, but its format was designed to match the corresponding
netfox encoding.

Use each codec or writer instance on the Godot main thread. Avoid re-entering
the same instance from a property or serializer callback.

## Dependencies

The compiled addon needs a compatible Godot 4.x runtime and the platform's
standard system libraries. The manifest declares Godot 4.5 as its minimum
version. CI runs the integration tests with Godot 4.6.3. The addon does not load
netfox, a transport plugin, or a separate scripting runtime.

Building from source requires CMake, a C++17 compiler, and the pinned public
godot-cpp submodule. Its binding generator uses Python 3. CTest runs the
standalone Godot fixtures. None of those build tools are needed to install a
compiled package.
