// Host test for include/session/modulation_merge.h, with the real saveloadlib (no firmware needed).
// How to run it: test/README.

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include "saveload_settings.h"
#include "session/modulation_merge.h"

static constexpr int setting_total = 6;

struct Lane : public SHDynamic<0, setting_total> {
	int values[setting_total] = {};
	const char* labels[setting_total] = {"a", "b", "c", "d", "e", "f"};

	Lane() {
		this->set_path_segment("lane");
	}
	void setup_saveable_settings() override {
		for (int index = 0; index < setting_total; ++index) {
			int* value = &this->values[index];
			this->register_setting(new LSaveableSetting<int>(
				this->labels[index],
				"Test",
				value,
				[value](int v) { *value = v; },
				[value]() -> int { return *value; }
			), SL_SCOPE_SCENE);
		}
	}
	void set_all(int first) {
		for (int index = 0; index < setting_total; ++index)
			this->values[index] = first + index;
	}
};

static Lane lane;

static bool in_labels(SaveableSettingBase* setting, void* labels) {
	return strchr(static_cast<const char*>(labels), setting->label[0]) != nullptr;
}

static bool not_in_labels(SaveableSettingBase* setting, void* labels) {
	return !in_labels(setting, labels);
}

// The settings named in `on_top` keep the project's value (10 + index), the rest take the live one
// (20 + index), and they're all still in the project's order.
static void check(const char* on_top_labels) {
	void* labels = const_cast<char*>(on_top_labels);
	SL_SnapshotSet project;
	SL_SnapshotSet on_top;
	SL_SnapshotSet live;
	SL_SnapshotSet result;

	lane.set_all(10);
	assert(project.capture_host(&lane, SL_SCOPE_SCENE));
	assert(project.count == setting_total);
	lane.set_all(20);
	assert(on_top.capture_host(&lane, SL_SCOPE_SCENE, in_labels, labels));
	assert(live.capture_host(&lane, SL_SCOPE_SCENE, not_in_labels, labels));
	assert(merge_project_modulation(result, project, on_top, live));

	assert(result.count == project.count);
	for (size_t index = 0; index < result.count; ++index) {
		assert(result.entries[index].owner == project.entries[index].owner);
		assert(result.entries[index].setting == project.entries[index].setting);
	}

	assert(result.apply_strict());
	for (int index = 0; index < setting_total; ++index) {
		int expected = 20 + index;
		if (strchr(on_top_labels, lane.labels[index][0]) != nullptr)
			expected = 10 + index;
		assert(lane.values[index] == expected);
	}
}

// capture_changed() finds the settings that differ from the project, with their live values, the same
// as capturing everything and comparing.
static void check_changed(const char* changed_labels) {
	SL_SnapshotSet project;
	SL_SnapshotSet live;
	SL_SnapshotSet expected;
	SL_SnapshotSet changed;

	lane.set_all(10);
	assert(project.capture_host(&lane, SL_SCOPE_SCENE));
	for (int index = 0; index < setting_total; ++index) {
		if (strchr(changed_labels, lane.labels[index][0]) != nullptr)
			lane.values[index] = 50 + index;
	}
	assert(live.capture_host(&lane, SL_SCOPE_SCENE));
	assert(expected.replace_with_diff(project, live));
	assert(changed.capture_changed(project));

	assert(changed.count == strlen(changed_labels));
	assert(changed.count == expected.count);
	for (size_t index = 0; index < changed.count; ++index) {
		assert(changed.entries[index].owner == expected.entries[index].owner);
		assert(changed.entries[index].setting == expected.entries[index].setting);
		assert(changed.entries[index].size == expected.entries[index].size);
		assert(memcmp(changed.entries[index].bytes, expected.entries[index].bytes, changed.entries[index].size) == 0);
	}
}

// A scene starts with Record off, as apply_scene() does it: tweaks go back to the project's values,
// and what the scene stored goes on top.
static void check_scene_start() {
	SL_SnapshotSet project;
	SL_SnapshotSet scene;
	SL_SnapshotSet changed;
	SL_SnapshotSet moves;

	lane.set_all(10);
	assert(project.capture_host(&lane, SL_SCOPE_SCENE));
	lane.values[1] = 70;
	assert(scene.capture_changed(project));		// stored in the scene: b = 70

	lane.set_all(10);
	lane.values[0] = 90;		// tweaks not stored anywhere
	lane.values[1] = 91;
	lane.values[4] = 94;

	// a scene with nothing stored
	assert(changed.capture_changed(project));
	assert(moves.replace_with_transition(project, &changed, nullptr));
	assert(moves.count == 3);
	assert(moves.apply_strict());
	for (int index = 0; index < setting_total; ++index)
		assert(lane.values[index] == 10 + index);

	// the scene that stored b, after another tweak
	lane.values[4] = 94;
	assert(changed.capture_changed(project));
	assert(moves.replace_with_transition(project, &changed, &scene));
	assert(moves.apply_strict());
	for (int index = 0; index < setting_total; ++index) {
		int expected = 10 + index;
		if (index == 1)
			expected = 70;
		assert(lane.values[index] == expected);
	}
}

int main() {
	lane.setup_saveable_settings();
	check_scene_start();
	check_changed("");
	check_changed("a");
	check_changed("f");
	check_changed("bde");
	check_changed("abcdef");
	check("");			// no scene has changed anything
	check("a");
	check("f");
	check("c");
	check("bd");
	check("abf");
	check("def");
	check("abcdef");
	printf("modulation_merge_test: all passed\n");
	return 0;
}
