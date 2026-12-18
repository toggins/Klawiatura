#include "K_string.h"
#include "K_video.h"

#include "actors/K_screen.h"

/* ==========
   AUTOSCROLL
   ========== */

static void cleanup_autoscroll(GameActor* actor) {
    GameState* game_state = gamestate();
    if (game_state->autoscroll == actor->id)
        game_state->autoscroll = NULL_ACTOR;
}

static void load_autoscroll() {
    if (gamecontext()->num_players > 1)
        load_sprite_num("markers/platform/cloud/%u", 4, AKL_NEVER);
}

static void load_autoscroll_special(const GameActor* actor) {
    if (ANY_FLAG(actor, FLG_SCROLL_TANKS))
        load_sprite("markers/tanks_ground", AKL_NEVER);
}

static void create_autoscroll(GameActor* actor) {
    actor->depth = 1310719;
}

static void pre_tick_autoscroll(GameActor* actor) {
    GameState* game_state = gamestate();

    if (game_state->time == 0 && !ANY_FLAG(actor, FLG_SCROLL_TANKS))
        FLAG_OFF(actor, FLG_VISIBLE);

    if (game_state->autoscroll == actor->id) {
        FVec2 npos = Vadd(actor->pos, actor->vel);
        if (!ANY_FLAG(actor, FLG_SCROLL_BOWSER | FLG_SCROLL_TANKS) && get_sequence()->type == GS_WIN) {
            if (actor->vel.x != Fx0)
                npos.x += (actor->vel.x > Fx0) ? Int2Fx(4) : Int2Fx(-4);
            if (actor->vel.y != Fx0)
                npos.y += (actor->vel.y > Fx0) ? Int2Fx(4) : Int2Fx(-4);
        }

        const LevelInfo* level_info = levelinfo();
        move_actor(actor, Vclamp(npos, level_info->bounds.start, Vsub(level_info->bounds.end, F_SCREEN)));
        return;
    }

    const GamePlayer* player = NULL;
    const PlayerID num_players = gamecontext()->num_players;
    for (PlayerID i = 0; i < num_players; i++) {
        player = get_player(i);
        if (player == NULL)
            continue;

        if (ANY_FLAG(actor, FLG_SCROLL_BOWSER)) {
            if (player->pos.x > actor->pos.x)
                break;
        } else if (in_player_view(player, actor->pos, -1, VEF_ALL)) {
            break;
        }

        player = NULL;
    }

    if (player == NULL)
        return;

    GameActor* autoscroll = get_actor(game_state->autoscroll);
    if (autoscroll == NULL) {
        if (ANY_FLAG(actor, FLG_SCROLL_BOWSER)) {
            move_actor(actor, get_player_view(player));
            skip_interp(actor);
        }

        game_state->autoscroll = actor->id;
        autoscroll = actor;
    } else {
        autoscroll->vel = actor->vel;
        VAL(autoscroll, SCROLL_TRACK) = VAL(actor, SCROLL_TRACK);
        autoscroll->flags = actor->flags;
        FLAG_ON(actor, FLG_DESTROY);
    }

    for (PlayerID i = 0; i < num_players; i++) {
        GamePlayer* oplayer = get_player(i);
        if (oplayer == NULL)
            continue;

        set_player_track(oplayer, VAL(autoscroll, SCROLL_TRACK));
        if (autoscroll->id == actor->id && oplayer->id != player->id
            && !in_player_view(oplayer, oplayer->pos, Int2Fx(-32), VEF_IGNORE_TOP))
        {
            respawn_player(oplayer);
        }
    }
}

static void draw_autoscroll(const GameActor* actor) {
    if (gamestate()->autoscroll != actor->id || !ANY_FLAG(actor, FLG_SCROLL_TANKS))
        return;

    batch_reset();
    const FVec2 pos = Vsub(videostate()->camera.pos, F_HALF_SCREEN);
    batch_pos(B_F3_XY(Fx2Int(pos.x), Fx2Int(pos.y) + SCREEN_HEIGHT - 64.f));
    batch_tile(B_B2(TRUE, FALSE));
    batch_rectangle("markers/tanks_ground", B_F2(SCREEN_WIDTH, 64.f));
    batch_tile(B_B2_FALSE);
}

const ActorTable TAB_AUTOSCROLL = {
    .create = create_autoscroll,
    .load = load_autoscroll,
    .load_special = load_autoscroll_special,
    .pre_tick = pre_tick_autoscroll,
    .draw = draw_autoscroll,
};

/* ===========
   SECRET TEXT
   =========== */

static void create_secret_text(GameActor* actor) {
    FLAG_OFF(actor, FLG_VISIBLE);
}

static void tick_secret_text(GameActor* actor) {
    switch (VAL(actor, TEXT_ANIMATION)) {
    default: {
        break;
    }

    case TXTA_REAPPEAR: {
        move_actor(actor, (FVec2){actor->pos.x, Int2Fx(96)});
        break;
    }

    case TXTA_SMOOTH: {
        if (actor->pos.y < Int2Fx(13))
            move_actor(actor, (FVec2){actor->pos.x, Fmin(actor->pos.y + 409600, Int2Fx(13))});
        else if (actor->pos.y < Int2Fx(74))
            move_actor(actor, (FVec2){actor->pos.x, Fmin(actor->pos.y + 204800, Int2Fx(74))});
        else if (actor->pos.y < Int2Fx(118))
            move_actor(actor, (FVec2){actor->pos.x, Fmin(actor->pos.y + 81920, Int2Fx(118))});

        break;
    }
    }
}

static void draw_secret_text_hud(const GameActor* actor) {
    const char* secret = NULL;
    if (!ANY_FLAG(actor, FLG_TEXT_STARMAN)) {
        secret = get_game_secret(VAL(actor, TEXT_SECRET));
        if (secret == NULL)
            return;
    }

    batch_reset();
    const float y = Fx2Int(get_interp(actor).y);
    batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, y));
    if (ANY_FLAG(actor, FLG_TEXT_STARMAN)) {
        batch_sprite(LFMT("hud.starman.score"));
        batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, y + 4.f));
        batch_align(B_ALIGN(FA_CENTER, FA_TOP));
        batch_string("hud", 16.f, fmt("%i", VAL(actor, TEXT_SCORE)));
    } else if (secret[0] == '$') {
        batch_align(B_ALIGN_CENTER);
        batch_string("main", 24.f, LFMT(secret));
    } else {
        batch_sprite(LFMT(secret));
    }
}

const ActorTable TAB_SECRET_TEXT = {
    .create = create_secret_text,
    .tick = tick_secret_text,
    .draw_hud = draw_secret_text_hud,
};
