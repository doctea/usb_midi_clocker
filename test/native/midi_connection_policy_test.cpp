// Host test for include/midi/midi_connection_store.h (no firmware needed): the connection store,
// and saving and loading a connection's settings (pause, channel, quantise, follow solo).
//   g++ -std=c++11 -Wall -Wextra -I include test/native/midi_connection_policy_test.cpp -o midi_connection_policy_test && ./midi_connection_policy_test

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include "midi/midi_connection_store.h"

static void store_tests() {
    MIDIConnectionStore<4, 4, 3, 1> store;
    MIDIConnectionPolicy policy;
    assert(store.count() == 0);
    assert(!store.find(-1, 0) && !store.find(4, 0) && !store.find(0, 4));
    assert(!store.connect(-2, 0, policy) && !store.allowed(0, -1));
    assert(store.connect(0, 3, policy));
    assert(store.connect(0, 1, policy));
    assert(store.connect(1, 0, policy));
    auto *entry = store.find(0, 1);
    entry->policy.paused = true;
    assert(store.connect(0, 1, policy) == entry && entry->policy.paused);
    assert(!store.connect(2, 2, policy) && store.count() == 3);
    std::vector<int> targets;
    store.for_each_from(0, [&](const decltype(store)::connection_t &route) { targets.push_back(route.target); });
    assert((targets == std::vector<int>{1, 3}));
    int inbound = 0;
    store.for_each_to(0, [&](const decltype(store)::connection_t &) { ++inbound; });
    assert(inbound == 1);
    assert(store.disconnect(0, 1) && store.count() == 2);
    assert(!store.disconnect(0, 1));
    assert(store.connect(0, 2, policy) && store.count() == 3);
    targets.clear();
    store.for_each_from(0, [&](const decltype(store)::connection_t &route) { targets.push_back(route.target); });
    assert((targets == std::vector<int>{2, 3}));
    store.for_each_from(0, [&](const decltype(store)::connection_t &route) {
        assert(store.disconnect(route.source, route.target));
    });
    assert(store.count() == 1);
    assert(store.disallow(0, 0) && store.disallow(0, 0));
    assert(!store.allowed(0, 0) && !store.connect(0, 0, policy));
    store.clear();
    assert(!store.allowed(0, 0) && store.count() == 0);
    assert(!store.disallow(1, 1) && !store.allowed(2, 2));

    MIDIConnectionStore<50, 50> full;
    for (int pair = 0; pair < 128; ++pair)
        assert(full.connect(pair / 50, pair % 50, policy));
    assert(full.count() == 128 && !full.connect(3, 0, policy));
    assert(full.disconnect(0, 20) && full.connect(3, 0, policy));
    assert(full.count() == 128);
}

static void parser_tests() {
    MIDIConnectionPolicy policy;
    policy.paused = true;
    assert(midi_parse_connection_policy("version=1;channel=16;quantise=3;note_map=1", policy));
    assert(!policy.paused && policy.fixed_channel == 16 && policy.quantise_mode == MIDIConnectionQuantiseMode::FORCE_CHORD);
    assert(midi_parse_connection_policy("version=2;channel=2;quantise=1;note_map=0;paused=1", policy));
    assert(policy.paused && policy.fixed_channel == 2);
    char text[96];
    assert(midi_format_connection_policy(text, sizeof(text), policy));
    assert(strcmp(text, "version=2;channel=2;quantise=1;note_map=0;paused=1") == 0);
    MIDIConnectionPolicy restored;
    assert(midi_parse_connection_policy(text, restored));
    assert(restored.paused && restored.fixed_channel == 2 && restored.quantise_mode == policy.quantise_mode);
    assert(!midi_format_connection_policy(text, 10, policy));
    assert(midi_parse_connection_policy(" version = 2 ; channel = 3 ; paused = 1 ;future=thing;", policy));
    assert(policy.paused && policy.fixed_channel == 3);
    for (const char *bad : {"version=3", "channel=17", "channel=-1", "quantise=4",
            "note_map=2", "paused=2", "channel=garbage", "paused=", "channel=1oops",
            "paused", "channel=9999999999999999999999999999999"}) {
        const auto previous = policy;
        assert(!midi_parse_connection_policy(bad, policy));
        assert(policy.paused == previous.paused && policy.fixed_channel == previous.fixed_channel);
    }
    assert(!midi_parse_connection_policy(nullptr, policy));

    // follow solo: only written when set, so existing saved routes are unchanged
    assert(midi_parse_connection_policy("version=2;channel=0;quantise=0;note_map=0;paused=0;solo=1", policy));
    assert(policy.follow_solo && !policy.paused);
    assert(midi_format_connection_policy(text, sizeof(text), policy));
    assert(strcmp(text, "version=2;channel=0;quantise=0;note_map=0;paused=0;solo=1") == 0);
    assert(midi_parse_connection_policy("version=2;paused=0", policy) && !policy.follow_solo);
    assert(!midi_parse_connection_policy("solo=2", policy));
}

int main() {
    store_tests();
    parser_tests();
    printf("midi_connection_policy_test: all passed\n");
    return 0;
}
