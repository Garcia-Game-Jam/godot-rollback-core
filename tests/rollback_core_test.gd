extends SceneTree

var failures := 0


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var args := OS.get_cmdline_user_args()
	check(args.size() == 1 and RollbackSession.api_version() == args[0],
		"Godot API reports the release version declared in VERSION")
	for old_class: StringName in [&"RollbackCore", &"PackedStateCodec", &"SchemaWriter"]:
		check(not ClassDB.class_exists(old_class), "legacy class is not registered")
	_test_session()
	if failures == 0:
		print("Rollback Core tests passed")
	quit(1 if failures else 0)


class MotionSnapshot:
	extends RollbackSnapshot

	var airborne: bool
	var position: Vector3
	var sequence: int


class OtherSnapshot:
	extends RollbackSnapshot

	var airborne: bool
	var position: Vector3
	var sequence: int


class VariableSnapshot:
	extends RollbackSnapshot

	var label: String


func _test_session() -> void:
	var packets: Array[PackedByteArray] = []
	var local := RollbackSession.new()
	var remote := RollbackSession.new()
	var incompatible := RollbackSession.new()
	check(local.configure(MotionSnapshot, 2, func(bytes: PackedByteArray): packets.append(bytes), 255) == OK,
		"configure reflected motion schema")
	check(remote.configure(MotionSnapshot, 2, Callable(), 255) == OK, "configure receiver")
	check(incompatible.configure(MotionSnapshot, 2, Callable(), 0) == OK, "configure different stream")
	check(remote.configure(MotionSnapshot, 2, Callable(), 256) == ERR_INVALID_PARAMETER,
		"stream ID must fit in one byte")
	check(remote.configure(MotionSnapshot, 2, Callable(), -1) == ERR_INVALID_PARAMETER,
		"negative stream IDs are refused")
	check(remote.configure(VariableSnapshot, 2) == ERR_INVALID_DATA,
		"variable-width fields are refused without replacing the current session")

	var sample := MotionSnapshot.new()
	sample.position = Vector3(1, 2, 3)
	sample.sequence = -99
	sample.airborne = true
	check(local.record(4, sample) == OK, "record typed snapshot")
	check(packets.is_empty(), "record does not send")
	sample.sequence = 55
	var saved := local.read(4) as MotionSnapshot
	check(saved != null and saved.sequence == -99 and saved.position == Vector3(1, 2, 3)
		and saved.airborne, "history owns a typed copy")
	if saved != null:
		saved.sequence = 3
		_check_sequence(local, 4, -99, "read returns a copy")
	check(local.send(4) == OK and packets.size() == 1, "transport gets one native packet")
	if packets.size() != 1:
		return
	var packet := packets[0]
	# Header, bool, three little-endian float32s, then signed int64 -99.
	var wire_fixture := PackedByteArray([
		255, 4, 0, 0, 0, 0, 0, 0, 0,
		1, 0, 0, 128, 63, 0, 0, 0, 64, 0, 0, 64, 64,
		157, 255, 255, 255, 255, 255, 255, 255,
	])
	check(packet == wire_fixture, "encoder matches the exact 30-byte wire layout")
	check(remote.receive(wire_fixture) == OK, "receiver accepts independently specified wire bytes")
	_check_sequence(remote, 4, -99, "receiver restores values")
	check(incompatible.receive(packet) == ERR_INVALID_DATA, "same layout routed to another stream is refused")
	check(remote.receive(packet.slice(0, packet.size() - 1)) == ERR_INVALID_DATA, "truncation is refused")
	var invalid := wire_fixture.duplicate()
	invalid[9] = 2
	check(remote.receive(invalid) == ERR_INVALID_DATA, "noncanonical bool is refused")
	invalid = wire_fixture.duplicate()
	invalid[0] = 0
	check(remote.receive(invalid) == ERR_INVALID_DATA, "wrong stream cannot overwrite an occupied slot")
	invalid = wire_fixture.duplicate()
	invalid[8] = 128
	check(remote.receive(invalid) == ERR_INVALID_DATA, "out-of-range tick is refused")
	_check_sequence(remote, 4, -99, "invalid input leaves history intact")

	check(remote.record(6, sample) == OK, "receiver advances its history window")
	check(remote.receive(wire_fixture) == ERR_INVALID_DATA, "delayed packet cannot evict a newer tick")
	_check_sequence(remote, 6, 55, "delayed input preserves the occupied slot")
	check(local.record(6, sample) == OK and local.read(4) == null, "ring expires old ticks")
	check(local.record(4, sample) == ERR_INVALID_PARAMETER, "stale tick cannot overwrite the ring")
	check(local.record(5, sample) == OK and local.record(5, sample) == OK, "in-window replay may overwrite")
	check(local.record(5, OtherSnapshot.new()) == ERR_INVALID_PARAMETER, "wrong type is refused")
	check(local.send(4) == ERR_DOES_NOT_EXIST, "expired tick cannot send")


func _check_sequence(session: RollbackSession, tick: int, expected: int, context: String) -> void:
	var value := session.read(tick) as MotionSnapshot
	check(value != null and value.sequence == expected, context)


func check(condition: bool, context: String) -> void:
	if not condition:
		failures += 1
		push_error("Test failed: " + context)
