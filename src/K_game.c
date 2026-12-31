#include <SDL3/SDL_timer.h>

#include "K_audio.h"
#include "K_cmd.h"
#include "K_input.h"
#include "K_interface.h"
#include "K_levels.h"
#include "K_net.h"
#include "K_replay.h"
#include "K_string.h"
#include "K_tick.h"
#include "K_video.h"

#include "actors/K_blocks.h"
#include "actors/K_checkpoint.h"
#include "actors/K_coin.h"
#include "actors/K_enemies.h"
#include "actors/K_goal.h"
#include "actors/K_lava.h"
#include "actors/K_player.h"
#include "actors/K_points.h"
#include "actors/K_projectiles.h"
#include "actors/K_pswitch.h"
#include "actors/K_screen.h"
#include "actors/K_warp.h"

#define ACTOR_CALL_STATIC(type, fn, ...)                                                                               \
    do {                                                                                                               \
        if (ACTORS[(type)] != NULL && ACTORS[(type)]->fn != NULL)                                                      \
            ACTORS[(type)]->fn(__VA_ARGS__);                                                                           \
    } while (FALSE)

#define ACTOR_CALL(act, fn, ...)                                                                                       \
    do {                                                                                                               \
        if (ACTORS[(act)->type] != NULL && ACTORS[(act)->type]->fn != NULL)                                            \
            ACTORS[(act)->type]->fn((act), ##__VA_ARGS__);                                                             \
    } while (FALSE)

#define ACTOR_GET_SOLID(act)                                                                                           \
    ((ACTORS[(act)->type] != NULL && ACTORS[(act)->type]->is_solid != NULL) ? ACTORS[(act)->type]->is_solid(act) : 0)

#define ACTOR_IS_SOLID(act, types) ((ACTOR_GET_SOLID(act) & (types)) != 0)

typedef struct {
    GameState game;
    AudioState audio;
} SaveState;

typedef struct {
    Fixed from, to, current;
} InterpPlayer;

typedef struct {
    ActorType type;
    FVec2 from, to, current;
} InterpActor;

typedef struct {
    InterpPlayer players[MAX_PLAYERS];
    InterpActor actors[MAX_ACTORS];
} InterpState;

typedef struct {
    Bool is_actor;
    const void* ptr;
} SortedItem;

// `extern` in K_actors.c
const ActorTable* ACTORS[ACT_SIZE] = {0};

static const GameCharacter CHARACTERS[CHR_SIZE] = {
    [CHR_MARIO] = {
        .name = "Mario",
        .steer = Fx1,
        .jump = 67552,
        .cursor = "characters/mario/cursor/%u",
        .sprites = {
            [POW_NONE] = {
                [PF_IDLE] = "characters/mario/small/idle",
                [PF_WALK1] = "characters/mario/small/walk0",
                [PF_WALK2] = "characters/mario/small/walk1",
                [PF_WALK3] = "characters/mario/small/walk2",
                [PF_JUMP] = "characters/mario/small/jump",
                [PF_FALL] = "characters/mario/small/fall",
                [PF_DUCK] = "characters/mario/small/idle",
                [PF_SWIM1] = "characters/mario/small/swim0",
                [PF_SWIM2] = "characters/mario/small/swim1",
                [PF_SWIM3] = "characters/mario/small/swim2",
                [PF_SWIM4] = "characters/mario/small/swim3",
                [PF_SWIM5] = "characters/mario/small/swim4",
                [PF_SWIM6] = "characters/mario/small/swim5",
                [PF_SWIM7] = "characters/mario/small/swim6",
                [PF_SWIM8] = "characters/mario/small/swim7",
                [PF_GROW1] = "characters/mario/small/grow0",
                [PF_GROW2] = "characters/mario/small/grow1",
                [PF_GROW3] = "characters/mario/small/grow2",
                [PF_DEAD] = "characters/mario/small/dead",
            },
            [POW_SUPER_MUSHROOM] = {
                [PF_IDLE] = "characters/mario/super/idle",
                [PF_WALK1] = "characters/mario/super/walk0",
                [PF_WALK2] = "characters/mario/super/walk1",
                [PF_WALK3] = "characters/mario/super/walk2",
                [PF_JUMP] = "characters/mario/super/jump",
                [PF_FALL] = "characters/mario/super/fall",
                [PF_DUCK] = "characters/mario/super/duck",
                [PF_SWIM1] = "characters/mario/super/swim0",
                [PF_SWIM2] = "characters/mario/super/swim1",
                [PF_SWIM3] = "characters/mario/super/swim2",
                [PF_SWIM4] = "characters/mario/super/swim3",
                [PF_SWIM5] = "characters/mario/super/swim4",
                [PF_SWIM6] = "characters/mario/super/swim5",
                [PF_SWIM7] = "characters/mario/super/swim6",
                [PF_SWIM8] = "characters/mario/super/swim7",
                [PF_GROW1] = "characters/mario/super/grow0",
                [PF_GROW2] = "characters/mario/super/grow1",
                [PF_GROW3] = "characters/mario/super/grow2",
            },
            [POW_FIRE_FLOWER] = {
                [PF_IDLE] = "characters/mario/fire/idle",
                [PF_WALK1] = "characters/mario/fire/walk0",
                [PF_WALK2] = "characters/mario/fire/walk1",
                [PF_WALK3] = "characters/mario/fire/walk2",
                [PF_JUMP] = "characters/mario/fire/jump",
                [PF_FALL] = "characters/mario/fire/fall",
                [PF_DUCK] = "characters/mario/fire/duck",
                [PF_FIRE1] = "characters/mario/fire/fire0",
                [PF_FIRE2] = "characters/mario/fire/fire1",
                [PF_SWIM1] = "characters/mario/fire/swim0",
                [PF_SWIM2] = "characters/mario/fire/swim1",
                [PF_SWIM3] = "characters/mario/fire/swim2",
                [PF_SWIM4] = "characters/mario/fire/swim3",
                [PF_SWIM5] = "characters/mario/fire/swim4",
                [PF_SWIM6] = "characters/mario/fire/swim5",
                [PF_SWIM7] = "characters/mario/fire/swim6",
                [PF_SWIM8] = "characters/mario/fire/swim7",
                [PF_GROW1] = "characters/mario/fire/grow0",
                [PF_GROW2] = "characters/mario/fire/grow1",
                [PF_GROW3] = "characters/mario/fire/grow2",
                [PF_GROW4] = "characters/mario/fire/grow3",
            },
            [POW_BEETROOT] = {
                [PF_IDLE] = "characters/mario/beetroot/idle",
                [PF_WALK1] = "characters/mario/beetroot/walk0",
                [PF_WALK2] = "characters/mario/beetroot/walk1",
                [PF_WALK3] = "characters/mario/beetroot/walk2",
                [PF_JUMP] = "characters/mario/beetroot/jump",
                [PF_FALL] = "characters/mario/beetroot/fall",
                [PF_DUCK] = "characters/mario/beetroot/duck",
                [PF_FIRE1] = "characters/mario/beetroot/fire0",
                [PF_FIRE2] = "characters/mario/beetroot/fire1",
                [PF_SWIM1] = "characters/mario/beetroot/swim0",
                [PF_SWIM2] = "characters/mario/beetroot/swim1",
                [PF_SWIM3] = "characters/mario/beetroot/swim2",
                [PF_SWIM4] = "characters/mario/beetroot/swim3",
                [PF_SWIM5] = "characters/mario/beetroot/swim4",
                [PF_SWIM6] = "characters/mario/beetroot/swim5",
                [PF_SWIM7] = "characters/mario/beetroot/swim6",
                [PF_SWIM8] = "characters/mario/beetroot/swim7",
                [PF_GROW1] = "characters/mario/beetroot/grow0",
                [PF_GROW2] = "characters/mario/beetroot/grow1",
                [PF_GROW3] = "characters/mario/beetroot/grow2",
                [PF_GROW4] = "characters/mario/beetroot/grow3",
            },
            [POW_GREEN_LUI] = {
                [PF_IDLE] = "characters/mario/lui/idle",
                [PF_WALK1] = "characters/mario/lui/walk0",
                [PF_WALK2] = "characters/mario/lui/walk1",
                [PF_WALK3] = "characters/mario/lui/walk2",
                [PF_JUMP] = "characters/mario/lui/jump",
                [PF_FALL] = "characters/mario/lui/fall",
                [PF_DUCK] = "characters/mario/lui/duck",
                [PF_SWIM1] = "characters/mario/lui/swim0",
                [PF_SWIM2] = "characters/mario/lui/swim1",
                [PF_SWIM3] = "characters/mario/lui/swim2",
                [PF_SWIM4] = "characters/mario/lui/swim3",
                [PF_SWIM5] = "characters/mario/lui/swim4",
                [PF_SWIM6] = "characters/mario/lui/swim5",
                [PF_SWIM7] = "characters/mario/lui/swim6",
                [PF_SWIM8] = "characters/mario/lui/swim7",
                [PF_GROW1] = "characters/mario/lui/grow0",
                [PF_GROW2] = "characters/mario/lui/grow1",
                [PF_GROW3] = "characters/mario/lui/grow2",
                [PF_GROW4] = "characters/mario/lui/grow3",
            },
            [POW_HAMMER_SUIT] = {
                [PF_IDLE] = "characters/mario/hammer/idle",
                [PF_WALK1] = "characters/mario/hammer/walk0",
                [PF_WALK2] = "characters/mario/hammer/walk1",
                [PF_WALK3] = "characters/mario/hammer/walk2",
                [PF_JUMP] = "characters/mario/hammer/jump",
                [PF_FALL] = "characters/mario/hammer/fall",
                [PF_DUCK] = "characters/mario/hammer/duck",
                [PF_FIRE1] = "characters/mario/hammer/fire0",
                [PF_FIRE2] = "characters/mario/hammer/fire1",
                [PF_SWIM1] = "characters/mario/hammer/swim0",
                [PF_SWIM2] = "characters/mario/hammer/swim1",
                [PF_SWIM3] = "characters/mario/hammer/swim2",
                [PF_SWIM4] = "characters/mario/hammer/swim3",
                [PF_SWIM5] = "characters/mario/hammer/swim4",
                [PF_SWIM6] = "characters/mario/hammer/swim5",
                [PF_SWIM7] = "characters/mario/hammer/swim6",
                [PF_SWIM8] = "characters/mario/hammer/swim7",
                [PF_GROW1] = "characters/mario/hammer/grow0",
                [PF_GROW2] = "characters/mario/hammer/grow1",
                [PF_GROW3] = "characters/mario/hammer/grow2",
                [PF_GROW4] = "characters/mario/hammer/grow3",
            },
        },
        .voices = {
            [PV_READY] = "vo/mario/ready",
            [PV_CHECKPOINT1] = "vo/mario/checkpoint0",
            [PV_CHECKPOINT2] = "vo/mario/checkpoint1",
            [PV_CHECKPOINT3] = "vo/mario/checkpoint2",
            [PV_PANIC] = "vo/mario/panic",
        }
    },

    [CHR_LUIGI] = {
        .name = "Luigi",
        .steer = 49152,
        .jump = 72593,
        .cursor = "characters/luigi/cursor/%u",
        .sprites = {
            [POW_NONE] = {
                [PF_IDLE] = "characters/luigi/small/idle",
                [PF_WALK1] = "characters/luigi/small/walk0",
                [PF_WALK2] = "characters/luigi/small/walk1",
                [PF_WALK3] = "characters/luigi/small/walk2",
                [PF_JUMP] = "characters/luigi/small/jump",
                [PF_FALL] = "characters/luigi/small/fall",
                [PF_DUCK] = "characters/luigi/small/idle",
                [PF_SWIM1] = "characters/luigi/small/swim0",
                [PF_SWIM2] = "characters/luigi/small/swim1",
                [PF_SWIM3] = "characters/luigi/small/swim2",
                [PF_SWIM4] = "characters/luigi/small/swim3",
                [PF_SWIM5] = "characters/luigi/small/swim4",
                [PF_SWIM6] = "characters/luigi/small/swim5",
                [PF_SWIM7] = "characters/luigi/small/swim6",
                [PF_SWIM8] = "characters/luigi/small/swim7",
                [PF_GROW1] = "characters/luigi/small/grow0",
                [PF_GROW2] = "characters/luigi/small/grow1",
                [PF_GROW3] = "characters/luigi/small/grow2",
                [PF_DEAD] = "characters/luigi/small/dead",
            },
            [POW_SUPER_MUSHROOM] = {
                [PF_IDLE] = "characters/luigi/super/idle",
                [PF_WALK1] = "characters/luigi/super/walk0",
                [PF_WALK2] = "characters/luigi/super/walk1",
                [PF_WALK3] = "characters/luigi/super/walk2",
                [PF_JUMP] = "characters/luigi/super/jump",
                [PF_FALL] = "characters/luigi/super/fall",
                [PF_DUCK] = "characters/luigi/super/duck",
                [PF_SWIM1] = "characters/luigi/super/swim0",
                [PF_SWIM2] = "characters/luigi/super/swim1",
                [PF_SWIM3] = "characters/luigi/super/swim2",
                [PF_SWIM4] = "characters/luigi/super/swim3",
                [PF_SWIM5] = "characters/luigi/super/swim4",
                [PF_SWIM6] = "characters/luigi/super/swim5",
                [PF_SWIM7] = "characters/luigi/super/swim6",
                [PF_SWIM8] = "characters/luigi/super/swim7",
                [PF_GROW1] = "characters/luigi/super/grow0",
                [PF_GROW2] = "characters/luigi/super/grow1",
                [PF_GROW3] = "characters/luigi/super/grow2",
            },
            [POW_FIRE_FLOWER] = {
                [PF_IDLE] = "characters/luigi/fire/idle",
                [PF_WALK1] = "characters/luigi/fire/walk0",
                [PF_WALK2] = "characters/luigi/fire/walk1",
                [PF_WALK3] = "characters/luigi/fire/walk2",
                [PF_JUMP] = "characters/luigi/fire/jump",
                [PF_FALL] = "characters/luigi/fire/fall",
                [PF_DUCK] = "characters/luigi/fire/duck",
                [PF_FIRE1] = "characters/luigi/fire/fire0",
                [PF_FIRE2] = "characters/luigi/fire/fire1",
                [PF_SWIM1] = "characters/luigi/fire/swim0",
                [PF_SWIM2] = "characters/luigi/fire/swim1",
                [PF_SWIM3] = "characters/luigi/fire/swim2",
                [PF_SWIM4] = "characters/luigi/fire/swim3",
                [PF_SWIM5] = "characters/luigi/fire/swim4",
                [PF_SWIM6] = "characters/luigi/fire/swim5",
                [PF_SWIM7] = "characters/luigi/fire/swim6",
                [PF_SWIM8] = "characters/luigi/fire/swim7",
                [PF_GROW1] = "characters/luigi/fire/grow0",
                [PF_GROW2] = "characters/luigi/fire/grow1",
                [PF_GROW3] = "characters/luigi/fire/grow2",
                [PF_GROW4] = "characters/luigi/fire/grow3",
            },
            [POW_BEETROOT] = {
                [PF_IDLE] = "characters/luigi/beetroot/idle",
                [PF_WALK1] = "characters/luigi/beetroot/walk0",
                [PF_WALK2] = "characters/luigi/beetroot/walk1",
                [PF_WALK3] = "characters/luigi/beetroot/walk2",
                [PF_JUMP] = "characters/luigi/beetroot/jump",
                [PF_FALL] = "characters/luigi/beetroot/fall",
                [PF_DUCK] = "characters/luigi/beetroot/duck",
                [PF_FIRE1] = "characters/luigi/beetroot/fire0",
                [PF_FIRE2] = "characters/luigi/beetroot/fire1",
                [PF_SWIM1] = "characters/luigi/beetroot/swim0",
                [PF_SWIM2] = "characters/luigi/beetroot/swim1",
                [PF_SWIM3] = "characters/luigi/beetroot/swim2",
                [PF_SWIM4] = "characters/luigi/beetroot/swim3",
                [PF_SWIM5] = "characters/luigi/beetroot/swim4",
                [PF_SWIM6] = "characters/luigi/beetroot/swim5",
                [PF_SWIM7] = "characters/luigi/beetroot/swim6",
                [PF_SWIM8] = "characters/luigi/beetroot/swim7",
                [PF_GROW1] = "characters/luigi/beetroot/grow0",
                [PF_GROW2] = "characters/luigi/beetroot/grow1",
                [PF_GROW3] = "characters/luigi/beetroot/grow2",
                [PF_GROW4] = "characters/luigi/beetroot/grow3",
            },
            [POW_GREEN_LUI] = {
                [PF_IDLE] = "characters/luigi/lui/idle",
                [PF_WALK1] = "characters/luigi/lui/walk0",
                [PF_WALK2] = "characters/luigi/lui/walk1",
                [PF_WALK3] = "characters/luigi/lui/walk2",
                [PF_JUMP] = "characters/luigi/lui/jump",
                [PF_FALL] = "characters/luigi/lui/fall",
                [PF_DUCK] = "characters/luigi/lui/duck",
                [PF_SWIM1] = "characters/luigi/lui/swim0",
                [PF_SWIM2] = "characters/luigi/lui/swim1",
                [PF_SWIM3] = "characters/luigi/lui/swim2",
                [PF_SWIM4] = "characters/luigi/lui/swim3",
                [PF_SWIM5] = "characters/luigi/lui/swim4",
                [PF_SWIM6] = "characters/luigi/lui/swim5",
                [PF_SWIM7] = "characters/luigi/lui/swim6",
                [PF_SWIM8] = "characters/luigi/lui/swim7",
                [PF_GROW1] = "characters/luigi/lui/grow0",
                [PF_GROW2] = "characters/luigi/lui/grow1",
                [PF_GROW3] = "characters/luigi/lui/grow2",
                [PF_GROW4] = "characters/luigi/lui/grow3",
            },
            [POW_HAMMER_SUIT] = {
                [PF_IDLE] = "characters/luigi/hammer/idle",
                [PF_WALK1] = "characters/luigi/hammer/walk0",
                [PF_WALK2] = "characters/luigi/hammer/walk1",
                [PF_WALK3] = "characters/luigi/hammer/walk2",
                [PF_JUMP] = "characters/luigi/hammer/jump",
                [PF_FALL] = "characters/luigi/hammer/fall",
                [PF_DUCK] = "characters/luigi/hammer/duck",
                [PF_FIRE1] = "characters/luigi/hammer/fire0",
                [PF_FIRE2] = "characters/luigi/hammer/fire1",
                [PF_SWIM1] = "characters/luigi/hammer/swim0",
                [PF_SWIM2] = "characters/luigi/hammer/swim1",
                [PF_SWIM3] = "characters/luigi/hammer/swim2",
                [PF_SWIM4] = "characters/luigi/hammer/swim3",
                [PF_SWIM5] = "characters/luigi/hammer/swim4",
                [PF_SWIM6] = "characters/luigi/hammer/swim5",
                [PF_SWIM7] = "characters/luigi/hammer/swim6",
                [PF_SWIM8] = "characters/luigi/hammer/swim7",
                [PF_GROW1] = "characters/luigi/hammer/grow0",
                [PF_GROW2] = "characters/luigi/hammer/grow1",
                [PF_GROW3] = "characters/luigi/hammer/grow2",
                [PF_GROW4] = "characters/luigi/hammer/grow3",
            },
        },
        .voices = {
            [PV_READY] = "vo/luigi/ready",
            [PV_CHECKPOINT1] = "vo/luigi/checkpoint0",
            [PV_CHECKPOINT2] = "vo/luigi/checkpoint1",
            [PV_CHECKPOINT3] = "vo/luigi/checkpoint2",
            [PV_PANIC] = "vo/luigi/panic",
        }
    },
};

static Uint32 game_hash = 0;

static PlayerID local_player = NULL_PLAYER, view_player = NULL_PLAYER;

static Surface *game_world_surface = NULL, *game_surface = NULL;

static GekkoSession* game_session = NULL;
static Uint8 game_session_sync[MAX_PEERS][2] = {0};

static GameContext game_context = {0};

static LevelInfo* level_info = NULL;
static GameState* game_state = NULL;
static InterpState* interp_state = NULL;

static Uint8 boot_state = 0;
static char boot_reason[256] = "";

void game_init() {
    extern void POPULATE_ACTORS_TABLE();
    POPULATE_ACTORS_TABLE();

    recalculate_game_hash();
}

void recalculate_game_hash() {
    game_hash = 0;

    extern void CALCULATE_GAME_HASH(Uint32*);
    CALCULATE_GAME_HASH(&game_hash);
}

Uint32 get_game_hash() {
    return game_hash;
}

const GameCharacter* get_character(PlayerCharacter cid) {
    return (cid < 0 || cid >= CHR_SIZE) ? NULL : &CHARACTERS[cid];
}

const char* get_character_name(PlayerCharacter cid) {
    const GameCharacter* character = get_character(cid);
    return (character == NULL) ? NULL : character->name;
}

const char* get_character_cursor(PlayerCharacter cid) {
    return (cid < 0 || cid >= CHR_SIZE || CHARACTERS[cid].cursor == NULL) ? "%u" : CHARACTERS[cid].cursor;
}

const char* get_character_sprite(PlayerCharacter cid, PlayerPowerup powerup, PlayerFrame frame) {
    return (cid < 0 || cid >= CHR_SIZE || powerup < 0 || powerup >= POW_SIZE || frame < 0 || frame >= PF_SIZE)
               ? NULL
               : CHARACTERS[cid].sprites[powerup][frame];
}

const char* get_character_voice(PlayerCharacter cid, PlayerVoice voice) {
    return (cid < 0 || cid >= CHR_SIZE || voice < 0 || voice >= PV_SIZE) ? NULL : CHARACTERS[cid].voices[voice];
}

const char* get_powerup_name(PlayerPowerup powerup) {
    switch (powerup) {
    default:
        return LFMT("value.none");
    case POW_SUPER_MUSHROOM:
        return LFMT("value.super_mushroom");
    case POW_FIRE_FLOWER:
        return LFMT("value.fire_flower");
    case POW_BEETROOT:
        return LFMT("value.beetroot");
    case POW_GREEN_LUI:
        return LFMT("value.green_lui");
    case POW_HAMMER_SUIT:
        return LFMT("value.hammer_suit");
    }
}

Sint32 get_powerup_cost(PlayerPowerup powerup) {
    switch (powerup) {
    default:
        return 0;
    case POW_SUPER_MUSHROOM:
        return 1;
    case POW_FIRE_FLOWER:
    case POW_BEETROOT:
    case POW_GREEN_LUI:
        return 2;
    case POW_HAMMER_SUIT:
        return 3;
    }
}

void poll_game() {
    if (game_session != NULL)
        gekko_network_poll(game_session);
}

float frames_ahead() {
    return (game_session == NULL) ? 0.f : gekko_frames_ahead(game_session);
}

const Uint8* read_replay_from_game(Uint32* size) {
    return gekko_peek_recording(game_session, size);
}

void boot_from_game(const char* reason) {
    if (game_session == NULL || boot_state > 1)
        return;

    boot_state = 1;
    if (reason == NULL)
        boot_reason[0] = '\0';
    else
        SDL_strlcpy(boot_reason, reason, sizeof(boot_reason));
    WARN("Game boot imminent: %s", boot_reason);
}

// =======
// CONTEXT
// =======

GameContext empty_game_context() {
    GameContext ctx = {0};

    ctx.checkpoint = NULL_ACTOR;

    ctx.num_players = 1;
    for (PlayerID i = 0; i < (PlayerID)SDL_arraysize(ctx.players); i++)
        ctx.players[i].lives = DEFAULT_LIVES;

    return ctx;
}

GameContext init_game_context(const WorldContext* wctx, TinyHash level) {
    GameContext gctx = empty_game_context();
    gctx.level = level;
    gctx.seed = SDL_GetTicksNS();

    if (wctx != NULL) {
        gctx.num_players = wctx->num_players;
        for (PlayerID i = 0; i < (PlayerID)SDL_arraysize(gctx.players); i++) {
            GamePlayerContext* gpctx = &gctx.players[i];
            const WorldPlayerContext* wpctx = &wctx->players[i];

            gpctx->character = wpctx->character;
            gpctx->powerup = wpctx->powerup;
            gpctx->lives = wpctx->lives;
            gpctx->coins = wpctx->coins;
            gpctx->score = wpctx->score;
        }
    }

    if (is_connected())
        for (PlayerID i = 0, n = (PlayerID)get_game_player_count(); i < n; i++)
            gctx.players[i].xscroll = get_peer_bool(player_to_peer(i), "xscroll");
    else
        gctx.players[0].xscroll = CLIENT.xscroll;

    return gctx;
}

void jump_to_game(const GameContext* ctx, Bool as_host) {
    if (ctx == NULL || (as_host && !is_host()) || (!as_host && !is_leader()))
        return;

    const Level* level = get_level_key(ctx->level);
    if (level == NULL) {
        if (get_screen() != SCR_MENU) {
            bail_from_game();
            set_screen(SCR_MENU, NULL, 0);
        }

        WTF("Invalid level key %" SDL_PRIu64, ctx->level);
        return;
    }

    spread_game_packet(ctx);
    set_screen(SCR_GAME, ctx, sizeof(*ctx));
}

// =====
// STATE
// =====

static void start_game_state() {
    // Allocate state
    game_state = SDL_calloc(1, sizeof(*game_state));
    EXPECT(game_state, "Failed to allocate game state");

    // Nullify entire state
    for (PlayerID i = 0; i < MAX_PLAYERS; i++) {
        GamePlayer* player = &game_state->players[i];
        player->id = NULL_PLAYER;
        player->actor = NULL_ACTOR;
        player->lives = DEFAULT_LIVES;
        player->track = 255;
    }

    game_state->live_actors = NULL_ACTOR;
    for (ActorID i = 0; i < MAX_ACTORS; i++) {
        GameActor* actor = &game_state->actors[i];
        actor->id = actor->previous = actor->next = actor->previous_cell = actor->next_cell = NULL_ACTOR;
        actor->player = NULL_PLAYER;
        actor->platform = NULL_ACTOR;
    }
    for (Sint32 i = 0; i < GRID_SIZE; i++)
        game_state->grid[i] = NULL_ACTOR;

    game_state->spawn = game_state->checkpoint = game_state->autoscroll = game_state->water = game_state->hazard
        = NULL_ACTOR;

    game_state->clock = -1;

    game_state->sequence.activator = NULL_PLAYER;

    // Level info
    level_info = SDL_calloc(1, sizeof(*level_info));
    EXPECT(level_info, "Failed to allocate level info");

    level_info->size.x = level_info->bounds.end.x = F_SCREEN_WIDTH;
    level_info->size.y = level_info->bounds.end.y = F_SCREEN_HEIGHT;
}

static void load_level(TinyHash key) {
    const Level* level = get_level_key(key);
    EXPECT(level, "Invalid level key %" SDL_PRIu64, key);

    const char* error = NULL;
    yyjson_doc* json = load_level_json(level->name, &error);
    EXPECT(json, "Failed to load level \"%s\": %s", level->name, error);

    yyjson_val* root = yyjson_doc_get_root(json);

    yyjson_val* jval = yyjson_obj_get(root, "label");
    if (yyjson_is_str(jval)) {
        const char* label = SDL_strdup(yyjson_get_str(jval));
        EXPECT(label, "Failed to allocate level \"%s\" label", level->name);
        if ((label[0] != '@' && label[0] != '$'))
            load_localized_sprite((label[0] == '%') ? (label + 1) : label, AKL_NEVER);

        level_info->strings[GSTR_LABEL] = label;
    }

    jval = yyjson_obj_get(root, "tracks");
    for (Uint64 i = 0, n = yyjson_arr_size(jval); i < n && i < MAX_GAME_TRACKS; i++) {
        yyjson_val* jval2 = yyjson_arr_get(jval, i);
        if (!yyjson_is_obj(jval2))
            continue;

        const char* otrack = yyjson_get_str(yyjson_obj_get(jval2, "track"));
        if (otrack == NULL)
            continue;

        const char* track = SDL_strdup(otrack);
        EXPECT(track, "Failed to allocate level \"%s\" track %" SDL_PRIu64, level->name, i + 1);
        load_track(track, AKL_NEVER);

        level_info->strings[GSTR_TRACK_START + i] = track;
        level_info->track_offsets[i] = yyjson_get_uint(yyjson_obj_get(jval2, "offset"));
    }

    jval = yyjson_obj_get(root, "warps");
    for (Uint64 i = 0, n = yyjson_arr_size(jval); i < n && i < MAX_GAME_WARPS; i++)
        level_info->warps[i] = S_HashStr(yyjson_get_str(yyjson_arr_get(jval, i)));

    jval = yyjson_obj_get(root, "secrets");
    for (Uint64 i = 0, n = yyjson_arr_size(jval); i < n && i < MAX_GAME_SECRETS; i++) {
        yyjson_val* jval2 = yyjson_arr_get(jval, i);
        if (!yyjson_is_str(jval2))
            continue;

        const char* track = SDL_strdup(yyjson_get_str(jval2));
        EXPECT(track, "Failed to allocate level \"%s\" secret %" SDL_PRIu64, level->name, i + 1);
        level_info->strings[GSTR_SECRET_START + i] = track;
    }

    jval = yyjson_obj_get(root, "size");
    if (yyjson_is_arr(jval)) {
        level_info->size.x = Int2Fx(yyjson_get_uint(yyjson_arr_get(jval, 0)));
        level_info->size.y = Int2Fx(yyjson_get_uint(yyjson_arr_get(jval, 1)));
    }

    jval = yyjson_obj_get(root, "bounds");
    if (yyjson_is_arr(jval)) {
        level_info->bounds.start.x = Int2Fx(yyjson_get_sint(yyjson_arr_get(jval, 0)));
        level_info->bounds.start.y = Int2Fx(yyjson_get_sint(yyjson_arr_get(jval, 1)));
        level_info->bounds.end.x = Int2Fx(yyjson_get_sint(yyjson_arr_get(jval, 2)));
        level_info->bounds.end.y = Int2Fx(yyjson_get_sint(yyjson_arr_get(jval, 3)));
    }

    jval = yyjson_obj_get(root, "time");
    if (yyjson_is_int(jval))
        game_state->clock = (Sint32)yyjson_get_sint(jval);

    if (yyjson_get_bool(yyjson_obj_get(root, "hardcore")))
        game_state->flags |= GF_HARDCORE;
    if (yyjson_get_bool(yyjson_obj_get(root, "lost_map")))
        game_state->flags |= GF_LOST_MAP;
    if (yyjson_get_bool(yyjson_obj_get(root, "funny_tanks")))
        game_state->flags |= GF_FUNNY_TANKS;
    if (yyjson_get_bool(yyjson_obj_get(root, "starman_running")))
        game_state->flags |= GF_STARMAN_RUNNING;
    if (yyjson_get_bool(yyjson_obj_get(root, "liberation")))
        game_state->flags |= GF_LIBERATION;
    if (yyjson_get_bool(yyjson_obj_get(root, "stupidity")))
        game_state->flags |= GF_STUPIDITY;
    if (yyjson_get_bool(yyjson_obj_get(root, "ambush")))
        set_sequence(GS_AMBUSH, NULL, 0);

    read_tilemap(videostate()->tilemap, yyjson_obj_get(root, "backdrops"));

    jval = yyjson_obj_get(root, "collisions");
    const Uint64 jnum = yyjson_arr_size(jval);
    level_info->num_collisions = SDL_min(jnum, SDL_MAX_UINT8);
    level_info->collisions = SDL_calloc(level_info->num_collisions, sizeof(*level_info->collisions));
    EXPECT(level_info->collisions, "Failed to allocate level \"%s\" collisions", level->name);
    for (Uint8 i = 0; i < level_info->num_collisions; i++) {
        yyjson_val* jcmap = yyjson_arr_get(jval, i);
        if (!yyjson_is_obj(jcmap))
            continue;

        CollisionMap* cmap = &level_info->collisions[i];

        yyjson_val* jcmval = yyjson_obj_get(jcmap, "pos");
        cmap->bounds.start.x = Int2Fx(yyjson_get_sint(yyjson_arr_get(jcmval, 0)));
        cmap->bounds.start.y = Int2Fx(yyjson_get_sint(yyjson_arr_get(jcmval, 1)));

        jcmval = yyjson_obj_get(jcmap, "size");
        cmap->size[0] = yyjson_get_uint(yyjson_arr_get(jcmval, 0));
        cmap->size[1] = yyjson_get_uint(yyjson_arr_get(jcmval, 1));

        jcmval = yyjson_obj_get(jcmap, "cell_size");
        cmap->cell_size.x = Int2Fx(yyjson_get_uint(yyjson_arr_get(jcmval, 0)));
        cmap->cell_size.y = Int2Fx(yyjson_get_uint(yyjson_arr_get(jcmval, 1)));

        cmap->bounds.end.x = cmap->bounds.start.x + (Fixed)cmap->size[0] * cmap->cell_size.x;
        cmap->bounds.end.y = cmap->bounds.start.y + (Fixed)cmap->size[1] * cmap->cell_size.y;

        cmap->grid = SDL_calloc((Uint64)cmap->size[0] * (Uint64)cmap->size[1], sizeof(*cmap->grid));
        EXPECT(cmap->grid, "Failed to allocate %ux%u collision grid for level \"%s\"", cmap->size[0], cmap->size[1],
            level->name);

        jcmval = yyjson_obj_get(jcmap, "cells");
        for (Uint64 j = 0, n = yyjson_arr_size(jcmval); j < n; j++) {
            yyjson_val* jccell = yyjson_arr_get(jcmval, j);
            const Uint64 cx = yyjson_get_uint(yyjson_arr_get(jccell, 0)) % cmap->size[0],
                         cy = yyjson_get_uint(yyjson_arr_get(jccell, 1)) % cmap->size[1];
            cmap->grid[cx + (cy * cmap->size[0])] = yyjson_get_uint(yyjson_arr_get(jccell, 2));
        }
    }

    jval = yyjson_obj_get(root, "actors");
    for (Uint64 i = 0, n = yyjson_arr_size(jval); i < n && i < MAX_ACTORS; i++) {
        yyjson_val* jval2 = yyjson_arr_get(jval, i);
        if (!yyjson_is_obj(jval2))
            continue;

        if (yyjson_get_bool(yyjson_obj_get(jval2, "once")) && (game_context.flags & GF_RESTARTED)
            || (yyjson_get_bool(yyjson_obj_get(jval2, "singleplayer")) && game_context.num_players > 1)
            || (yyjson_get_bool(yyjson_obj_get(jval2, "multiplayer")) && game_context.num_players <= 1))
        {
            // Keep actor ID order so that checkpoints are valid between restarts.
            game_state->next_actor = (ActorID)((game_state->next_actor + 1) % MAX_ACTORS);
            continue;
        }

        const ActorType type = yyjson_get_uint(yyjson_obj_get(jval2, "id"));

        yyjson_val* jpos = yyjson_obj_get(jval2, "pos");
        const FVec2 pos = {
            Int2Fx(yyjson_get_sint(yyjson_arr_get(jpos, 0))),
            Int2Fx(yyjson_get_sint(yyjson_arr_get(jpos, 1))),
        };

        GameActor* actor = create_actor(type, pos);
        if (actor == NULL)
            continue;

        if (yyjson_arr_size(jpos) > 2)
            actor->depth = Int2Fx(yyjson_get_sint(yyjson_arr_get(jpos, 2)));

        yyjson_val* jscale = yyjson_obj_get(jval2, "scale");
        if (yyjson_is_arr(jscale)) {
            actor->box = Rmul(actor->box, (FVec2){
                                              (Fixed)yyjson_get_sint(yyjson_arr_get(jscale, 0)),
                                              (Fixed)yyjson_get_sint(yyjson_arr_get(jscale, 1)),
                                          });
        }

        yyjson_val* jvel = yyjson_obj_get(jval2, "vel");
        if (yyjson_is_arr(jvel)) {
            actor->vel.x = (Fixed)yyjson_get_sint(yyjson_arr_get(jvel, 0));
            actor->vel.y = (Fixed)yyjson_get_sint(yyjson_arr_get(jvel, 1));
        }

        actor->sprout = yyjson_get_uint(yyjson_obj_get(jval2, "sprout"));

        yyjson_val* jvalues = yyjson_obj_get(jval2, "values");
        for (Uint64 j = 0, n = yyjson_arr_size(jvalues); j < n && j < MAX_VALUES; j++) {
            yyjson_val* jvalue = yyjson_arr_get(jvalues, j);

            const ActorValue idx = (ActorValue)yyjson_get_uint(yyjson_arr_get(jvalue, 0));
            if (idx < 0 || idx >= MAX_VALUES)
                WTF("Invalid value index %i for actor %" SDL_PRIu64 " type %u", idx, i, type);
            else
                actor->values[idx] = (ActorValue)yyjson_get_sint(yyjson_arr_get(jvalue, 1));
        }

        actor->flags |= yyjson_get_uint(yyjson_obj_get(jval2, "flags"));

        load_actor(type);
        ACTOR_CALL(actor, load_special);
    }

    yyjson_doc_free(json);
}

void start_game(const GameContext* ctx) {
    nuke_game();

    // Context
    EXPECT(ctx, "Null game context?");
    EXPECT(ctx->num_players >= 1 && ctx->num_players <= MAX_PLAYERS,
        "Invalid player count in game context! Expected 1..%i, got %i", MAX_PLAYERS, ctx->num_players);
    game_context = *ctx;

    // States
    start_video_state();
    start_audio_state();
    start_game_state();

    interp_state = SDL_calloc(1, sizeof(*interp_state));
    EXPECT(interp_state, "Failed to allocate interpolation state");

    // Load assets
    load_sprite("ui/bezel_l", AKL_NEVER);
    load_sprite("ui/bezel_r", AKL_NEVER);

    // Session
    const Bool spectating = i_am_spectating();
    gekko_create(&game_session, spectating
                                    ? GekkoSpectateSession
                                    : ((get_replay_state() == RPS_PLAYING) ? GekkoReplaySession : GekkoGameSession));
    SDL_zeroa(game_session_sync);

    GekkoConfig cfg = {0};
    cfg.num_players = game_context.num_players;
    cfg.input_size = sizeof(GameInput);
    cfg.state_size = sizeof(SaveState);
    cfg.max_input_prediction_window = MAX_INPUT_DELAY;
    cfg.desync_detection = TRUE;
    if (spectating)
        cfg.spectator_delay = MAX_INPUT_DELAY;
    else
        cfg.max_spectators = get_game_spectator_count();

    gekko_start(game_session, &cfg);
    gekko_set_disconnect_timeout(game_session, 0);
    local_player = populate_game(game_session, game_context.num_players);

    // Surface
    game_world_surface = create_surface(SCREEN_WIDTH, SCREEN_HEIGHT, TRUE, FALSE);
    game_surface = create_surface(SCREEN_WIDTH, SCREEN_HEIGHT, TRUE, FALSE);

    // Initial game state
    game_state->seed = game_context.seed;
    game_state->flags |= game_context.flags & ~GF_RESTARTED;

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        if (game_context.players[i].lives >= 0) {
            game_state->checkpoint = game_context.checkpoint;
            game_state->flags |= game_context.flags & GF_RESTARTED;

            break;
        }
    }

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        GamePlayer* player = &game_state->players[i];
        player->id = i;

        const GamePlayerContext* pctx = &game_context.players[i];
        if (pctx->lives < 0)
            continue;

        player->powerup = pctx->powerup;
        player->lives = pctx->lives;
        player->coins = pctx->coins;
        player->score = pctx->score;
    }

    load_level(game_context.level);

    for (PlayerID i = 0; i < game_context.num_players; i++)
        respawn_player(get_player(i));

    if (can_record_replay()) {
        gekko_start_recording(game_session, FALSE, FALSE);
        gekko_record_checksums(game_session, 1);
    } else if (get_replay_state() == RPS_PLAYING) {
        Uint32 rsize = 0;
        const Uint8* rdata = read_replay(&rsize);
        gekko_load_replay(game_session, rdata, rsize);
    }
}

