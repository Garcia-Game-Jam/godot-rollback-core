#pragma once

// Marks a class busy while one of its loops runs. A loop that reads a property, calls a
// serializer or sets a value runs GDScript, and that GDScript may call back into the same
// object; a nested call would resize the vectors the outer loop is indexing. Each public
// method takes the guard first and refuses (with an error) while another holds it.
class ReentryGuard {
	bool &busy;

public:
	const bool entered;

	explicit ReentryGuard(bool &p_busy) :
			busy(p_busy), entered(!p_busy) {
		if (entered) {
			busy = true;
		}
	}
	~ReentryGuard() {
		if (entered) {
			busy = false;
		}
	}
	ReentryGuard(const ReentryGuard &) = delete;
	ReentryGuard &operator=(const ReentryGuard &) = delete;
};
