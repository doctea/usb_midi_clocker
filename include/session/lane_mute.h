#pragma once

// Which routing connections lane mute and solo silence (docs/session-mute.md).
//
//   Mute a generator lane     its outgoing connections are silenced
//   Mute a destination lane   its incoming connections are silenced
//   Solo                      while any lane is soloed, a lane's connections only play if they come
//                             from or go to a soloed lane; so soloing Neutron keeps what feeds it
//   Not on a lane             unaffected by mute; affected by solo only if set to "follow solo"
//
// Lanes are bits: bit 0 = lane 1. It doesn't touch the matrix: SessionMutes applies the answers.

#include <stdint.h>

struct LaneMuteState {
	uint8_t muted = 0;
	uint8_t soloed = 0;
	uint8_t destinations = 0;		// lanes whose behaviour is a destination; the others are generators
};

// from_lanes: lanes whose behaviour owns the connection's source.
// to_lanes: lanes whose behaviour the connection's target delivers to.
inline bool lane_connection_silenced(
	const LaneMuteState& state,
	uint8_t from_lanes,
	uint8_t to_lanes,
	bool follows_solo
) {
	const uint8_t generators = static_cast<uint8_t>(~state.destinations);
	if (from_lanes & state.muted & generators)
		return true;
	if (to_lanes & state.muted & state.destinations)
		return true;

	if (state.soloed == 0)
		return false;
	const uint8_t touched = from_lanes | to_lanes;
	if (
		touched == 0
		&& !follows_solo
	)
		return false;
	return (touched & state.soloed) == 0;
}