static void nuke_game_state() {
    SDL_free(game_state);
    game_state = NULL;

    if (level_info != NULL) {
        for (GameStringID i = 0; i < (GameStringID)GSTR_SIZE; i++)
            SDL_free((void*)level_info->strings[i]);

        for (Uint8 i = 0; i < level_info->num_collisions; i++)
            SDL_free(level_info->collisions[i].grid);
        SDL_free(level_info->collisions);

        SDL_free(level_info);
        level_info = NULL;
    }
}

static void save_game_state(GameState* gs) {
    *gs = *game_state;
}

static void load_game_state(const GameState* gs) {
    *game_state = *gs;

    // GROSS HACK: to prevent being stuck on spectating during rollbacks
    if (view_player == local_player || local_player < 0 || local_player >= MAX_PLAYERS)
        return;

    const GamePlayer* player = get_player(local_player);
    if (player == NULL || player->lives < 0)
        return;

    const GameActor* pawn = get_actor(player->actor);
    if (pawn != NULL && pawn->type == ACT_PLAYER)
        set_view_player(player);
}

static Uint32 check_game_state() {
    Uint32 checksum = 0;
    const Uint8* data = (Uint8*)game_state;
    for (Uint64 i = 0; i < sizeof(*game_state); i++)
        checksum += data[i];
    return checksum;
}

