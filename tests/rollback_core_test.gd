extends SceneTree

var failures := 0


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	check(RollbackSession.API_VERSION == 4, "typed API version")
	for old_class: StringName in [&"RollbackCore", &"PackedStateCodec", &"SchemaWriter"]:
		check(not ClassDB.class_exists(old_class), "legacy class is not registered")
	_test_session()
	if failures == 0:
		print("Rollback Core tests passed")
	quit(1 if failures else 0)


class MotionSnapshot:
	extends RollbackSnapshot

	const SNAPSHOT_ID = "sample.motion.v1"
	var airborne: bool
	var position: Vector3
	var sequence: int


class OtherSnapshot:
	extends RollbackSnapshot

	const SNAPSHOT_ID = "sample.other.v1"
	var airborne: bool
	var position: Vector3
	var sequence: int


class VariableSnapshot:
	extends RollbackSnapshot

	const SNAPSHOT_ID = "sample.variable.v1"
	var label: String


func _test_session() -> void:
	var packets: Array[PackedByteArray] = []
	var local := RollbackSession.new()
	var remote := RollbackSession.new()
	var incompatible := RollbackSession.new()
	check(local.configure(MotionSnapshot, 2, func(bytes: PackedByteArray): packets.append(bytes)) == OK,
		"configure reflected motion schema")
	check(remote.configure(MotionSnapshot, 2) == OK, "configure receiver")
	check(incompatible.configure(OtherSnapshot, 2) == OK, "configure different schema")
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
	check(packet.size() == 37, "packet size is 16 header bytes and 21 fixed-width field bytes")
	check(remote.receive(packet) == OK, "receive validated packet into history")
	_check_sequence(remote, 4, -99, "receiver restores values")
	check(incompatible.receive(packet) == ERR_INVALID_DATA, "same layout with another ID is refused")
	check(remote.receive(packet.slice(0, packet.size() - 1)) == ERR_INVALID_DATA, "truncation is refused")
	var invalid := packet.duplicate()
	invalid[16] = 2
	check(remote.receive(invalid) == ERR_INVALID_DATA, "noncanonical bool is refused")
	_check_sequence(remote, 4, -99, "invalid input leaves history intact")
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
