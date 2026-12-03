#include "Config.h"

#if defined(ENABLE_SCREEN) && defined(ENABLE_SESSION)

#include <stdio.h>

#include "mymenu/menu_session.h"
#include "mymenu.h"
#include "menuitems_lambda.h"
#include "menuitems_lambda_selector.h"

#include "session/session_lanes.h"
#include "behaviours/behaviour_base.h"

// Session page: choose which behaviour sits on each lane, and which lane is selected.
void setup_menu_session() {
	menu->add_page("Session", C_WHITE, true, "Project");

	menu->add(new LambdaNumberControl<int>(
		"Selected lane",
		[](int lane) { session_lanes.select(static_cast<uint8_t>(lane - 1)); },
		[]() -> int { return session_lanes.selected() + 1; },
		nullptr,
		1,
		SessionLanes::lane_count,
		true,
		true
	));

	static char lane_labels[SessionLanes::lane_count][8];
	for (uint8_t lane = 0; lane < SessionLanes::lane_count; ++lane) {
		snprintf(lane_labels[lane], sizeof(lane_labels[lane]), "Lane %u", static_cast<unsigned>(lane + 1));

		auto* selector = new LambdaSelectorControl<int8_t>(
			lane_labels[lane],
			[lane](int8_t candidate_index) { session_lanes.assign(lane, candidate_index); },
			[lane]() -> int8_t { return session_lanes.assigned_candidate(lane); },
			nullptr,
			true
		);
		selector->add_available_value(SessionLanes::no_candidate, "None");
		for (uint8_t index = 0; index < session_lanes.candidate_count(); ++index)
			selector->add_available_value(static_cast<int8_t>(index), session_lanes.candidate(index)->behaviour->get_label());
		menu->add(selector);
	}
}

#endif