static void destroy_actor(GameActor*);
static void tick_game_state(GameInput inputs[MAX_PLAYERS]) {
    for (PlayerID i = 0; i < game_context.num_players; i++) {
        GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        // Apply input
        player->last_input = player->input;
        player->input = in_blocking_sequence() ? 0 : inputs[i];

        if ((game_state->flags & GF_1UP) && (game_state->time % 25) == 0)
            give_points(NULL, player, -1);

        if (player->quake.x > Fx0) {
            const Sint32 q = Fx2Int(player->quake.x);
            player->current_quake = Int2Fx(rng(q));
            player->current_quake -= Int2Fx(rng(q));

            player->quake.x -= player->quake.y;
            if (player->quake.x <= Fx0)
                player->quake.x = player->quake.y = Fx0;
        } else {
            player->current_quake = Fx0;
        }

        if (player->fuzzy > 0)
            --player->fuzzy;
    }

    if (game_state->pswitch > 0) {
        --game_state->pswitch;
        if (game_state->pswitch == 99) {
            if (can_affect_track())
                fade_state_track(ALL_TRACKS, 0.f, 100.f);
        } else if (game_state->pswitch <= 0) {
            GameActor* replacee = NULL;
            FOR_EACH_ACTOR (replacee) {
                switch (replacee->type) {
                default:
                    break;

                case ACT_PSWITCH: {
                    if (!ANY_FLAG(replacee, FLG_PSWITCH_ONCE))
                        FLAG_OFF(replacee, FLG_PSWITCH_FLAT);

                    break;
                }

                case ACT_PSWITCH_BLOCK:
                    replace_actor(replacee, ACT_COIN);
                    break;

                case ACT_PSWITCH_COIN: {
                    const ActorFlags flags = replacee->flags & FLG_BLOCK_GRAY;
                    replace_actor(replacee, ACT_BLOCK);
                    VAL(replacee, BLOCK_TYPE) = BLOCK_BRICK;
                    FLAG_ON(replacee, flags);

                    break;
                }

                case ACT_COIN: {
                    if (ANY_FLAG(replacee, FLG_COIN_REVEALED))
                        FLAG_OFF(replacee, FLG_COIN_REVEALED);

                    break;
                }
                }
            }

            for (PlayerID i = 0; i < game_context.num_players; i++)
                update_player_track(get_player(i));
        }
    }

    GameActor* actor = get_actor(game_state->live_actors);
    while (actor != NULL) {
        actor->last_pos = actor->pos;

        if (actor->sprout > 0)
            --actor->sprout;

        if (!ANY_FLAG(actor, FLG_DESTROY | FLG_FREEZE))
            ACTOR_CALL(actor, pre_tick);

        GameActor* next = get_actor(actor->previous);
        if (ANY_FLAG(actor, FLG_DESTROY))
            destroy_actor(actor);
        actor = next;
    }

#define TICK_LOOP(ticker)                                                                                              \
    actor = get_actor(game_state->live_actors);                                                                        \
    while (actor != NULL) {                                                                                            \
        if (!ANY_FLAG(actor, FLG_DESTROY | FLG_FREEZE))                                                                \
            ACTOR_CALL(actor, ticker);                                                                                 \
                                                                                                                       \
        GameActor* next = get_actor(actor->previous);                                                                  \
        if (ANY_FLAG(actor, FLG_DESTROY))                                                                              \
            destroy_actor(actor);                                                                                      \
        actor = next;                                                                                                  \
    }

    TICK_LOOP(tick);
    TICK_LOOP(post_tick);

#undef TICK_LOOP

    GameSequence* sequence = get_sequence();
    switch (sequence->type) {
    default:
        break;

    case GS_AMBUSH: {
        if (sequence->state <= 0 && get_num_actors(ACT_DEAD) <= 0) {
            GamePlayer* player = get_player(sequence->activator);
            if (player != NULL) {
                player->score += 10000;
                win_player(player);
            }
        }
    }

    case GS_NONE: {
        if (game_state->clock <= 0 || game_state->time <= 0
            || (!(game_state->flags & GF_STARMAN_RUNNING) && (game_state->time % 25) > 0))
        {
            break;
        }

        Bool all_inactive = TRUE;
        for (PlayerID i = 0; i < game_context.num_players; i++) {
            const GamePlayer* player = get_player(i);
            if (player == NULL)
                continue;

            const GameActor* pawn = get_actor(player->actor);
            if (pawn != NULL && pawn->type == ACT_PLAYER && get_actor(VAL(pawn, PLAYER_WARP)) == NULL
                && !ANY_FLAG(
                    pawn, FLG_PLAYER_WARP_OUT | FLG_PLAYER_RESPAWNING | FLG_PLAYER_ASCEND | FLG_PLAYER_DESCEND))
            {
                all_inactive = FALSE;
                break;
            }
        }

        if (all_inactive)
            break;

        if (game_state->flags & GF_STARMAN_RUNNING) {
            game_state->clock -= 111;
            if (game_state->clock < 0)
                game_state->clock = 0;
        } else {
            --game_state->clock;
        }

        if (game_state->clock <= 100 && !(game_state->flags & GF_HURRY)) {
            game_state->flags |= GF_HURRY;

            if (!(game_state->flags & GF_STARMAN_RUNNING)) {
                // !!! CLIENT-SIDE !!!
                videostate()->hurry = 1;
                // !!! CLIENT-SIDE !!!
            }

            play_state_sound("hurry", 0, NULL);
        }

        if (game_state->clock <= 0) {
            const Bool starman_coop = game_in_starman_coop();
            for (PlayerID i = 0; i < game_context.num_players; i++) {
                GamePlayer* player = get_player(i);
                if (player != NULL) {
                    if (starman_coop)
                        player->lives = -1;

                    kill_player(get_actor(player->actor));
                }
            }
        }

        break;
    }

    case GS_LOSE: {
        switch (sequence->time++) {
        default:
            break;

        case 0: {
            for (PlayerID i = 0; i < game_context.num_players; i++) {
                GamePlayer* player = get_player(i);
                if (player == NULL)
                    continue;

                if (player->id == sequence->activator) {
                    set_view_player(player);
                    continue;
                }

                GameActor* actor = get_actor(player->actor);
                if (actor != NULL)
                    FLAG_ON(actor, FLG_DESTROY);
            }

            GameActor* autoscroll = get_actor(game_state->autoscroll);
            if (autoscroll != NULL && !ANY_FLAG(autoscroll, FLG_SCROLL_BOWSER | FLG_SCROLL_TANKS))
                autoscroll->vel.x = autoscroll->vel.y = Fx0;

            if (game_state->flags & (GF_LOST_MAP | GF_STARMAN_RUNNING))
                play_state_track(sequence->activator, "smw/lose2", 0, 0);
            else if (game_state->flags & GF_HARDCORE)
                play_state_track(sequence->activator, "smw/lose_hardcore", 0, 0);
            else
                play_state_track(sequence->activator, "smw/lose", 0, 0);

            break;
        }

        case 201: {
            if (game_state->flags & GF_STUPIDITY_END)
                break;

            if (game_context.num_players <= 1) {
                GamePlayer* player = get_player(sequence->activator);
                if (player != NULL)
                    --player->lives;
            }

            if (!all_players_dead())
                game_state->flags |= GF_END;

            break;
        }

        case 211: {
            if (!(game_state->flags & GF_STUPIDITY_END))
                play_state_track(sequence->activator, "smb/game_over", 0, 0);

            break;
        }

        case 301: {
            if (game_state->flags & GF_STUPIDITY_END)
                play_state_sound("vo/baby/jump", 0, NULL);

            break;
        }

        case 351: {
            if (game_state->flags & GF_STUPIDITY_END) {
                set_sequence(GS_WIN, get_player(sequence->activator), 0);
                game_state->flags |= GF_END;
            }

            break;
        }

        case 511: {
            game_state->flags |= GF_END;
            break;
        }
        }

        break;
    }

    case GS_WIN: {
        if (game_state->flags & GF_LOST_MAP_END) {
            for (PlayerID i = 0; i < game_context.num_players; i++) {
                const GamePlayer* player = get_player(i);
                if (player == NULL)
                    continue;

                const GameActor* pawn = get_actor(player->actor);
                if (pawn != NULL && pawn->type == ACT_PLAYER
                    && (pawn->pos.x + pawn->box.end.x) > (level_info->bounds.end.x + Int2Fx(16)))
                {
                    game_state->flags |= GF_END;
                }
            }

            break;
        }

        if (sequence->time < 400)
            ++sequence->time;

        if (sequence->time >= 400 || (game_state->flags & (GF_LOST_MAP | GF_STARMAN_RUNNING))) {
            if (game_state->clock > 0) {
                GamePlayer* player = get_player(sequence->activator);

                --game_state->clock;
                if (player != NULL)
                    player->score += 10;

                if (game_state->clock >= 10) {
                    game_state->clock -= 10;
                    if (player != NULL)
                        player->score += 100;
                }

                if (game_state->flags & GF_STARMAN_RUNNING) {
                    if (game_state->clock >= 100)
                        game_state->clock -= 100;
                    if (game_state->clock >= 1000)
                        game_state->clock -= 1000;
                }

                if ((game_state->time % 5) == 0) {
                    if ((game_state->flags & (GF_LOST_MAP | GF_STARMAN_RUNNING)) && game_state->clock > 0) {
                        --game_state->clock;
                        if (player != NULL)
                            ++player->score;
                    }

                    play_state_sound("tick", 0, NULL);
                }
            }

            if (game_state->clock <= 0 && sequence->state < 1000)
                ++sequence->state;
        }

        if (sequence->state >= (game_in_starman_coop() ? 180 : 50)
            && (!(game_state->flags & (GF_LOST_MAP | GF_STARMAN_RUNNING)) || sequence->time >= 140))
        {
            game_state->flags |= GF_END;
        }

        break;
    }

    case GS_WARP: {
        ++sequence->time;
        if ((sequence->state > 0 && sequence->time > 200) || (sequence->state <= 0 && sequence->time > 60))
            game_state->flags |= GF_END;

        break;
    }

    case GS_BOSS_END: {
        if (sequence->time == 0) {
            if (!(game_state->flags & GF_LOST_MAP_END))
                fade_state_track(ALL_TRACKS, 0.f, 100.f);

            ++sequence->time;
        }

        if ((sequence->time == 1 && get_num_actors(ACT_BOWSER_DEAD) <= 0 && get_num_actors(ACT_BIG_BOO_DEAD) <= 0)
            || sequence->time > 1)
        {
            if (++sequence->time > 11)
                win_player(get_player(sequence->activator));
        }

        break;
    }
    }

    ++game_state->time;
}

void nuke_game() {
    nuke_game_state();
    nuke_audio_state();
    nuke_video_state();
    gekko_destroy(&game_session);
    game_session = NULL;
    destroy_surface(game_world_surface);
    destroy_surface(game_surface);
    game_world_surface = game_surface = NULL;
    SDL_free(interp_state);
    interp_state = NULL;
    local_player = view_player = NULL_PLAYER;
}

