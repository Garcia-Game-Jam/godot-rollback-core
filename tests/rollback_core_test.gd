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


func check(condition: bool, context: String) -> void:
	if not condition:
		failures += 1
		push_error("Test failed: " + context)
