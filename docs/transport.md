# Godot transport adapter

This reference is for the code that connects a rollback session to a game’s
network layer. The [gameplay API](api.md) handles typed local history.

Configure replication with
`configure(snapshot_script, capacity, transport: Callable, stream_id: int) -> Error`.
The callback accepts one `PackedByteArray` and can return an `Error`. Stream IDs
range from 0 to 255 and default to 0. Use the same ID for the stream on both
peers. The receiving session checks that the ID matches.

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
A 9-byte header stores the stream ID in byte 0 and the unsigned 64-bit tick
in bytes 1–8. The field widths in bytes are bool 1, int and float 8 each,
Vector2 8, and Vector3 12. Peers must use matching game schemas and library
versions. The session checks the stream ID, packet length, tick, and boolean
values. Peer authentication belongs to the transport.