void tick_game() {
    if (game_session == NULL)
        return;

    if (get_replay_state() != RPS_PLAYING) {
        // Since this isn't a replay, we can freely change levels/worlds.
        if (game_state->flags & GF_END) {
            if (!is_leader())
                return;

            const GameSequence* sequence = get_sequence();
            switch (sequence->type) {
            default:
                return;

            case GS_LOSE: {
                GameContext ctx = game_context;
                ctx.seed = SDL_GetTicksNS();
                ctx.flags |= GF_RESTARTED;
                ctx.checkpoint = game_state->checkpoint;
                for (PlayerID i = 0; i < ctx.num_players; i++) {
                    ctx.players[i].lives = game_state->players[i].lives;
                    ctx.players[i].coins = game_state->players[i].coins;
                    ctx.players[i].score = game_state->players[i].score;
                    ctx.players[i].powerup = game_state->players[i].powerup;
                }

                jump_to_game(&ctx, FALSE);
                return;
            }

            case GS_WIN:
            case GS_RESCUE: {
                WorldContext ctx = *worldcontext();
                ++ctx.level;
                ctx.winner = sequence->activator;
                for (PlayerID i = 0; i < ctx.num_players; i++) {
                    ctx.players[i].lives = game_state->players[i].lives;
                    ctx.players[i].coins = game_state->players[i].coins;
                    ctx.players[i].score = game_state->players[i].score;
                    ctx.players[i].powerup = game_state->players[i].powerup;
                }

                jump_to_world(&ctx, FALSE);
                return;
            }

            case GS_WARP: {
                const GamePlayer* player = get_player(sequence->activator);
                if (player == NULL)
                    return;

                const GameActor* pawn = get_actor(player->actor);
                if (pawn == NULL || pawn->type != ACT_PLAYER)
                    return;

                const GameActor* warp = get_actor(VAL(pawn, PLAYER_WARP));
                if (warp == NULL || VAL(warp, WARP_ID) < 0 || VAL(warp, WARP_ID) >= MAX_GAME_WARPS)
                    return;

                if (ANY_FLAG(warp, FLG_WARP_WORLD)) {
                    WorldContext ctx = *worldcontext();
                    ctx.world = level_info->warps[VAL(warp, WARP_ID)];
                    ctx.level = 0;
                    ctx.winner = sequence->activator;
                    for (PlayerID i = 0; i < ctx.num_players; i++) {
                        ctx.players[i].lives = game_state->players[i].lives;
                        ctx.players[i].coins = game_state->players[i].coins;
                        ctx.players[i].score = game_state->players[i].score;
                        ctx.players[i].powerup = game_state->players[i].powerup;
                    }

                    jump_to_world(&ctx, FALSE);
                } else if (ANY_FLAG(warp, FLG_WARP_LEVEL)) {
                    GameContext ctx = init_game_context(worldcontext(), level_info->warps[VAL(warp, WARP_ID)]);
                    for (PlayerID i = 0; i < ctx.num_players; i++) {
                        ctx.players[i].lives = game_state->players[i].lives;
                        ctx.players[i].coins = game_state->players[i].coins;
                        ctx.players[i].score = game_state->players[i].score;
                        ctx.players[i].powerup = game_state->players[i].powerup;
                    }

                    jump_to_game(&ctx, FALSE);
                }

                return;
            }
            }
        }

        // LOCAL PLAYER GLOSSARY:
        // 0 .. (MAX_PLAYERS - 1) = Solo/online.
        // MAX_PLAYERS or higher = Spectator.
        if (local_player < MAX_PLAYERS) {
            GameInput input = 0;
            if (topui() == NULL) {
                input |= kb_down(KB_UP) * GI_UP;
                input |= kb_down(KB_LEFT) * GI_LEFT;
                input |= kb_down(KB_DOWN) * GI_DOWN;
                input |= kb_down(KB_RIGHT) * GI_RIGHT;
                input |= kb_down(KB_JUMP) * GI_JUMP;
                input |= kb_down(KB_FIRE) * GI_FIRE;
                input |= (CLIENT.always_run || kb_down(KB_RUN)) * GI_RUN;
            }

            gekko_add_local_input(game_session, local_player, &input);
        }
    } else {
        // TODO: add replay controls
    }

    net_flush();

    int count = 0;
    GekkoSessionEvent** events = gekko_session_events(game_session, &count);
    for (int i = 0; i < count; i++) {
        GekkoSessionEvent* event = events[i];
        switch (event->type) {
        case GekkoDesyncDetected: {
            struct GekkoDesynced desync = event->data.desynced;

            WTF("GAME DESYNC");
            WTF("Tick: %i", desync.frame);
            WTF("Local Checksum: %i", desync.local_checksum);
            WTF("Remote Checksum: %i", desync.remote_checksum);

            boot_to_menu(
                LFMT("message.player_desynced", 's', get_peer_name(player_to_peer((PlayerID)desync.remote_handle))));
            return;
        }

        case GekkoPlayerSyncing: {
            struct GekkoSyncing sync = event->data.syncing;
            game_session_sync[sync.handle][0] = sync.current;
            game_session_sync[sync.handle][1] = sync.max;

            break;
        }

        case GekkoPlayerConnected: {
            struct GekkoConnected cn = event->data.connected;
            game_session_sync[cn.handle][0] = game_session_sync[cn.handle][1] = SDL_MAX_UINT8;

            const Uint8 n = get_game_player_count();
            if (cn.handle >= n)
                INFO("Spectator %i connected (%s)", cn.handle + 1, get_peer_name(spectator_to_peer(cn.handle - n)));
            else
                INFO("Player %i connected (%s)", cn.handle + 1, get_peer_name(player_to_peer(cn.handle)));

            break;
        }

        case GekkoPlayerDisconnected: {
            struct GekkoDisconnected dc = event->data.disconnected;

            const Uint8 n = get_game_player_count();
            if (dc.handle >= n) {
                nuke_spectator_peer(spectator_to_peer((PlayerID)(dc.handle - n)));
                break;
            }

            boot_to_menu(LFMT("message.player_disconnected", 's', get_peer_name(player_to_peer((PlayerID)dc.handle))));
            return;
        }

        case GekkoReplayDesync: {
            struct GekkoReplayDesynced desync = event->data.replay_desynced;

            WTF("REPLAY DESYNC");
            WTF("Tick: %i", desync.frame);
            WTF("Game checksum: %u", desync.checksum);
            WTF("Replay checksum: %u", desync.recorded_checksum);

            boot_to_menu(LFMT("message.replay_desynced"));
            return;
        }

        case GekkoReplayFinished:
            boot_to_menu(LFMT("message.replay_ended"));
            return;

        default:
            break;
        }
    }

    count = 0;
    GekkoGameEvent** updates = gekko_update_session(game_session, &count);
    for (int i = 0; i < count; i++) {
        GekkoGameEvent* event = updates[i];
        switch (event->type) {
        case GekkoSaveEvent: {
            static SaveState save = {0};
            save_game_state(&save.game);
            save_audio_state(&save.audio);

            *event->data.save.state_len = sizeof(save);
            *event->data.save.checksum = check_game_state();
            SDL_memcpy(event->data.save.state, &save, sizeof(save));
            break;
        }

        case GekkoLoadEvent: {
            const SaveState* load = (SaveState*)(event->data.load.state);
            load_game_state(&load->game);
            load_audio_state(&load->audio);
            break;
        }

        case GekkoAdvanceEvent: {
            if (event->data.adv.frame <= 1)
                SDL_memset(game_session_sync, 255, sizeof(game_session_sync));

            tick_game_state((GameInput*)event->data.adv.inputs);
            tick_video_state();
            tick_audio_state(event->data.adv.rolling_back);

            break;
        }

        default:
            break;
        }
    }

    if (local_player == view_player || topui() != NULL || (!kb_pressed(KB_LEFT) && !kb_pressed(KB_RIGHT))
        || in_blocking_sequence())
    {
        return;
    }

    PlayerID try_view = view_player;
    const PlayerID change = (PlayerID)((PlayerID)kb_pressed(KB_RIGHT) - (PlayerID)kb_pressed(KB_LEFT));
    for (PlayerID i = 0; i < game_context.num_players; i++) {
        try_view = (PlayerID)(try_view + change);
        while (try_view < 0)
            try_view = (PlayerID)(try_view + game_context.num_players);
        while (try_view >= game_context.num_players)
            try_view = (PlayerID)(try_view - game_context.num_players);

        const GamePlayer* player = get_player(try_view);
        if (player != NULL && get_actor(player->actor) != NULL) {
            set_view_player(player);
            break;
        }
    }
}

void pre_interp_game() {
    if (get_framerate() <= (float)get_tickrate()) {
        for (PlayerID i = 0; i < game_context.num_players; i++) {
            InterpPlayer* iplayer = &interp_state->players[i];
            iplayer->from = iplayer->to = iplayer->current = game_state->players[i].xscroll;
        }

        const GameActor* actor = NULL;
        FOR_EACH_ACTOR (actor) {
            InterpActor* iactor = &interp_state->actors[actor->id];
            iactor->type = actor->type;
            iactor->from = iactor->to = iactor->current = actor->pos;
        }

        return;
    }

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        InterpPlayer* iplayer = &interp_state->players[i];
        iplayer->from = iplayer->to;
        iplayer->to = game_state->players[i].xscroll;
    }

    const GameActor* actor = NULL;
    FOR_EACH_ACTOR (actor) {
        InterpActor* iactor = &interp_state->actors[actor->id];
        if (iactor->type == actor->type) {
            iactor->from = iactor->to;
            iactor->to = actor->pos;
        } else {
            iactor->type = actor->type;
            iactor->from = iactor->to = iactor->current = actor->pos;
        }
    }
}

void interp_game() {
    if (get_framerate() <= (float)get_tickrate())
        return;

    const Fixed t = Float2Fx(pendingticks());

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        InterpPlayer* iplayer = &interp_state->players[i];
        iplayer->current = Flerp(iplayer->from, iplayer->to, t);
    }

    const GameActor* actor = NULL;
    FOR_EACH_ACTOR (actor) {
        InterpActor* iactor = &interp_state->actors[actor->id];
        iactor->current = Vlerp(iactor->from, iactor->to, t);
    }
}

// static ActorID debug_num_actors = 0;

static void draw_hud() {
    const GamePlayer* player = get_player(view_player);
    if (player == NULL)
        return;

    VideoState* video_state = videostate();
    video_state->boss.health = 0;

    const GameActor* actor = NULL;
    FOR_EACH_ACTOR (actor) { ACTOR_CALL(actor, draw_hud); }

    batch_reset();

    if (video_state->boss.active) {
        if (video_state->boss.y < 60.f) {
            video_state->boss.y += deltaticks() * 4.f;
            if (video_state->boss.y >= 60.f)
                video_state->boss.y = 60.f;
        }

        batch_pos(B_F3_XY(SCREEN_WIDTH - 75.f, video_state->boss.y));
        switch (video_state->boss.type) {
        default:
            batch_sprite("ui/boss/bowser");
            break;
        case VBT_BIG_BOO:
            batch_sprite("ui/boss/big_boo");
            break;
        case VBT_BOWSER_GIGA:
            batch_sprite("ui/boss/bowser_giga");
            break;
        }

        float bx = 0.f;
        for (Uint8 i = 0; i < video_state->boss.health; i++) {
            if (i == 10)
                bx = 0.f;

            batch_pos(B_F3_XY(SCREEN_WIDTH - 75.f + bx, video_state->boss.y));
            batch_sprite((i >= 10) ? "ui/boss/bar2" : "ui/boss/bar");
            bx -= 9.f;
        }
    }

    batch_pos(B_F3_XY(32.f, 16.f));

    const char* cname = fmt("%s × ", get_character_name(game_context.players[player->id].character));
    batch_string("hud", 16.f, cname);
    batch_pos(B_F3_XY(32.f + string_width("hud", 16.f, cname), 16.f));
    const Uint8 flash = (game_in_starman_coop() && player->lives >= 0)
                            ? (Uint8)(128.f
                                      + (SDL_cos((float)game_state->time
                                                 * ((get_actor(game_state->checkpoint) == NULL) ? 0.125f : 0.325f))
                                          * 128.f))
                            : 255;
    batch_color(B_U4_RGB(255, flash, flash));
    batch_string("hud", 16.f, fmt("%i", SDL_max(player->lives, 0)));
    batch_color(B_U4_WHITE);

    batch_pos(B_F3_XY(32.f + string_width("hud", 16.f, fmt("%s0", cname)), 34.f));
    batch_align(B_ALIGN_TOP_RIGHT);
    batch_string("hud", 16.f, fmt("%u", player->score));

    batch_pos(B_F3_XY(224.f, 34.f));
    batch_sprite(fmt("ui/coins/%i", ((game_state->time * 4) / 25) % 3));
    batch_pos(B_F3_XY(235.f, 34.f));
    batch_align(B_ALIGN_TOP_LEFT);
    batch_string("hud", 16.f, " ×");
    batch_pos(B_F3_XY(293.f, 34.f));
    batch_align(B_ALIGN_TOP_RIGHT);
    batch_string("hud", 16.f, fmt("%u", player->coins));

    const char* label = level_info->strings[GSTR_LABEL];
    if (label != NULL) {
        switch (label[0]) {
        default: {
            batch_pos(B_F3_XY(432.f, 16.f));
            batch_sprite(LFMT(label));
            break;
        }

        case '$': {
            batch_pos(B_F3_XY(432.f, 34.f));
            batch_align(B_ALIGN_CENTER);
            batch_string("hud", 16.f, LFMT(label + 1));
            break;
        }

        case '@': {
            batch_pos(B_F3_XY(432.f, 16.f));
            batch_align(B_ALIGN(FA_CENTER, FA_TOP));
            batch_string("hud", 16.f, LFMT("hud.world"));
            batch_pos(B_F3_XY(432.f, 34.f));
            batch_string("hud", 16.f, LFMT(label + 1));
            break;
        }

        case '%': {
            batch_pos(B_F3_XY(432.f, 16.f));
            batch_align(B_ALIGN(FA_CENTER, FA_TOP));
            batch_string("hud", 16.f, LFMT("hud.world"));
            batch_pos(B_F3_XY(432.f, 34.f));
            batch_sprite(LFMT(label + 1));
            break;
        }
        }
    }

    if (game_state->clock >= 0) {
        const char* lstr = LFMT("hud.time");
        batch_pos(B_F3_XY(SCREEN_WIDTH - 32.f - (string_width("hud", 16.f, lstr) * 0.5f), 24.f));

        if (video_state->hurry > 0 && video_state->hurry <= 120) {
            const float hurry = (float)((video_state->hurry - 1) % 12);
            batch_scale(B_F2(
                1.f, (hurry < 6.f) ? (1.f - ((hurry / 6.f) * 0.375f)) : (0.625f + (((hurry - 6.f) / 6.f) * 0.375f))));
        }

        float size = 16.f;
        if (game_state->flags & GF_STARMAN_RUNNING) {
            const Uint64 pulse = game_state->time % 16;
            size = (pulse <= 9) ? glm_lerp(16.f, 10.f, (float)pulse / 9.f)
                                : glm_lerp(10.f, 16.f, (float)(pulse - 9) / 7.f);
        }

        batch_align(B_ALIGN_CENTER);
        batch_string("hud", size, lstr);
        batch_pos(B_F3_XY(SCREEN_WIDTH - 32.f, 34.f));
        batch_scale(B_F2_1);
        batch_align(B_ALIGN_TOP_RIGHT);
        batch_string("hud", 16.f, fmt("%i", game_state->clock));
    }

    if (game_state->flags & GF_STARMAN_RUNNING) {
        batch_pos(B_F3_XY(SCREEN_WIDTH - 32.f, 56.f));
        batch_sprite("ui/starman/gauge");

        const GameActor* pawn = get_actor(player->actor);
        if (pawn != NULL && pawn->type == ACT_PLAYER && VAL(pawn, PLAYER_STARMAN) > 0) {
            float am = (float)VAL(pawn, PLAYER_STARMAN) / 500.f;
            am = SDL_clamp(am, 0.f, 1.f);

            const float r = glm_lerp(255.f, 255.f, am), g = glm_lerp(67.f, 0.f, am), b = glm_lerp(143.f, 59.f, am);
            batch_pos(B_F3_XY(SCREEN_WIDTH - 63.f, 93.f + ((1.f - am) * 96.f)));
            batch_colors(B_U4X4({r, g, b, 255}, {r, g, b, 255}, {255, 0, 59, 255}, {255, 0, 59, 255}));
            batch_rectangle(NULL, B_F2(26.f, am * 96.f));
            batch_color(B_U4_WHITE);
        }
    }

    if (view_player != local_player) {
        const char* name = get_player_name(view_player);
        if (name == NULL)
            name = LFMT("game.player", 'i', view_player + 1);

        batch_pos(B_F3_XY(32.f, 64.f));
        batch_align(B_ALIGN_TOP_LEFT);
        batch_string(
            "main", 24.f, (get_replay_state() == RPS_PLAYING) ? name : fmt("%s: %s", LFMT("hud.spectating"), name));
    }

    const GameSequence* sequence = get_sequence();
    if (sequence->type == GS_LOSE && sequence->time >= 211 && !(game_state->flags & GF_STUPIDITY_END)) {
        batch_pos(B_F3_HALF_SCREEN);
        batch_align(B_ALIGN_CENTER);
        batch_string("hud", 16.f, LFMT("hud.game_over"));
    }

    // batch_pos(B_F3_XY(0.f, SCREEN_HEIGHT));
    // batch_align(B_ALIGN_BOTTOM_LEFT);
    // batch_string("hud", 16.f, fmt("%i", debug_num_actors));
}

static void draw_game_state() {
    static mat4 oview = GLM_MAT4_IDENTITY_INIT, view = GLM_MAT4_IDENTITY_INIT;

    push_surface(game_world_surface);
    get_view_matrix(oview);

    batch_filter(FALSE);

    VideoState* video_state = videostate();
    VideoCamera* camera = &video_state->camera;

    const GameActor* autoscroll = get_actor(game_state->autoscroll);
    if (autoscroll == NULL) {
        const GamePlayer* player = get_player(view_player);
        if (player != NULL) {
            const GameActor* pawn = get_actor(player->actor);
            if (pawn != NULL && pawn->type == ACT_PLAYER) {
                FVec2 ppos = get_interp(pawn);
                Fixed yoffs = Fx0;

                const GameActor* hazard = get_actor(game_state->hazard);
                if (hazard != NULL && hazard->type == ACT_RISING_LAVA
                    && pawn->pos.y >= (VAL(hazard, RISING_LIMIT) + Int2Fx(300)))
                {
                    yoffs += Int2Fx(50) - Fdiv(get_interp(hazard).y - ppos.y, Int2Fx(30));
                }

                camera->pos = Vclamp(
                    Vadd(ppos, (FVec2){interp_state->players[player->id].current + player->current_quake, yoffs}),
                    Vadd(player->bounds.start, F_HALF_SCREEN), Vsub(player->bounds.end, F_HALF_SCREEN));
            }
        }
    } else {
        camera->pos
            = Vadd(Vclamp(get_interp(autoscroll), level_info->bounds.start, Vsub(level_info->bounds.end, F_SCREEN)),
                F_HALF_SCREEN);
    }

    const GameActor* hazard = get_actor(game_state->hazard);
    if (hazard != NULL && hazard->type == ACT_WAVING_LEVEL)
        camera->pos.y = get_interp(hazard).y + F_HALF_SCREEN_HEIGHT;

    const Sint32 cx = Fx2Int(camera->pos.x), cy = Fx2Int(camera->pos.y);
    glm_look((vec3){(float)(cx - HALF_SCREEN_WIDTH), (float)(cy - HALF_SCREEN_HEIGHT), 0.f}, GLM_ZUP, GLM_YUP, view);
    set_view_matrix(view);
    apply_matrices();

    TinyPq sorter = {0};

    TileMap* tilemap = video_state->tilemap;
    tilemap_iterate_start(tilemap);
    const TileMapLayer* layer = NULL;
    while ((layer = tilemap_iterate_next(tilemap)))
        TinyPqInsert(&sorter, layer->depth, (const void*)&(SortedItem){FALSE, layer}, sizeof(SortedItem));

    // debug_num_actors = 0;

    const GameActor* actor = NULL;
    FOR_EACH_ACTOR (actor) {
        // ++debug_num_actors;

        if (ANY_FLAG(actor, FLG_VISIBLE)) {
            TinyPqInsert(&sorter, (actor->sprout > 0) ? Fmax(actor->depth, Int2Fx(21)) : actor->depth,
                (const void*)&(SortedItem){TRUE, actor}, sizeof(SortedItem));
        }
    }

    TINY_PQ_FOREACH (&sorter, iter) {
        const SortedItem* sitem = iter.data;
        if (sitem->is_actor) {
            const GameActor* actor = sitem->ptr;
            ACTOR_CALL(actor, draw);
        } else {
            draw_tilemap_layer(sitem->ptr);
        }
    }

    FreeTinyPq(&sorter);

    set_view_matrix(oview);
    apply_matrices();
    pop_surface();

    batch_reset();

    const GamePlayer* player = get_player(view_player);
    if (player != NULL && player->fuzzy > 0) {
        set_shader(SH_FUZZY);
        set_vec2_uniform(UNI_FUZZY,
            (float[2]){screenticks() / (float)DEFAULT_TICKRATE, (float)SDL_min(player->fuzzy, 320) / 2000.f});
        batch_surface(game_world_surface);
        set_shader(SH_MAIN);
    } else {
        batch_surface(game_world_surface);
    }

    if (CLIENT.show_hud)
        draw_hud();

    batch_filter(TRUE);
}

