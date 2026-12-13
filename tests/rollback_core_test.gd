extends SceneTree

class State:
	extends RefCounted

	var enabled: bool
	var score: int
	var offset: Vector2
	var label: StringName
	var zero: float


class Serializer:
	extends RefCounted

	func encode(value: Variant, buffer: StreamPeerBuffer) -> void:
		buffer.put_u8(int(value) + 1)


class CallbackState:
	extends RefCounted

	var codec: Object
	var number: int:
		get:
			codec.call(&"clear")
			return 7


var failures := 0


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	for class_name_value: StringName in [&"RollbackCore", &"PackedStateCodec", &"SchemaWriter"]:
		if not ClassDB.class_exists(class_name_value):
			push_error("Native class did not load: %s" % class_name_value)
			quit(1)
			return
	check(ClassDB.class_call_static(&"RollbackCore", &"api_version") == 3, "API version")
	_test_codec()
	_test_schema()
	_test_session()
	_test_callback_and_bad_arguments()
	if failures == 0:
		print("Rollback Core tests passed")
	quit(1 if failures else 0)


func _test_codec() -> void:
	var state := State.new()
	state.enabled = true
	state.score = -65
	state.offset = Vector2(1.25, -2.5)
	state.label = &"Qé"
	var codec := ClassDB.instantiate(&"PackedStateCodec") as Object
	codec.call(&"setup", [
		[state, &"enabled", TYPE_BOOL], [state, &"score", TYPE_INT],
		[state, &"offset", TYPE_VECTOR2], [state, &"label", TYPE_STRING_NAME],
		[state, &"zero", TYPE_FLOAT],
	])
	var expected := PackedByteArray([
		5, 15, 129, 1, 0, 0, 160, 63, 0, 0, 32, 192, 3, 0, 81, 195, 169,
	])
	check(codec.call(&"pack") == expected, "packed data matches known wire bytes")
	check(codec.call(&"unpack", PackedByteArray()), "empty snapshot resets fields")
	check(not state.enabled and state.score == 0 and state.offset == Vector2.ZERO
		and state.label == &"", "empty snapshot resets values")
	check(codec.call(&"unpack", expected), "unpack accepts known wire bytes")
	check(state.enabled and state.score == -65 and state.offset == Vector2(1.25, -2.5)
		and state.label == &"Qé", "round trip restores values")

	codec.call(&"setup", [[state, &"score", TYPE_INT]])
	state.score = -9223372036854775807 - 1
	var minimum: PackedByteArray = codec.call(&"pack")
	state.score = 0
	check(codec.call(&"unpack", minimum) and state.score == -9223372036854775807 - 1,
		"zigzag supports the signed minimum")
	var malformed := PackedByteArray([1, 1])
	for i in range(10):
		malformed.append(128)
	check(not codec.call(&"unpack", malformed), "unterminated varint is refused")


func _test_schema() -> void:
	var writer := ClassDB.instantiate(&"SchemaWriter") as Object
	var dense: PackedByteArray = writer.call(&"encode_body", ["count", "tag", "custom"],
		{"count": -2, "tag": "hi", "custom": 6}, {"count": SchemaWriter.KIND_INT32, "tag": SchemaWriter.KIND_CSTRING},
		{"custom": Serializer.new()}, null, false)
	check(dense == PackedByteArray([8, 254, 255, 255, 255, 104, 105, 0, 7]),
		"dense data and script serializer match known wire bytes")

	var sparse: PackedByteArray = writer.call(&"encode_body",
		["a", "b", "c", "d", "e", "f", "g", "h"], {"a": 17, "h": 42},
		{"a": SchemaWriter.KIND_UINT8, "h": SchemaWriter.KIND_UINT8}, {}, null, true)
	check(sparse == PackedByteArray([2, 129, 1, 17, 42]),
		"sparse mask covers more than seven properties")

	var wrapped: PackedByteArray = writer.call(&"encode_body", ["a"],
		{"a": 9223372036854775807}, {"a": SchemaWriter.KIND_VARUINT_PLUS_ONE}, {}, null, false)
	check(wrapped == PackedByteArray([1, 0]), "offset varuint uses signed wrap at the limit")

	var packets: Array = writer.call(&"write_packets", 7, 7, PackedInt64Array([1, -1]),
		PackedStringArray(["", "x"]), [PackedByteArray([11]), PackedByteArray([22])])
	check(packets == [
		PackedByteArray([7, 0, 0, 0, 1, 11]), PackedByteArray([7, 0, 0, 0, 0, 120, 0, 22]),
	], "packet sizing preserves whole frames and named identifiers")


func _test_callback_and_bad_arguments() -> void:
	var codec := ClassDB.instantiate(&"PackedStateCodec") as Object
	var state := CallbackState.new()
	state.codec = codec
	codec.call(&"setup", [[state, &"number", TYPE_INT]])
	check(codec.call(&"pack") == PackedByteArray([1, 1, 14]),
		"reentrant callback cannot clear active codec")
	check(codec.call(&"field_count") == 1, "reentrant clear leaves field list intact")

	var transient := Node.new()
	codec.call(&"setup", [[transient, &"name", TYPE_STRING_NAME]])
	transient.free()
	check(codec.call(&"pack") == PackedByteArray([1, 0]), "freed object is skipped")

	var writer := ClassDB.instantiate(&"SchemaWriter") as Object
	var packets: Array = writer.call(&"write_packets", 1, 8, PackedInt64Array([1]),
		PackedStringArray(), [PackedByteArray([5])])
	check(packets.is_empty(), "argument length mismatches are refused")

	var invalid_kind: PackedByteArray = writer.call(&"encode_body", ["a", "b"],
		{"a": 1, "b": 2}, {"a": SchemaWriter.KIND_UINT8, "b": 4294967298}, {}, null, false)
	check(invalid_kind.is_empty(), "an unknown kind discards the entire body")
	var missing_serializer: PackedByteArray = writer.call(&"encode_body", ["a"],
		{"a": 1}, {}, {}, null, false)
	check(missing_serializer.is_empty(), "a missing script serializer returns no body")
	var reserved_id: Array = writer.call(&"write_packets", 1, 1, PackedInt64Array([1, 2, 0]),
		PackedStringArray(["", "", ""]), [PackedByteArray([5]), PackedByteArray([6]), PackedByteArray([7])])
	check(reserved_id.is_empty(), "ID zero discards the entire batch")
	var empty_body: Array = writer.call(&"write_packets", 1, 8, PackedInt64Array([1]),
		PackedStringArray([""]), [PackedByteArray()])
	check(empty_body.is_empty(), "an invalid encoded body produces no packets")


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
