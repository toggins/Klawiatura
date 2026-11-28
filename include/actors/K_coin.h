#pragma once

#include "K_game.h"

enum {
    VAL_COIN_FRAME,

    VAL_COIN_POP_Y = 0,
    VAL_COIN_POP_FRAME,
};

#define FLG_COIN_HIDDEN CUSTOM_FLAG(0)
#define FLG_COIN_REVEALED CUSTOM_FLAG(1)

#define FLG_COIN_POP_START CUSTOM_FLAG(0)