void draw_game() {
    push_surface(game_surface);
    draw_game_state();
    pop_surface();

    batch_reset();

    if (CLIENT.reduce_colors) {
        set_shader(SH_REDUCE);
        batch_surface(game_surface);
        set_shader(SH_MAIN);
    } else {
        batch_surface(game_surface);
    }

    batch_sprite("ui/bezel_l");
    batch_sprite("ui/bezel_r");

    if (!is_connected() || topui() != NULL)
        return;

    const Uint8 num_players = get_game_player_count(), num_gamers = num_players + get_game_spectator_count();
    for (Uint8 i = 0; i < num_gamers; i++) {
        const Uint8 max = game_session_sync[i][1];
        if (max <= 0 || game_session_sync[i][0] < max)
            goto waiting_for_peers;
    }

    return;

waiting_for_peers:
    batch_reset();
    batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, 80.f));
    batch_align(B_ALIGN(FA_CENTER, FA_TOP));
    batch_string("main", 24.f, LFMT("hud.waiting_for_peers"));

    for (Uint8 i = 0; i < num_gamers; i++) {
        batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, 112.f + (i * 24.f)));
        const Uint8 current = game_session_sync[i][0], max = game_session_sync[i][1];
        batch_color((max > 0 && current >= max) ? B_U4_GREEN : B_U4_WHITE);
        batch_string("main", 24.f,
            fmt("%u. %s%s%s", i + 1, (i >= num_players) ? "*SPEC* " : "",
                get_peer_name(
                    (i >= num_players) ? spectator_to_peer((PlayerID)(i - num_players)) : player_to_peer((PlayerID)i)),
                (max <= 0) ? "" : fmt(" (%u%%)", (Uint8)(((float)current / (float)max) * 100.f))));
    }
}

const GameContext* gamecontext() {
    return &game_context;
}

const LevelInfo* levelinfo() {
    return level_info;
}

GameState* gamestate() {
    return game_state;
}

const char* get_game_secret(Uint8 sid) {
    return (sid < 0 || sid > MAX_GAME_SECRETS) ? NULL : level_info->strings[GSTR_SECRET_START + sid];
}

Bool game_in_starman_coop() {
    return (game_state->flags & GF_STARMAN_RUNNING) && game_context.num_players > 1;
}

GameSequence* get_sequence() {
    return &game_state->sequence;
}

void set_sequence(GameSequenceType type, const GamePlayer* player, Sint16 state) {
    game_state->sequence.type = type;
    game_state->sequence.activator = (player == NULL) ? NULL_PLAYER : player->id;
    game_state->sequence.state = state;
    game_state->sequence.time = 0;
}

Bool in_blocking_sequence() {
    switch (get_sequence()->type) {
    default:
        return FALSE;
    case GS_LOSE:
    case GS_WIN:
    case GS_WARP:
    case GS_RESCUE:
        return TRUE;
    }

    return FALSE;
}

Bool can_affect_track() {
    const GameSequence* sequence = get_sequence();
    switch (sequence->type) {
    default: {
        return TRUE;
    }

    case GS_LOSE:
    case GS_WIN:
    case GS_BOSS_END:
    case GS_RESCUE: {
        return FALSE;
    }

    case GS_WARP: {
        const GamePlayer* player = get_player(sequence->activator);
        if (player == NULL)
            return TRUE;

        const GameActor* pawn = get_actor(player->actor);
        if (pawn->type != ACT_PLAYER)
            return TRUE;

        const GameActor* warp = get_actor(VAL(pawn, PLAYER_WARP));
        return warp == NULL || !ANY_FLAG(warp, FLG_WARP_DEVASTATOR);
    }
    }

    return TRUE;
}

// =======
// PLAYERS
// =======

/// THIS IS A CLIENT-SIDE INDEX. DO NOT USE IN GAME STATE!!!
PlayerID localplayer() {
    return local_player;
}

/// THIS IS A CLIENT-SIDE INDEX. DO NOT USE IN GAME STATE!!!
PlayerID viewplayer() {
    return view_player;
}

/// !!! CLIENT-SIDE !!!
void set_view_player(const GamePlayer* player) {
    if (player == NULL || view_player == player->id)
        return;

    view_player = player->id;

    if (get_actor(game_state->autoscroll) == NULL) {
        videostate()->camera.pos = Vclamp(Vadd(player->pos, (FVec2){player->xscroll + player->current_quake, Fx0}),
            Vadd(player->bounds.start, F_HALF_SCREEN), Vsub(player->bounds.end, F_HALF_SCREEN));
    }
}

const char* get_player_name(PlayerID pid) {
    return (get_replay_state() == RPS_PLAYING) ? get_replay_player_name(pid) : get_peer_name(player_to_peer(pid));
}
/// !!! CLIENT-SIDE !!!

//
GamePlayer* get_player(PlayerID pid) {
    return (pid < 0 || pid >= MAX_PLAYERS || game_state->players[pid].id != pid) ? NULL : &game_state->players[pid];
}

GameActor* respawn_player(GamePlayer* player) {
    if (player == NULL)
        return NULL;

    if (in_blocking_sequence()) {
        const GameSequence* sequence = get_sequence();
        if (sequence->type != GS_RESCUE || sequence->activator != player->id)
            return NULL;
    }

    if (player->lives < 0)
        goto spectate;

    const GameActor* hazard = get_actor(game_state->hazard);
    if (hazard != NULL && hazard->type == ACT_RISING_LAVA && hazard->vel.y < Fx0 && game_state->time > 0)
        goto spectate;

    const GameActor* spawn = get_actor(game_state->autoscroll);
    if (spawn == NULL)
        spawn = get_actor(game_state->checkpoint);
    if (spawn == NULL)
        spawn = get_actor(game_state->spawn);
    if (spawn == NULL)
        goto spectate;

    FVec2 spos = spawn->pos;
    switch (spawn->type) {
    default: {
        player->bounds = level_info->bounds;
        set_player_track(player, 0);

        break;
    }

    case ACT_PLAYER_SPAWN: {
        player->bounds = (VAL(spawn, PLAYER_SPAWN_BOUNDS_X1) == VAL(spawn, PLAYER_SPAWN_BOUNDS_X2)
                             && VAL(spawn, PLAYER_SPAWN_BOUNDS_Y1) == VAL(spawn, PLAYER_SPAWN_BOUNDS_Y2))
                             ? level_info->bounds
                             : (FRect){
                                   {VAL(spawn, PLAYER_SPAWN_BOUNDS_X1), VAL(spawn, PLAYER_SPAWN_BOUNDS_Y1)},
                                   {VAL(spawn, PLAYER_SPAWN_BOUNDS_X2), VAL(spawn, PLAYER_SPAWN_BOUNDS_Y2)}
        };
        set_player_track(player, 0);

        break;
    }

    case ACT_CHECKPOINT: {
        spos = Vadd(spos, (FVec2){Int2Fx(53), Int2Fx(118)});
        player->bounds = (VAL(spawn, CHECKPOINT_BOUNDS_X1) == VAL(spawn, CHECKPOINT_BOUNDS_X2)
                             && VAL(spawn, CHECKPOINT_BOUNDS_Y1) == VAL(spawn, CHECKPOINT_BOUNDS_Y2))
                             ? level_info->bounds
                             : (FRect){
                                   {VAL(spawn, CHECKPOINT_BOUNDS_X1), VAL(spawn, CHECKPOINT_BOUNDS_Y1)},
                                   {VAL(spawn, CHECKPOINT_BOUNDS_X2), VAL(spawn, CHECKPOINT_BOUNDS_Y2)}
        };
        set_player_track(player, VAL(spawn, CHECKPOINT_TRACK));

        break;
    }

    case ACT_AUTOSCROLL: {
        spos = Vadd(spos, (FVec2){F_HALF_SCREEN_WIDTH, Fx1});
        player->bounds = level_info->bounds;
        set_player_track(player, VAL(spawn, SCROLL_TRACK));

        break;
    }
    }

    GameActor* pawn = create_actor(ACT_PLAYER, spos);
    if (pawn == NULL)
        goto spectate;

    GameActor* old_pawn = get_actor(player->actor);
    if (old_pawn != NULL) {
        VAL(pawn, PLAYER_FLASH) = (game_state->flags & GF_STARMAN_RUNNING) ? 200 : 100;
        FLAG_ON(old_pawn, FLG_DESTROY);

        play_state_sound("respawn", PLAY_POS, A_ACTOR(pawn));
    }

    pawn->player = player->id;
    FLAG_ON(pawn, spawn->flags & FLG_X_FLIP);

    switch (spawn->type) {
    default:
        break;

    case ACT_PLAYER_SPAWN: {
        if (ANY_FLAG(spawn, FLG_PLAYER_WARP_OUT)) {
            VAL(pawn, PLAYER_WARP_OUT_ANGLE) = VAL(spawn, PLAYER_SPAWN_WARP_OUT_ANGLE);
            FLAG_ON(pawn, FLG_PLAYER_WARP_OUT);

            play_state_sound("warp", PLAY_POS, A_ACTOR(pawn));
        }

        if (ANY_FLAG(spawn, FLG_PLAYER_ASCEND)) {
            pawn->vel.y = Fmul(Int2Fx(-19), get_player_jump(player));
            FLAG_ON(pawn, FLG_PLAYER_ASCEND);
        }

        break;
    }

    case ACT_AUTOSCROLL: {
        if (touching_solid(Radd(pawn->box, pawn->pos), SOL_SOLID))
            FLAG_ON(pawn, FLG_PLAYER_RESPAWNING);

        break;
    }
    }

    player->actor = pawn->id;
    player->xscroll = Fx0;
    player->pos = pawn->pos;

    player->fuzzy = 0;

    /// !!! CLIENT-SIDE !!!
    InterpPlayer* iplayer = &interp_state->players[player->id];
    iplayer->from = iplayer->to = iplayer->current = player->xscroll;

    if (player->id == local_player || view_player == NULL_PLAYER)
        set_view_player(player);
    /// !!! CLIENT-SIDE !!!

    return pawn;

spectate:
    /// !!! CLIENT-SIDE !!!
    if (player->id == view_player) {
        for (PlayerID i = 0; i < game_context.num_players; i++) {
            if (i == view_player)
                continue;

            const GamePlayer* oplayer = get_player(i);
            if (oplayer != NULL && get_actor(oplayer->actor) != NULL) {
                set_view_player(oplayer);
                break;
            }
        }
    }
    /// !!! CLIENT-SIDE !!!

    return NULL;
}

Fixed get_player_jump(const GamePlayer* player) {
    if (player == NULL)
        return Fx1;

    const GameCharacter* character = get_character(game_context.players[player->id].character);
    return (character == NULL) ? Fx1 : character->jump;
}

const FVec2 nearest_player_pos(const FVec2 pos) {
    const GameActor* nearest = NULL;
    Fixed score = FxUpper;

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        const GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        const GameActor* pawn = get_actor(player->actor);
        if (pawn == NULL || pawn->type != ACT_PLAYER)
            continue;

        const Fixed dist = Vdist(pos, pawn->pos);
        if (dist < score) {
            nearest = pawn;
            score = dist;
        }
    }

    return (nearest == NULL) ? (FVec2){Fx0, Fx0} : nearest->pos;
}

void set_player_track(GamePlayer* player, Uint8 track) {
    if (player != NULL)
        player->track = track;
    update_player_track(player);
}

void update_player_track(const GamePlayer* player) {
    if (player == NULL || !can_affect_track())
        return;

    if (game_state->pswitch > 0) {
        play_state_track(player->id, "smw/pswitch", PLAY_LOOPING, 0);
        return;
    }

    const GameActor* pawn = get_actor(player->actor);
    if (pawn != NULL && pawn->type == ACT_PLAYER && VAL(pawn, PLAYER_STARMAN) > 0
        && !(game_state->flags & GF_STARMAN_RUNNING))
    {
        play_state_track(player->id, "smw/starman", PLAY_LOOPING, 0);
        return;
    }

    if (player->track < 0 || player->track > MAX_GAME_TRACKS) {
        stop_state_track(player->id);
    } else {
        play_state_track(player->id, level_info->strings[GSTR_TRACK_START + player->track], PLAY_LOOPING,
            level_info->track_offsets[player->track]);
    }
}

Bool all_players_dead() {
    for (PlayerID i = 0; i < game_context.num_players; i++) {
        const GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        if (player->lives >= 0)
            return FALSE;

        const GameActor* pawn = get_actor(player->actor);
        if (pawn != NULL && pawn->type == ACT_PLAYER)
            return FALSE;
    }

    return TRUE;
}

void win_player(GamePlayer* player) {
    if (player == NULL)
        return;

    GameActor* actor = NULL;
    FOR_EACH_ACTOR (actor) {
        switch (actor->type) {
        default:
            break;

        case ACT_PLAYER: {
            if (actor->player != player->id)
                FLAG_ON(actor, FLG_DESTROY);

            VAL(actor, PLAYER_STARMAN) = VAL(actor, PLAYER_STARMAN_COMBO) = 0;
            break;
        }

        case ACT_PLAYER_DEAD: {
            if (actor->player != player->id)
                FLAG_ON(actor, FLG_DESTROY);

            break;
        }

        case ACT_SUPER_MUSHROOM:
        case ACT_FIRE_FLOWER:
        case ACT_STARMAN:
        case ACT_1UP_MUSHROOM:
        case ACT_POISON_MUSHROOM:
        case ACT_GREEN_LUI:
        case ACT_BEETROOT:
        case ACT_HAMMER_SUIT: {
            FLAG_ON(actor, FLG_DESTROY);
            break;
        }

        case ACT_FIREBALL_PROJECTILE:
        case ACT_BULLET_PROJECTILE: {
            if (get_player(actor->player) != NULL) {
                give_points(actor, player, 100);
                FLAG_ON(actor, FLG_DESTROY);
            }

            break;
        }

        case ACT_BEETROOT_PROJECTILE: {
            if (get_player(actor->player) != NULL && !ANY_FLAG(actor, FLG_PROJECTILE_SINK)) {
                give_points(actor, player, 200);
                FLAG_ON(actor, FLG_DESTROY);
            }

            break;
        }

        case ACT_HAMMER_PROJECTILE: {
            if (get_player(actor->player) != NULL) {
                give_points(actor, player, 500);
                FLAG_ON(actor, FLG_DESTROY);
            }

            break;
        }

        case ACT_GOAL_BAR: {
            if (!ANY_FLAG(actor, FLG_BAR_FLY))
                actor->vel.y = Fx0;

            break;
        }

        case ACT_SHOTGUN: {
            give_points(actor, get_player(actor->player), -1);
            FLAG_ON(actor, FLG_DESTROY);

            break;
        }
        }
    }

    if (game_in_starman_coop()) {
        GameActor* text = create_actor(ACT_SECRET_TEXT, (FVec2){Fx0, Int2Fx(-73)});
        if (text != NULL) {
            VAL(text, TEXT_ANIMATION) = TXTA_SMOOTH;
            VAL(text, TEXT_SCORE) = game_state->clock;
            FLAG_ON(text, FLG_TEXT_STARMAN);
        }
    }

    if (!(game_state->flags & (GF_HARDCORE | GF_LOST_MAP | GF_STARMAN_RUNNING))) {
        player->bounds.start = get_player_view(player);
        player->bounds.end = Vadd(player->bounds.start, F_SCREEN);
    }
    set_sequence(GS_WIN, player, 0);

    set_view_player(player);
    if (!(game_state->flags & GF_LOST_MAP_END)) {
        play_state_track(player->id,
            (game_state->flags & (GF_LOST_MAP | GF_STARMAN_RUNNING)) ? "smw/bonus_clear" : "smw/castle_clear", 0, 0);
    }
}

// ======
// ACTORS
// ======

SolidFlags always_solid(const GameActor* actor) {
    (void)actor;

    return SOL_SOLID;
}

SolidFlags always_top(const GameActor* actor) {
    (void)actor;

    return SOL_TOP;
}

SolidFlags always_bottom(const GameActor* actor) {
    (void)actor;

    return SOL_BOTTOM;
}

