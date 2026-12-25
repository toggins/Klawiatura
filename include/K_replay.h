#pragma once

#include "K_game.h"

#define REPLAY_HEADER "krpl3"

typedef Uint8 ReplayState;
enum {
    RPS_NONE,
    RPS_RECORDING,
    RPS_PLAYING,
};

void load_replay(const char*), start_replay(), end_replay();
Bool can_record_replay();

const Uint8* read_replay(Uint32*);
void read_replay_chat(), write_replay_chat(PlayerID, const char*, size_t);

ReplayState get_replay_state();
const char* get_replay_player_name(PlayerID);
