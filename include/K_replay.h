#pragma once

#include "K_game.h"

#define REPLAY_HEADER "krpl2"

typedef Uint8 ReplayState;
enum {
    RPS_NONE,
    RPS_RECORDING,
    RPS_PLAYING,
};

void load_replay(const char*), start_replay(), end_replay();

const GameInput* read_replay();
void write_replay(Sint64, const GameInput*, Uint32), write_replay_chat(PlayerID, const char*, size_t);

ReplayState get_replay_state();
const char* get_replay_player_name(PlayerID);
Uint32 get_replay_checksum();