void load_actor(ActorType type) {
    if (type <= ACT_NULL || type >= ACT_SIZE)
        WARN("Loading invalid actor type %u", type);
    else
        ACTOR_CALL_STATIC(type, load);
}

GameActor* create_actor(ActorType type, const FVec2 pos) {
    if (type <= ACT_NULL || type >= ACT_SIZE) {
        WARN("Creating invalid actor type %u", type);
        return NULL;
    }

    ActorID index = game_state->next_actor;
    GameActor* actor = NULL;
    for (ActorID i = 0; i < MAX_ACTORS; i++) {
        actor = &game_state->actors[index];
        if (actor->id == NULL_ACTOR)
            goto found;

        index = (ActorID)((index + 1) % MAX_ACTORS);
    }

    WARN("Too many actors!!!");
    return NULL;

found:
    SDL_zerop(actor);

    actor->id = index;
    actor->type = type;
    actor->player = NULL_PLAYER;

    actor->previous = game_state->live_actors;
    actor->next = NULL_ACTOR;
    GameActor* first = get_actor(game_state->live_actors);
    if (first != NULL)
        first->next = index;
    game_state->live_actors = index;

    actor->cell = NULL_CELL;
    actor->previous_cell = actor->next_cell = NULL_ACTOR;
    move_actor(actor, pos);
    actor->last_pos = pos;

    actor->platform = NULL_ACTOR;
    FLAG_ON(actor, FLG_VISIBLE);

    ACTOR_CALL(actor, create);
    skip_interp(actor);

    game_state->next_actor = (ActorID)((index + 1) % MAX_ACTORS);
    return actor;
}

static void destroy_actor(GameActor* actor) {
    if (actor == NULL)
        return;

    const ActorType type = actor->type;
    if (type <= ACT_NULL || type >= ACT_SIZE)
        WARN("Destroying invalid actor type %u", type);
    else
        ACTOR_CALL(actor, cleanup);

    // Unlink cell
    if (actor->cell >= 0 && actor->cell < GRID_SIZE) {
        GameActor* neighbor = get_actor(actor->previous_cell);
        if (neighbor != NULL)
            neighbor->next_cell = actor->next_cell;

        neighbor = get_actor(actor->next_cell);
        if (neighbor != NULL)
            neighbor->previous_cell = actor->previous_cell;

        if (game_state->grid[actor->cell] == actor->id)
            game_state->grid[actor->cell] = actor->previous_cell;

        actor->previous_cell = actor->next_cell = NULL_ACTOR;
        actor->cell = NULL_CELL;
    }

    // Unlink list
    GameActor* neighbor = get_actor(actor->previous);
    if (neighbor != NULL)
        neighbor->next = actor->next;

    neighbor = get_actor(actor->next);
    if (neighbor != NULL)
        neighbor->previous = actor->previous;

    if (game_state->live_actors == actor->id)
        game_state->live_actors = actor->previous;

    actor->previous = actor->next = NULL_ACTOR;

    actor->id = NULL_ACTOR;
    actor->type = ACT_NULL;
}

void replace_actor(GameActor* actor, ActorType type) {
    if (actor == NULL || type <= ACT_NULL || type >= ACT_SIZE)
        return;

    ACTOR_CALL(actor, cleanup);
    actor->type = type;
    ACTOR_CALL(actor, create);
}

GameActor* get_actor(ActorID id) {
    if (id < 0 || id >= MAX_ACTORS)
        return NULL;

    GameActor* actor = &game_state->actors[id];
    return (actor->id < 0 || actor->id >= MAX_ACTORS) ? NULL : actor;
}

ActorID get_num_actors(ActorType type) {
    ActorID num_actors = 0;

    const GameActor* actor = NULL;
    FOR_EACH_ACTOR (actor) {
        if (actor->type == type)
            ++num_actors;
    }

    return num_actors;
}

void move_actor(GameActor* actor, const FVec2 pos) {
    if (actor == NULL)
        return;

    actor->pos = pos;
    Sint32 cx = actor->pos.x / CELL_SIZE, cy = actor->pos.y / CELL_SIZE;
    cx = SDL_clamp(cx, 0, MAX_CELLS - 1);
    cy = SDL_clamp(cy, 0, MAX_CELLS - 1);

    const Sint32 cell = cx + (cy * MAX_CELLS);
    if (cell == actor->cell)
        return;

    // Unlink old cell
    if (actor->cell >= 0 && actor->cell < GRID_SIZE) {
        GameActor* neighbor = get_actor(actor->previous_cell);
        if (neighbor != NULL)
            neighbor->next_cell = actor->next_cell;

        neighbor = get_actor(actor->next_cell);
        if (neighbor != NULL)
            neighbor->previous_cell = actor->previous_cell;

        if (game_state->grid[actor->cell] == actor->id)
            game_state->grid[actor->cell] = actor->previous_cell;
    }

    // Link new cell
    actor->cell = cell;
    actor->previous_cell = game_state->grid[cell];
    actor->next_cell = NULL_ACTOR;

    GameActor* first = get_actor(game_state->grid[cell]);
    if (first != NULL)
        first->next_cell = actor->id;

    game_state->grid[cell] = actor->id;
}

void push_actors(GameActor* actor) {
    if (actor == NULL || !ACTOR_IS_SOLID(actor, SOL_SOLID) || actor->sprout > 0
        || (actor->pos.x == actor->last_pos.x && actor->pos.y == actor->last_pos.y))
    {
        return;
    }

    const FRect abox = Radd(actor->box, actor->pos);
    Sint32 cx1 = (abox.start.x - CELL_SIZE) / CELL_SIZE, cy1 = (abox.start.y - CELL_SIZE) / CELL_SIZE;
    Sint32 cx2 = (abox.end.x + CELL_SIZE) / CELL_SIZE, cy2 = (abox.end.y + CELL_SIZE) / CELL_SIZE;
    cx1 = SDL_clamp(cx1, 0, MAX_CELLS - 1);
    cy1 = SDL_clamp(cy1, 0, MAX_CELLS - 1);
    cx2 = SDL_clamp(cx2, 0, MAX_CELLS - 1);
    cy2 = SDL_clamp(cy2, 0, MAX_CELLS - 1);

    for (Sint32 cx = cx1; cx <= cx2; cx++) {
        for (Sint32 cy = cy1; cy <= cy2; cy++) {
            GameActor* next = get_actor(game_state->grid[cx + (cy * MAX_CELLS)]);
            while (next != NULL) {
                GameActor* other = next;
                next = get_actor(next->previous_cell);

                if (actor == other || !TOUCHING(other, TOUCH_DISPLACEABLE) || ANY_FLAG(other, FLG_DESTROY))
                    continue;

                const FRect obox = Radd(other->box, other->pos);
                const FVec2 overlap = {Fmin(obox.end.x, abox.end.x) - Fmax(obox.start.x, abox.start.x),
                    Fmin(obox.end.y, abox.end.y) - Fmax(obox.start.y, abox.start.y)};

                if (overlap.x <= Fx0 || overlap.y <= Fx0)
                    continue;

                FVec2 push = other->pos;
                if (overlap.x < overlap.y)
                    push.x += (Rcenter(obox).x < Rcenter(abox).x) ? -overlap.x : overlap.x;
                else
                    push.y += (Rcenter(obox).y < Rcenter(abox).y) ? -overlap.y : overlap.y;

                if (!touching_solid(Radd(other->box, push), SOL_SOLID))
                    move_actor(other, push);
            }
        }
    }
}

void quake_actor(const GameActor* actor, FVec2 quake) {
    for (PlayerID i = 0; i < game_context.num_players; i++) {
        GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        Fixed range = quake.x;
        if (actor != NULL && game_context.num_players > 1) {
            range = Fdiv(range,
                Fmax(Fdiv(Vdist(actor->pos, Vadd(get_player_view(player), F_HALF_SCREEN)), F_SCREEN_WIDTH), Fx1));
            if (range < Fx1)
                continue;
        }

        player->quake.x = Fmax(player->quake.x, range);
        if (player->quake.y > Fx0 && player->quake.y != quake.y)
            player->quake.y = Fmul(player->quake.y, quake.y);
        else
            player->quake.y = quake.y;
    }
}

const Fixed get_view_y_offset(const GamePlayer* player) {
    if (player == NULL)
        return Fx0;

    const GameActor* hazard = get_actor(game_state->hazard);
    if (hazard == NULL || hazard->type != ACT_RISING_LAVA || player->pos.y < (VAL(hazard, RISING_LIMIT) + Int2Fx(300)))
        return Fx0;

    return Int2Fx(50) - Fdiv(hazard->pos.y - player->pos.y, Int2Fx(30));
}

const FVec2 get_player_view(const GamePlayer* player) {
    const GameActor* autoscroll = get_actor(game_state->autoscroll);
    if (autoscroll != NULL)
        return Vclamp(autoscroll->pos, level_info->bounds.start, Vsub(level_info->bounds.end, F_SCREEN));

    return (player == NULL)
               ? (FVec2){Fx0, Fx0}
               : Vsub(Vclamp(Vadd(player->pos,
                                 (FVec2){player->xscroll + player->current_quake, get_view_y_offset(player)}),
                          Vadd(player->bounds.start, F_HALF_SCREEN), Vsub(player->bounds.end, F_HALF_SCREEN)),
                     F_HALF_SCREEN);
}

static FRect get_autoscroll_cbox(const GameActor* autoscroll, Fixed edge) {
    const FVec2 cpos = Vclamp(autoscroll->pos, level_info->bounds.start, Vsub(level_info->bounds.end, F_SCREEN));
    return (FRect){
        {cpos.x + edge,                  cpos.y + edge                  },
        {cpos.x + F_SCREEN_WIDTH - edge, cpos.y + F_SCREEN_HEIGHT - edge},
    };
}

static FRect get_player_cbox(const GamePlayer* player, Fixed edge) {
    const FVec2 cpos
        = Vclamp(Vadd(player->pos, (FVec2){player->xscroll + player->current_quake, get_view_y_offset(player)}),
            Vadd(player->bounds.start, F_HALF_SCREEN), Vsub(player->bounds.end, F_HALF_SCREEN));
    return (FRect){
        {cpos.x - F_HALF_SCREEN_WIDTH + edge, cpos.y - F_HALF_SCREEN_HEIGHT + edge},
        {cpos.x + F_HALF_SCREEN_WIDTH - edge, cpos.y + F_HALF_SCREEN_HEIGHT - edge},
    };
}

static Bool cbox_in_view(const FVec2 pos, const FRect cbox, ViewEdgeFlags flags) {
    return (!(flags & VEF_RIGHT) || pos.x < cbox.end.x) && (!(flags & VEF_LEFT) || pos.x > cbox.start.x)
           && (!(flags & VEF_BOTTOM) || pos.y < cbox.end.y) && (!(flags & VEF_TOP) || pos.y > cbox.start.y);
}

Bool in_any_view(const FVec2 pos, Fixed edge, ViewEdgeFlags flags) {
    const GameActor* autoscroll = get_actor(game_state->autoscroll);
    if (autoscroll != NULL)
        return cbox_in_view(pos, get_autoscroll_cbox(autoscroll, edge), flags);

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        const GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        if (game_context.num_players > 1 && get_actor(player->actor) == NULL
            && (!in_blocking_sequence() || get_sequence()->activator != player->id))
        {
            continue;
        }

        if (cbox_in_view(pos, get_player_cbox(player, edge), flags))
            return TRUE;
    }

    return FALSE;
}

Bool in_player_view(const GamePlayer* player, const FVec2 pos, Fixed edge, ViewEdgeFlags flags) {
    if (player == NULL)
        return FALSE;

    if (game_context.num_players > 1 && get_actor(player->actor) == NULL
        && (!in_blocking_sequence() || get_sequence()->activator != player->id))
    {
        return FALSE;
    }

    const GameActor* autoscroll = get_actor(game_state->autoscroll);
    return cbox_in_view(
        pos, (autoscroll == NULL) ? get_player_cbox(player, edge) : get_autoscroll_cbox(autoscroll, edge), flags);
}

static Bool autoscroll_cx_in_view(const GameActor* autoscroll, Fixed x, Fixed edge) {
    const Fixed cx = Fclamp(autoscroll->pos.x, level_info->bounds.start.x, level_info->bounds.end.x - F_SCREEN_WIDTH);
    return x < (cx + F_SCREEN_WIDTH - edge) && x > (cx + edge);
}

static Bool player_cx_in_view(const GamePlayer* player, Fixed x, Fixed edge) {
    const Fixed cx = Fclamp(player->pos.x + player->xscroll, player->bounds.start.x + F_HALF_SCREEN_WIDTH,
        player->bounds.end.x - F_HALF_SCREEN_WIDTH);
    return x < (cx + F_HALF_SCREEN_WIDTH - edge) && x > (cx - F_HALF_SCREEN_WIDTH + edge);
}

Bool in_any_x_view(Fixed x, Fixed edge) {
    const GameActor* autoscroll = get_actor(game_state->autoscroll);
    if (autoscroll != NULL)
        return autoscroll_cx_in_view(autoscroll, x, edge);

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        const GamePlayer* player = get_player(i);
        if (player != NULL && player_cx_in_view(player, x, edge))
            return TRUE;
    }

    return FALSE;
}

Bool in_player_x_view(const GamePlayer* player, Fixed x, Fixed edge) {
    if (player == NULL)
        return FALSE;

    const GameActor* autoscroll = get_actor(game_state->autoscroll);
    return (autoscroll == NULL) ? player_cx_in_view(player, x, edge) : autoscroll_cx_in_view(autoscroll, x, edge);
}

Bool below_nearest_bounds(const FVec2 pos, Fixed edge) {
    if (get_actor(game_state->autoscroll) != NULL)
        return pos.y > (level_info->bounds.end.y + edge);

    FRect bounds = {0};
    Fixed score = FxUpper;
    Bool found = FALSE;

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        const GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        const Fixed dist = Vdist(pos, Vclamp(pos, player->bounds.start, player->bounds.end));
        if (dist < score) {
            bounds = player->bounds;
            score = dist;
            found = TRUE;
        }
    }

    return found && pos.y > (bounds.end.y + edge);
}

Bool below_nearest_view(const FVec2 pos, Fixed edge) {
    const GameActor* autoscroll = get_actor(game_state->autoscroll);
    if (autoscroll != NULL) {
        return pos.y
               > (Fclamp(autoscroll->pos.y, level_info->bounds.start.y, level_info->bounds.end.y - F_SCREEN_HEIGHT)
                   + F_SCREEN_HEIGHT + edge);
    }

    FRect view = {0};
    Fixed score = FxUpper;
    Bool found = FALSE;

    for (PlayerID i = 0; i < game_context.num_players; i++) {
        const GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        const FRect pview = get_player_cbox(player, Fx0);
        const Fixed dist = Vdist(pos, Vclamp(pos, pview.start, pview.end));
        if (dist < score) {
            view = pview;
            score = dist;
            found = TRUE;
        }
    }

    return pos.y > (found ? (view.end.y + edge) : (level_info->bounds.end.y + edge));
}

Bool any_in_range(const FVec2 range) {
    ActorID num_pawns = 0;
    for (PlayerID i = 0; i < game_context.num_players; i++) {
        const GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        const GameActor* pawn = get_actor(player->actor);
        if (pawn == NULL || pawn->type != ACT_PLAYER)
            continue;

        ++num_pawns;
        if (range.x < (pawn->pos.x + range.y) && range.x > (pawn->pos.x - range.y))
            return TRUE;
    }

    return (num_pawns > 0) ? FALSE : (range.x < range.y && range.x > -range.y);
}

void collide_actor(GameActor* actor) {
    if (actor == NULL || actor->sprout > 0)
        return;

    const FRect abox = Radd(actor->box, actor->pos);
    Sint32 cx1 = (abox.start.x - CELL_SIZE) / CELL_SIZE, cy1 = (abox.start.y - CELL_SIZE) / CELL_SIZE;
    Sint32 cx2 = (abox.end.x + CELL_SIZE) / CELL_SIZE, cy2 = (abox.end.y + CELL_SIZE) / CELL_SIZE;
    cx1 = SDL_clamp(cx1, 0, MAX_CELLS - 1);
    cy1 = SDL_clamp(cy1, 0, MAX_CELLS - 1);
    cx2 = SDL_clamp(cx2, 0, MAX_CELLS - 1);
    cy2 = SDL_clamp(cy2, 0, MAX_CELLS - 1);

    for (Sint32 cx = cx1; cx <= cx2; cx++) {
        for (Sint32 cy = cy1; cy <= cy2; cy++) {
            GameActor* next = get_actor(game_state->grid[cx + (cy * MAX_CELLS)]);
            while (next != NULL) {
                GameActor* other = next;
                next = get_actor(next->previous_cell);

                if (actor == other || ANY_FLAG(other, FLG_DESTROY)
                    || !Rcollide(abox, Radd(other->box, Vadd(other->pos, (FVec2){Fx0, Int2Fx(other->sprout)}))))
                {
                    continue;
                }

                ACTOR_CALL(other, collide, actor);

                if (ANY_FLAG(actor, FLG_DESTROY))
                    return;
            }
        }
    }
}

