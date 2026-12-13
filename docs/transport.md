# Godot transport adapter

This reference is for the code that connects a rollback session to a game’s
network layer. The [gameplay API](api.md) handles typed local history.

Pass an optional third argument to
`configure(snapshot_script, capacity, transport: Callable) -> Error`.
The callback accepts one `PackedByteArray` and can return an `Error`.

| Method | Behavior |
|---|---|
| `send(tick) -> Error` | Encode the stored tick through the configured callback. The game's replication policy decides when to call it. |
| `receive(packet: PackedByteArray) -> Error` | Validate an incoming snapshot before storing it under its tick. Any error leaves history unchanged. |

The adapter owns peer routing, authority checks, and packet delivery. Each
session represents one state stream. Route packets to their session before
calling `receive()`, and keep adapter calls on the Godot main thread. The
callback should avoid re-entering the same session.

## Wire compatibility

The current format encodes fixed-width fields in name order using little endian.
A 16-byte header stores a layout fingerprint and tick. The field widths in bytes
are bool 1, int and float 8 each, Vector2 8, and Vector3 12. The fingerprint
checks schema compatibility. Peer authentication belongs to the transport.