SolidFlags touching_solid(const FRect rect, SolidFlags types) {
    SolidFlags result = 0;

    for (Uint8 i = 0; i < level_info->num_collisions; i++) {
        const CollisionMap* cmap = &level_info->collisions[i];
        if (!Rcollide(rect, cmap->bounds))
            continue;

        const FRect orect = Rsub(rect, cmap->bounds.start);
        Sint32 cx1 = (orect.start.x - cmap->cell_size.x) / cmap->cell_size.x,
               cy1 = (orect.start.y - cmap->cell_size.y) / cmap->cell_size.y;
        Sint32 cx2 = (orect.end.x + cmap->cell_size.x) / cmap->cell_size.x,
               cy2 = (orect.end.y + cmap->cell_size.y) / cmap->cell_size.y;
        cx1 = SDL_clamp(cx1, 0, cmap->size[0] - 1);
        cy1 = SDL_clamp(cy1, 0, cmap->size[1] - 1);
        cx2 = SDL_clamp(cx2, 0, cmap->size[0] - 1);
        cy2 = SDL_clamp(cy2, 0, cmap->size[1] - 1);

        for (Sint32 cx = cx1; cx <= cx2; cx++) {
            for (Sint32 cy = cy1; cy <= cy2; cy++) {
                const SolidFlags solid = cmap->grid[cx + (cy * cmap->size[0])] & types;
                if (solid == 0)
                    continue;

                const FVec2 cpos = (FVec2){cx * cmap->cell_size.x, cy * cmap->cell_size.y};
                const FRect crect = (FRect){cpos, Vadd(cpos, cmap->cell_size)};
                if (Rcollide(orect, crect))
                    result |= solid;
            }
        }
    }

    if (result == types)
        return result;

    Sint32 cx1 = (rect.start.x - CELL_SIZE) / CELL_SIZE, cy1 = (rect.start.y - CELL_SIZE) / CELL_SIZE;
    Sint32 cx2 = (rect.end.x + CELL_SIZE) / CELL_SIZE, cy2 = (rect.end.y + CELL_SIZE) / CELL_SIZE;
    cx1 = SDL_clamp(cx1, 0, MAX_CELLS - 1);
    cy1 = SDL_clamp(cy1, 0, MAX_CELLS - 1);
    cx2 = SDL_clamp(cx2, 0, MAX_CELLS - 1);
    cy2 = SDL_clamp(cy2, 0, MAX_CELLS - 1);

    for (Sint32 cx = cx1; cx <= cx2; cx++) {
        for (Sint32 cy = cy1; cy <= cy2; cy++) {
            for (const GameActor* actor = get_actor(game_state->grid[cx + (cy * MAX_CELLS)]); actor != NULL;
                actor = get_actor(actor->previous_cell))
            {
                const SolidFlags solid = ACTOR_GET_SOLID(actor) & types;
                if (solid != 0 && Rcollide(rect, Radd(actor->box, actor->pos)))
                    result |= solid;
            }
        }
    }

    return result;
}

// NOLINTBEGIN(misc-no-recursion)
SolidFlags displace_actor(GameActor* actor, Fixed climb, Bool unstuck) {
    if (actor == NULL)
        return 0;

    if (actor->sprout > 0) {
        TOUCH_OFF(actor, TOUCH_SIDES);
        return 0;
    }

    if (unstuck && touching_solid(Radd(actor->box, actor->pos), SOL_SOLID)) {
        Fixed shift = ANY_FLAG(actor, FLG_X_FLIP) ? Fx1 : -Fx1;
        if (ANY_FLAG(actor, FLG_X_FLIP)) {
            if (touching_solid(BOX_OUTLINE_RIGHT(actor), SOL_SOLID)
                && !touching_solid(BOX_OUTLINE_LEFT(actor), SOL_SOLID))
            {
                shift = -shift;
            }
        } else if (touching_solid(BOX_OUTLINE_LEFT(actor), SOL_SOLID)
                   && !touching_solid(BOX_OUTLINE_RIGHT(actor), SOL_SOLID))
        {
            shift = -shift;
        }

        move_actor(actor, Vadd(actor->pos, (FVec2){shift, Fx0}));
        actor->vel.x = actor->vel.y = Fx0;
        TOUCH_ON(actor, TOUCH_STUCK);

        return touching_solid(Radd(actor->box, actor->pos), SOL_HAZARD);
    }

    TOUCH_ON(actor, TOUCH_DISPLACEABLE);
    SolidFlags result = 0;

    const GameActor* platform = get_actor(actor->platform);
    if (platform != NULL) {
        actor->platform = NULL_ACTOR;

        const FVec2 avel = actor->vel;
        FVec2 pvel = Vsub(platform->pos, platform->last_pos);

        // GROSS HACK: Don't apply platform Y delta if it's a solid block.
        //             The block will likely push the displacing actor by
        //             itself anyway.
        if (pvel.y < Fx0 && ACTOR_IS_SOLID(platform, SOL_SOLID))
            pvel.y = Fx0;

        actor->vel = pvel;
        result |= displace_actor(actor, Fx0, FALSE);
        actor->vel = avel;

        if (actor->platform == platform->id) {
            if (!Rcollide(Radd(Radd(actor->box, actor->pos), (FVec2){pvel.x, pvel.y + Fx1}),
                    Radd(platform->box, platform->pos)))
            {
                actor->platform = NULL_ACTOR;
            }
        }
    }

    FVec2 npos = actor->pos;
    TOUCH_OFF(actor, TOUCH_SIDES);

    // Horizontal collision
    if (actor->vel.x != Fx0) {
        npos.x += actor->vel.x;
        FRect abox = Radd(actor->box, npos);
        Bool climbed = FALSE, stop = FALSE;

        Sint32 cx1 = (abox.start.x - CELL_SIZE) / CELL_SIZE, cy1 = (abox.start.y - CELL_SIZE) / CELL_SIZE;
        Sint32 cx2 = (abox.end.x + CELL_SIZE) / CELL_SIZE, cy2 = (abox.end.y + CELL_SIZE) / CELL_SIZE;
        cx1 = SDL_clamp(cx1, 0, MAX_CELLS - 1);
        cy1 = SDL_clamp(cy1, 0, MAX_CELLS - 1);
        cx2 = SDL_clamp(cx2, 0, MAX_CELLS - 1);
        cy2 = SDL_clamp(cy2, 0, MAX_CELLS - 1);

        const Bool right = actor->vel.x > Fx0;
        for (Sint32 cx = cx1; cx <= cx2; cx++) {
            for (Sint32 cy = cy1; cy <= cy2; cy++) {
                GameActor* next = get_actor(game_state->grid[cx + (cy * MAX_CELLS)]);
                while (next != NULL) {
                    GameActor* displacer = next;
                    next = get_actor(next->previous_cell);

                    if (actor == displacer || ANY_FLAG(displacer, FLG_DESTROY))
                        continue;

                    const SolidFlags solid = ACTOR_GET_SOLID(displacer);
                    if (!(solid & (SOL_SOLID | SOL_LEFT | SOL_RIGHT))
                        || (right && (solid & SOL_SLOPE_LEFT) == SOL_SLOPE_LEFT)
                        || (!right && (solid & SOL_SLOPE_RIGHT) == SOL_SLOPE_RIGHT))
                    {
                        continue;
                    }

                    const FRect dbox = Radd(displacer->box, displacer->pos);
                    if (!Rcollide(abox, dbox))
                        continue;

                    if ((solid & (SOL_SOLID | SOL_TOP)) && actor->vel.y >= Fx0
                        && (npos.y + actor->box.end.y - climb) < dbox.start.y)
                    {
                        const Fixed step = dbox.start.y - actor->box.end.y;
                        const FRect sbox = Radd(actor->box, (FVec2){npos.x + (right ? 1 : -1), step});

                        if (!touching_solid(sbox,
                                SOL_SOLID | ((actor->vel.x > Fx0) ? SOL_LEFT : ((actor->vel.x < Fx0) ? SOL_RIGHT : 0))))
                        {
                            ACTOR_CALL(displacer, on_top, actor);
                            if (!ACTOR_IS_SOLID(displacer, SOL_GHOST)) {
                                npos.y = step;
                                actor->vel.y = Fx0;
                                TOUCH_ON(actor, TOUCH_BOTTOM);

                                climbed = TRUE;
                                goto climbed;
                            }
                        }
                    }

                    if (right) {
                        if ((solid & SOL_SOLID)
                            || ((solid & SOL_LEFT) && (npos.x + actor->box.end.x - actor->vel.x) <= dbox.start.x))
                        {
                            ACTOR_CALL(displacer, on_left, actor);
                            if (!ACTOR_IS_SOLID(displacer, SOL_GHOST)) {
                                npos.x = Fmin(npos.x, dbox.start.x - actor->box.end.x);
                                stop |= actor->vel.x >= Fx0;
                            }
                        }
                    } else if ((solid & SOL_SOLID)
                               || ((solid & SOL_RIGHT) && (npos.x + actor->box.start.x - actor->vel.x) >= dbox.end.x))
                    {
                        ACTOR_CALL(displacer, on_right, actor);
                        if (!ACTOR_IS_SOLID(displacer, SOL_GHOST)) {
                            npos.x = Fmax(npos.x, dbox.end.x - actor->box.start.x);
                            stop |= actor->vel.x <= Fx0;
                        }
                    }

                    climbed = FALSE;
                }
            }
        }

        abox = Radd(actor->box, npos);
        for (Uint8 i = 0; i < level_info->num_collisions; i++) {
            const CollisionMap* cmap = &level_info->collisions[i];
            if (!Rcollide(abox, cmap->bounds))
                continue;

            const FRect orect = Rsub(abox, cmap->bounds.start);
            Sint32 cx1 = (orect.start.x - cmap->cell_size.x) / cmap->cell_size.x,
                   cy1 = (orect.start.y - cmap->cell_size.y) / cmap->cell_size.y;
            Sint32 cx2 = (orect.end.x + cmap->cell_size.x) / cmap->cell_size.x,
                   cy2 = (orect.end.y + cmap->cell_size.y) / cmap->cell_size.y;
            cx1 = SDL_clamp(cx1, 0, cmap->size[0] - 1);
            cy1 = SDL_clamp(cy1, 0, cmap->size[1] - 1);
            cx2 = SDL_clamp(cx2, 0, cmap->size[0] - 1);
            cy2 = SDL_clamp(cy2, 0, cmap->size[1] - 1);

            for (Sint32 cx = cx1; cx <= cx2; cx++) {
                for (Sint32 cy = cy1; cy <= cy2; cy++) {
                    const SolidFlags solid = cmap->grid[cx + (cy * cmap->size[0])];
                    if (!(solid & (SOL_SOLID | SOL_LEFT | SOL_RIGHT))
                        || (right && (solid & SOL_SLOPE_LEFT) == SOL_SLOPE_LEFT)
                        || (!right && (solid & SOL_SLOPE_RIGHT) == SOL_SLOPE_RIGHT))
                    {
                        continue;
                    }

                    const FVec2 cpos
                        = Vadd(cmap->bounds.start, (FVec2){cx * cmap->cell_size.x, cy * cmap->cell_size.y});
                    const FRect cbox = (FRect){cpos, Vadd(cpos, cmap->cell_size)};
                    if (!Rcollide(abox, cbox))
                        continue;

                    if ((solid & (SOL_SOLID | SOL_TOP)) && actor->vel.y >= Fx0
                        && (npos.y + actor->box.end.y - climb) < cbox.start.y)
                    {
                        const Fixed step = cbox.start.y - actor->box.end.y;
                        const FRect sbox = Radd(actor->box, (FVec2){npos.x + (right ? 1 : -1), step});

                        if (!touching_solid(sbox,
                                SOL_SOLID | ((actor->vel.x > Fx0) ? SOL_LEFT : ((actor->vel.x < Fx0) ? SOL_RIGHT : 0))))
                        {
                            npos.y = step;
                            actor->vel.y = Fx0;
                            TOUCH_ON(actor, TOUCH_BOTTOM);

                            climbed = TRUE;
                            goto climbed;
                        }
                    }

                    if (right) {
                        if ((solid & SOL_SOLID)
                            || ((solid & SOL_LEFT) && (npos.x + actor->box.end.x - actor->vel.x) <= cbox.start.x))
                        {
                            npos.x = Fmin(npos.x, cbox.start.x - actor->box.end.x);
                            stop |= actor->vel.x >= Fx0;
                        }
                    } else if ((solid & SOL_SOLID)
                               || ((solid & SOL_RIGHT) && (npos.x + actor->box.start.x - actor->vel.x) >= cbox.end.x))
                    {
                        npos.x = Fmax(npos.x, cbox.end.x - actor->box.start.x);
                        stop |= actor->vel.x <= Fx0;
                    }

                    climbed = FALSE;
                }
            }
        }

    climbed:
        if (stop) {
            if (!climbed)
                TOUCH_ON(actor, right ? TOUCH_RIGHT : TOUCH_LEFT);
            actor->vel.x = Fx0;
        }
    }

    // Vertical collision
    if (actor->vel.y != Fx0) {
        npos.y += actor->vel.y;
        FRect abox = Radd(actor->box, npos);
        Bool stop = FALSE;

        Sint32 cx1 = (abox.start.x - CELL_SIZE) / CELL_SIZE, cy1 = (abox.start.y - CELL_SIZE) / CELL_SIZE;
        Sint32 cx2 = (abox.end.x + CELL_SIZE) / CELL_SIZE, cy2 = (abox.end.y + CELL_SIZE) / CELL_SIZE;
        cx1 = SDL_clamp(cx1, 0, MAX_CELLS - 1);
        cy1 = SDL_clamp(cy1, 0, MAX_CELLS - 1);
        cx2 = SDL_clamp(cx2, 0, MAX_CELLS - 1);
        cy2 = SDL_clamp(cy2, 0, MAX_CELLS - 1);

        const Bool up = actor->vel.y < Fx0;
        for (Sint32 cx = cx1; cx <= cx2; cx++) {
            for (Sint32 cy = cy1; cy <= cy2; cy++) {
                GameActor* next = get_actor(game_state->grid[cx + (cy * MAX_CELLS)]);
                while (next != NULL) {
                    GameActor* displacer = next;
                    next = get_actor(next->previous_cell);

                    if (actor == displacer || ANY_FLAG(displacer, FLG_DESTROY))
                        continue;

                    const SolidFlags solid = ACTOR_GET_SOLID(displacer);
                    if (!(solid & (SOL_SOLID | SOL_TOP | SOL_BOTTOM)))
                        continue;

                    const FRect dbox = Radd(displacer->box, displacer->pos);

                    FRect test = dbox;
                    if ((solid & (SOL_SLOPE | SOL_BOTTOM)) == (SOL_SLOPE | SOL_BOTTOM)) {
                        test.start.x += Fmin(actor->vel.x, Fx0);
                        test.end.x += Fmax(actor->vel.x, Fx0);
                        test.start.y -= Fabs(actor->vel.x);
                    }

                    if (!Rcollide(abox, test))
                        continue;

                    if ((solid & SOL_SLOPE) && (npos.y + actor->box.end.y - climb) < dbox.end.y) {
                        const Fixed width = dbox.end.x - dbox.start.x;
                        if (width == Fx0)
                            continue;

                        const Bool side = (solid & SOL_LEFT) == SOL_LEFT;
                        const Fixed sa = side ? dbox.start.y : dbox.end.y, sb = side ? dbox.end.y : dbox.start.y,
                                    ax = npos.x + (side ? actor->box.start.x : actor->box.end.x);

                        const Fixed slope = Flerp(sa, sb, Fclamp(Fdiv(ax - dbox.start.x, width), Fx0, Fx1)),
                                    tweak = ((solid & SOL_SLOPE_LEFT) == SOL_SLOPE_LEFT && actor->vel.x < Fx0)
                                                ? Fmax(Fabs(Fdouble(actor->vel.x)) - Fmax(actor->vel.y, Fx0), Fx0)
                                                : Fabs(actor->vel.x);
                        if ((npos.y + actor->box.end.y + tweak) > slope) {
                            ACTOR_CALL(displacer, on_top, actor);
                            if (!ACTOR_IS_SOLID(displacer, SOL_GHOST)) {
                                npos.y = slope - actor->box.end.y;
                                stop |= actor->vel.y >= Fx0;
                            }
                        }

                        continue;
                    }

                    if (up) {
                        if ((solid & SOL_SOLID)
                            || ((solid & SOL_BOTTOM) && (npos.y + actor->box.start.y - actor->vel.y) >= dbox.end.y))
                        {
                            ACTOR_CALL(displacer, on_bottom, actor);
                            if (!ACTOR_IS_SOLID(displacer, SOL_GHOST)) {
                                npos.y = Fmax(npos.y, dbox.end.y - actor->box.start.y);
                                stop |= actor->vel.y <= Fx0;
                            }
                        }
                    } else if ((solid & SOL_SOLID)
                               || ((solid & SOL_TOP)
                                   && (npos.y + actor->box.end.y - actor->vel.y) <= (dbox.start.y + climb)))
                    {
                        ACTOR_CALL(displacer, on_top, actor);
                        if (!ACTOR_IS_SOLID(displacer, SOL_GHOST)) {
                            npos.y = Fmin(npos.y, dbox.start.y - actor->box.end.y);
                            stop |= actor->vel.y >= Fx0;
                        }
                    }
                }
            }
        }

        abox = Radd(actor->box, npos);
        for (Uint8 i = 0; i < level_info->num_collisions; i++) {
            const CollisionMap* cmap = &level_info->collisions[i];
            if (!Rcollide(abox, cmap->bounds))
                continue;

            const FRect orect = Rsub(abox, cmap->bounds.start);
            cx1 = (orect.start.x - cmap->cell_size.x) / cmap->cell_size.x;
            cy1 = (orect.start.y - cmap->cell_size.y) / cmap->cell_size.y;
            cx2 = (orect.end.x + cmap->cell_size.x) / cmap->cell_size.x;
            cy2 = (orect.end.y + cmap->cell_size.y) / cmap->cell_size.y;
            cx1 = SDL_clamp(cx1, 0, cmap->size[0] - 1);
            cy1 = SDL_clamp(cy1, 0, cmap->size[1] - 1);
            cx2 = SDL_clamp(cx2, 0, cmap->size[0] - 1);
            cy2 = SDL_clamp(cy2, 0, cmap->size[1] - 1);

            for (Sint32 cx = cx1; cx <= cx2; cx++) {
                for (Sint32 cy = cy1; cy <= cy2; cy++) {
                    const SolidFlags solid = cmap->grid[cx + (cy * cmap->size[0])];
                    if (!(solid & (SOL_SOLID | SOL_TOP | SOL_BOTTOM)))
                        continue;

                    const FVec2 cpos
                        = Vadd(cmap->bounds.start, (FVec2){cx * cmap->cell_size.x, cy * cmap->cell_size.y});
                    const FRect cbox = (FRect){cpos, Vadd(cpos, cmap->cell_size)};

                    FRect test = cbox;
                    if ((solid & (SOL_SLOPE | SOL_BOTTOM)) == (SOL_SLOPE | SOL_BOTTOM)) {
                        test.start.x += Fmin(actor->vel.x, Fx0);
                        test.end.x += Fmax(actor->vel.x, Fx0);
                        test.start.y -= Fabs(actor->vel.x);
                    }

                    if (!Rcollide(abox, test))
                        continue;

                    if ((solid & SOL_SLOPE) && (npos.y + actor->box.end.y - climb) < cbox.end.y) {
                        const Fixed width = cbox.end.x - cbox.start.x;
                        if (width == Fx0)
                            continue;

                        const Bool side = (solid & SOL_LEFT) == SOL_LEFT;
                        const Fixed sa = side ? cbox.start.y : cbox.end.y, sb = side ? cbox.end.y : cbox.start.y,
                                    ax = npos.x + (side ? actor->box.start.x : actor->box.end.x);

                        const Fixed slope = Flerp(sa, sb, Fclamp(Fdiv(ax - cbox.start.x, width), Fx0, Fx1)),
                                    tweak = ((solid & SOL_SLOPE_LEFT) == SOL_SLOPE_LEFT && actor->vel.x < Fx0)
                                                ? Fmax(Fabs(Fdouble(actor->vel.x)) - Fmax(actor->vel.y, Fx0), Fx0)
                                                : Fabs(actor->vel.x);
                        if ((npos.y + actor->box.end.y + tweak) > slope) {
                            npos.y = slope - actor->box.end.y;
                            stop |= actor->vel.y >= Fx0;
                        }

                        continue;
                    }

                    if (up) {
                        if ((solid & SOL_SOLID)
                            || ((solid & SOL_BOTTOM) && (npos.y + actor->box.start.y - actor->vel.y) >= cbox.end.y))
                        {
                            npos.y = Fmax(npos.y, cbox.end.y - actor->box.start.y);
                            stop |= actor->vel.y <= Fx0;
                        }
                    } else if ((solid & SOL_SOLID)
                               || ((solid & SOL_TOP)
                                   && (npos.y + actor->box.end.y - actor->vel.y) <= (cbox.start.y + climb)))
                    {
                        npos.y = Fmin(npos.y, cbox.start.y - actor->box.end.y);
                        stop |= actor->vel.y >= Fx0;
                    }
                }
            }
        }

        if (stop) {
            TOUCH_ON(actor, (actor->vel.y < Fx0) ? TOUCH_TOP : TOUCH_BOTTOM);
            actor->vel.y = Fx0;
        }
    }

    move_actor(actor, npos);
    return result | touching_solid(Radd(actor->box, npos), SOL_HAZARD);
}
// NOLINTEND(misc-no-recursion)

SolidFlags displace_actor_soft(GameActor* actor) {
    if (actor == NULL)
        return 0;

    if (actor->sprout > 0) {
        TOUCH_OFF(actor, TOUCH_SIDES);
        return 0;
    }

    TOUCH_ON(actor, TOUCH_DISPLACEABLE);

    const FVec2 npos = Vadd(actor->pos, actor->vel);
    const FRect abox = Radd(actor->box, npos);
    TOUCH_OFF(actor, TOUCH_SIDES);

    // Horizontal collision
    if (actor->vel.x != Fx0) {
        Sint32 cx1 = (abox.start.x - CELL_SIZE) / CELL_SIZE, cy1 = (abox.start.y - CELL_SIZE) / CELL_SIZE;
        Sint32 cx2 = (abox.end.x + CELL_SIZE) / CELL_SIZE, cy2 = (abox.end.y + CELL_SIZE) / CELL_SIZE;
        cx1 = SDL_clamp(cx1, 0, MAX_CELLS - 1);
        cy1 = SDL_clamp(cy1, 0, MAX_CELLS - 1);
        cx2 = SDL_clamp(cx2, 0, MAX_CELLS - 1);
        cy2 = SDL_clamp(cy2, 0, MAX_CELLS - 1);

        const Bool right = actor->vel.x > Fx0;
        for (Sint32 cx = cx1; cx <= cx2; cx++) {
            for (Sint32 cy = cy1; cy <= cy2; cy++) {
                GameActor* next = get_actor(game_state->grid[cx + (cy * MAX_CELLS)]);
                while (next != NULL) {
                    GameActor* displacer = next;
                    next = get_actor(next->previous_cell);

                    if (actor == displacer || ANY_FLAG(displacer, FLG_DESTROY))
                        continue;

                    const SolidFlags solid = ACTOR_GET_SOLID(displacer);
                    if (!(solid & (SOL_SOLID | SOL_LEFT | SOL_RIGHT))
                        || (right && (solid & SOL_SLOPE_LEFT) == SOL_SLOPE_LEFT)
                        || (!right && (solid & SOL_SLOPE_RIGHT) == SOL_SLOPE_RIGHT))
                    {
                        continue;
                    }

                    const FRect dbox = Radd(displacer->box, displacer->pos);
                    if (!Rcollide(abox, dbox))
                        continue;

                    if (right) {
                        if ((solid & SOL_SOLID)
                            || ((solid & SOL_LEFT) && (npos.x + actor->box.end.x - actor->vel.x) <= dbox.start.x))
                        {
                            ACTOR_CALL(displacer, on_left, actor);
                            if (!ACTOR_IS_SOLID(displacer, SOL_GHOST))
                                TOUCH_ON(actor, TOUCH_RIGHT);
                        }
                    } else if ((solid & SOL_SOLID)
                               || ((solid & SOL_RIGHT) && (npos.x + actor->box.start.x - actor->vel.x) >= dbox.end.x))
                    {
                        ACTOR_CALL(displacer, on_right, actor);
                        if (!ACTOR_IS_SOLID(displacer, SOL_GHOST))
                            TOUCH_ON(actor, TOUCH_LEFT);
                    }
                }
            }
        }

        for (Uint8 i = 0; i < level_info->num_collisions; i++) {
            const CollisionMap* cmap = &level_info->collisions[i];
            if (!Rcollide(abox, cmap->bounds))
                continue;

            const FRect orect = Rsub(abox, cmap->bounds.start);
            Sint32 cx1 = (orect.start.x - cmap->cell_size.x) / cmap->cell_size.x,
                   cy1 = (orect.start.y - cmap->cell_size.y) / cmap->cell_size.y;
            Sint32 cx2 = (orect.end.x + cmap->cell_size.x) / cmap->cell_size.x,
                   cy2 = (orect.end.y + cmap->cell_size.y) / cmap->cell_size.y;
            cx1 = SDL_clamp(cx1, 0, cmap->size[0] - 1);
            cy1 = SDL_clamp(cy1, 0, cmap->size[1] - 1);
            cx2 = SDL_clamp(cx2, 0, cmap->size[0] - 1);
            cy2 = SDL_clamp(cy2, 0, cmap->size[1] - 1);

            for (Sint32 cx = cx1; cx <= cx2; cx++) {
                for (Sint32 cy = cy1; cy <= cy2; cy++) {
                    const SolidFlags solid = cmap->grid[cx + (cy * cmap->size[0])];
                    if (!(solid & (SOL_SOLID | SOL_LEFT | SOL_RIGHT))
                        || (right && (solid & SOL_SLOPE_LEFT) == SOL_SLOPE_LEFT)
                        || (!right && (solid & SOL_SLOPE_RIGHT) == SOL_SLOPE_RIGHT))
                    {
                        continue;
                    }

                    const FVec2 cpos
                        = Vadd(cmap->bounds.start, (FVec2){cx * cmap->cell_size.x, cy * cmap->cell_size.y});
                    const FRect cbox = (FRect){cpos, Vadd(cpos, cmap->cell_size)};
                    if (!Rcollide(abox, cbox))
                        continue;

                    if (right) {
                        if ((solid & SOL_SOLID)
                            || ((solid & SOL_LEFT) && (npos.x + actor->box.end.x - actor->vel.x) <= cbox.start.x))
                        {
                            TOUCH_ON(actor, TOUCH_RIGHT);
                        }
                    } else if ((solid & SOL_SOLID)
                               || ((solid & SOL_RIGHT) && (npos.x + actor->box.start.x - actor->vel.x) >= cbox.end.x))
                    {
                        TOUCH_ON(actor, TOUCH_LEFT);
                    }
                }
            }
        }
    }

    // Vertical collision
    if (actor->vel.y != Fx0) {
        Sint32 cx1 = (abox.start.x - CELL_SIZE) / CELL_SIZE, cy1 = (abox.start.y - CELL_SIZE) / CELL_SIZE;
        Sint32 cx2 = (abox.end.x + CELL_SIZE) / CELL_SIZE, cy2 = (abox.end.y + CELL_SIZE) / CELL_SIZE;
        cx1 = SDL_clamp(cx1, 0, MAX_CELLS - 1);
        cy1 = SDL_clamp(cy1, 0, MAX_CELLS - 1);
        cx2 = SDL_clamp(cx2, 0, MAX_CELLS - 1);
        cy2 = SDL_clamp(cy2, 0, MAX_CELLS - 1);

        for (Sint32 cx = cx1; cx <= cx2; cx++) {
            for (Sint32 cy = cy1; cy <= cy2; cy++) {
                GameActor* next = get_actor(game_state->grid[cx + (cy * MAX_CELLS)]);
                while (next != NULL) {
                    GameActor* displacer = next;
                    next = get_actor(next->previous_cell);

                    if (actor == displacer || ANY_FLAG(displacer, FLG_DESTROY))
                        continue;

                    const SolidFlags solid = ACTOR_GET_SOLID(displacer);
                    if (!(solid & (SOL_SOLID | SOL_TOP | SOL_BOTTOM)))
                        continue;

                    const FRect dbox = Radd(displacer->box, displacer->pos);
                    if (!Rcollide(abox, dbox))
                        continue;

                    if (solid & SOL_SLOPE) {
                        if (actor->vel.y < Fx0) {
                            if ((solid & SOL_BOTTOM) && npos.y >= dbox.end.y) {
                                ACTOR_CALL(displacer, on_bottom, actor);
                                if (!ACTOR_IS_SOLID(displacer, SOL_GHOST))
                                    TOUCH_ON(actor, TOUCH_TOP);
                            }
                        } else {
                            const Fixed width = dbox.end.x - dbox.start.x;
                            if (width == Fx0)
                                continue;

                            const Bool side = (solid & SOL_LEFT) == SOL_LEFT;
                            const Fixed sa = side ? dbox.start.y : dbox.end.y, sb = side ? dbox.end.y : dbox.start.y,
                                        ax = npos.x + (side ? actor->box.start.x : actor->box.end.x);

                            const Fixed slope = Flerp(sa, sb, Fclamp(Fdiv(ax - dbox.start.x, width), Fx0, Fx1));
                            if ((npos.y + actor->box.end.y + Fabs(actor->vel.x)) >= slope) {
                                ACTOR_CALL(displacer, on_top, actor);
                                if (!ACTOR_IS_SOLID(displacer, SOL_GHOST))
                                    TOUCH_ON(actor, TOUCH_BOTTOM);
                            }
                        }

                        continue;
                    }

                    if (actor->vel.y < Fx0) {
                        if ((solid & SOL_SOLID)
                            || ((solid & SOL_BOTTOM) && (npos.y + actor->box.start.y - actor->vel.y) >= dbox.end.y))
                        {
                            ACTOR_CALL(displacer, on_bottom, actor);
                            if (!ACTOR_IS_SOLID(displacer, SOL_GHOST))
                                TOUCH_ON(actor, TOUCH_TOP);
                        }
                    } else if ((solid & SOL_SOLID)
                               || ((solid & SOL_TOP) && (npos.y + actor->box.end.y - actor->vel.y) <= dbox.start.y))
                    {
                        ACTOR_CALL(displacer, on_top, actor);
                        if (!ACTOR_IS_SOLID(displacer, SOL_GHOST))
                            TOUCH_ON(actor, TOUCH_BOTTOM);
                    }
                }
            }
        }

        for (Uint8 i = 0; i < level_info->num_collisions; i++) {
            const CollisionMap* cmap = &level_info->collisions[i];
            if (!Rcollide(abox, cmap->bounds))
                continue;

            const FRect orect = Rsub(abox, cmap->bounds.start);
            cx1 = (orect.start.x - cmap->cell_size.x) / cmap->cell_size.x;
            cy1 = (orect.start.y - cmap->cell_size.y) / cmap->cell_size.y;
            cx2 = (orect.end.x + cmap->cell_size.x) / cmap->cell_size.x;
            cy2 = (orect.end.y + cmap->cell_size.y) / cmap->cell_size.y;
            cx1 = SDL_clamp(cx1, 0, cmap->size[0] - 1);
            cy1 = SDL_clamp(cy1, 0, cmap->size[1] - 1);
            cx2 = SDL_clamp(cx2, 0, cmap->size[0] - 1);
            cy2 = SDL_clamp(cy2, 0, cmap->size[1] - 1);

            for (Sint32 cx = cx1; cx <= cx2; cx++) {
                for (Sint32 cy = cy1; cy <= cy2; cy++) {
                    const SolidFlags solid = cmap->grid[cx + (cy * cmap->size[0])];
                    if (!(solid & (SOL_SOLID | SOL_TOP | SOL_BOTTOM)))
                        continue;

                    const FVec2 cpos
                        = Vadd(cmap->bounds.start, (FVec2){cx * cmap->cell_size.x, cy * cmap->cell_size.y});
                    const FRect cbox = (FRect){cpos, Vadd(cpos, cmap->cell_size)};
                    if (!Rcollide(abox, cbox))
                        continue;

                    if (solid & SOL_SLOPE) {
                        if (actor->vel.y < Fx0) {
                            if ((solid & SOL_BOTTOM) && npos.y >= cbox.end.y)
                                TOUCH_ON(actor, TOUCH_TOP);
                        } else {
                            const Fixed width = Fabs(cbox.end.x - cbox.start.x);
                            if (width == Fx0)
                                continue;

                            const Bool side = (solid & SOL_LEFT) == SOL_LEFT;
                            const Fixed sa = side ? cbox.start.y : cbox.end.y, sb = side ? cbox.end.y : cbox.start.y,
                                        ax = npos.x + (side ? actor->box.start.x : actor->box.end.x);

                            const Fixed slope = Flerp(sa, sb, Fclamp(Fdiv(ax - cbox.start.x, width), Fx0, Fx1));
                            if ((npos.y + actor->box.end.y + Fabs(actor->vel.x)) >= slope)
                                TOUCH_ON(actor, TOUCH_BOTTOM);
                        }

                        continue;
                    }

                    if (actor->vel.y < Fx0) {
                        if ((solid & SOL_SOLID)
                            || ((solid & SOL_BOTTOM) && (npos.y + actor->box.start.y - actor->vel.y) >= cbox.end.y))
                        {
                            TOUCH_ON(actor, TOUCH_TOP);
                        }
                    } else if ((solid & SOL_SOLID)
                               || ((solid & SOL_TOP) && (npos.y + actor->box.end.y - actor->vel.y) <= cbox.start.y))
                    {
                        TOUCH_ON(actor, TOUCH_BOTTOM);
                    }
                }
            }
        }
    }

    move_actor(actor, npos);
    return touching_solid(Radd(actor->box, npos), SOL_HAZARD);
}

void draw_actor(const GameActor* actor, const char* sprite, Bool antijitter) {
    if (actor == NULL || !ANY_FLAG(actor, FLG_VISIBLE))
        return;

    FVec2 ipos = get_interp(actor);
    Fixed depth = actor->depth;
    if (actor->sprout > 0) {
        ipos.y += Int2Fx(actor->sprout);
        depth = Fmax(depth, Int2Fx(21));
    }

    if (antijitter) {
        const FVec2 cpos = videostate()->camera.pos;
        const Sint32 ax = Fx2Int(ipos.x - Ffrac(cpos.x)), ay = Fx2Int(ipos.y - Ffrac(cpos.y));
        batch_pos(B_F3(ax, ay, Fx2Float(depth)));
    } else {
        const Sint32 ax = Fx2Int(ipos.x), ay = Fx2Int(ipos.y);
        batch_pos(B_F3(ax, ay, Fx2Float(depth)));
    }
    batch_flip(B_B2(ANY_FLAG(actor, FLG_X_FLIP), ANY_FLAG(actor, FLG_Y_FLIP)));
    batch_sprite(sprite);
}

void draw_dead_actor(const GameActor* actor) {
    const ActorType type = VAL(actor, DEAD_TYPE);
    if (ACTORS[type] != NULL && ACTORS[type]->draw_dead != NULL)
        ACTORS[type]->draw_dead(actor);
}

/// Produces an exclusive random number.
///
/// Based on https://github.com/libsdl-org/SDL/blob/fe1918a47fb8b13a76a96fd1f07e1f3ff941a4e1/src/stdlib/SDL_random.c#L91
Sint32 rng(Sint32 n) {
    if (n <= 0)
        return 0;

    game_state->seed = (game_state->seed * 4280078389ULL) + 5ULL;

    const Uint64 val = (Uint64)((Uint32)(game_state->seed >> 16)) * (Uint32)n;
    return (Sint32)(val >> 32);
}

// ======
// INTERP
// ======

#define BAD_ACTOR(actor) ((actor) == NULL || (actor)->id < 0 || (actor)->id >= MAX_ACTORS)

const FVec2 get_interp(const GameActor* actor) {
    return (BAD_ACTOR(actor)) ? (FVec2){Fx0, Fx0} : interp_state->actors[actor->id].current;
}

void skip_interp(const GameActor* actor) {
    if (BAD_ACTOR(actor))
        return;

    InterpActor* iactor = &interp_state->actors[actor->id];
    iactor->type = actor->type;
    iactor->from = iactor->to = iactor->current = actor->pos;
}

void align_interp(const GameActor* actor, const GameActor* from) {
    if (BAD_ACTOR(actor) || BAD_ACTOR(from))
        return;

    InterpActor *iactor = &interp_state->actors[actor->id], *ifrom = &interp_state->actors[from->id];
    iactor->from = ifrom->from;
    iactor->to = ifrom->to;
    iactor->current = ifrom->current;
}

#undef BAD_ACTOR
