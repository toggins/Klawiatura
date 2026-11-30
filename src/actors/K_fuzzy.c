#include "K_audio.h"
#include "K_game.h"
#include "K_string.h"
#include "K_video.h"

enum {
    VAL_FUZZY_Y,
    VAL_FUZZY_ANGLE,
    VAL_FUZZY_INJECT,
    VAL_FUZZY_FRAME,

    VAL_FUZZY_SPAWN = 0,
    VAL_FUZZY_SPAWN_X_START,
    VAL_FUZZY_SPAWN_Y_START,
    VAL_FUZZY_SPAWN_X_END,
    VAL_FUZZY_SPAWN_Y_END,
};

#define FLG_FUZZY_INJECT CUSTOM_FLAG(0)

/* =====
   FUZZY
   ===== */

static void load() {
    load_sprite_num("enemies/fuzzy/%u", 3, AKL_NEVER);
    load_sound("fuzzy", AKL_NEVER);
    load_track("yi/flower_garden_fuzzy", AKL_NEVER);
}

static void create(GameActor* actor) {
    actor->box.start.x = Int2Fx(-24);
    actor->box.start.y = Int2Fx(-20);
    actor->box.end.x = Int2Fx(25);
    actor->box.end.y = Int2Fx(26);

    actor->depth = 196609;

    VAL(actor, FUZZY_Y) = actor->pos.y;
}

static void tick(GameActor* actor) {
    VAL(actor, FUZZY_FRAME) += 11;

    if (ANY_FLAG(actor, FLG_FUZZY_INJECT)) {
        GamePlayer* junkie = get_player(actor->player);
        if (junkie == NULL) {
            FLAG_ON(actor, FLG_DESTROY);
        } else {
            if (junkie->fuzzy < 600)
                junkie->fuzzy += 6;

            if (++VAL(actor, FUZZY_INJECT) >= 50)
                FLAG_ON(actor, FLG_DESTROY);
        }

        return;
    }

    move_actor(actor, (FVec2){actor->pos.x + actor->vel.x,
                          VAL(actor, FUZZY_Y) + Fmul(Fmul(actor->vel.x, Int2Fx(64)), -Fsin(VAL(actor, FUZZY_ANGLE)))});
    VAL(actor, FUZZY_ANGLE) = Fmod(VAL(actor, FUZZY_ANGLE) + 1144, Fx2Pi);

    if (!in_any_view(actor->pos, Int2Fx(-256), VEF_ALL))
        FLAG_ON(actor, FLG_DESTROY);
}

static void draw(const GameActor* actor) {
    if (!ANY_FLAG(actor, FLG_FUZZY_INJECT)) {
        batch_reset();
        draw_actor(actor, fmt("enemies/fuzzy/%i", (VAL(actor, FUZZY_FRAME) / 100) % 3), FALSE);
    }
}

static void collide(GameActor* actor, GameActor* from) {
    if (from->type == ACT_PLAYER && !ANY_FLAG(actor, FLG_FUZZY_INJECT)) {
        actor->player = from->player;
        FLAG_ON(actor, FLG_FUZZY_INJECT);

        GameActor* explode = create_actor(ACT_EXPLODE, actor->pos);
        if (explode != NULL)
            align_interp(explode, actor);

        play_state_sound("fuzzy", PLAY_POS, A_ACTOR(actor));
    }
}

const ActorTable TAB_FUZZY = {
    .load = load,
    .create = create,
    .tick = tick,
    .draw = draw,
    .collide = collide,
};

/* =============
   FUZZY SPAWNER
   ============= */

static void load_spawner() {
    load_actor(ACT_FUZZY);
}

static void create_spawner(GameActor* actor) {
    actor->vel.x = -Fx1;

    VAL(actor, FUZZY_SPAWN) = 100;

    FLAG_OFF(actor, FLG_VISIBLE);
}

static void tick_spawner(GameActor* actor) {
    if (VAL(actor, FUZZY_SPAWN) > 1 && (gamestate()->time % VAL(actor, FUZZY_SPAWN)) > 0)
        return;

    const PlayerID num_players = gamecontext()->num_players;
    if (get_num_actors(ACT_FUZZY) >= ((ActorID)num_players * 6))
        return;

    FVec2 fpos = (FVec2){(actor->vel.x <= Fx0) ? FxLower : FxUpper, (actor->vel.y <= Fx0) ? FxLower : FxUpper};
    for (PlayerID i = 0; i < num_players; i++) {
        const GamePlayer* player = get_player(i);
        if (player == NULL)
            continue;

        if (VAL(actor, FUZZY_SPAWN_X_START) != VAL(actor, FUZZY_SPAWN_X_END)) {
            if (player->pos.x <= VAL(actor, FUZZY_SPAWN_X_START) || player->pos.x >= VAL(actor, FUZZY_SPAWN_X_END))
                continue;
        }
        if (VAL(actor, FUZZY_SPAWN_Y_START) != VAL(actor, FUZZY_SPAWN_Y_END)) {
            if (player->pos.y <= VAL(actor, FUZZY_SPAWN_Y_START) || player->pos.y >= VAL(actor, FUZZY_SPAWN_Y_END))
                continue;
        }

        FVec2 cpos = get_player_view(player);
        fpos.x = (actor->vel.x <= Fx0) ? Fmax(fpos.x, cpos.x + F_SCREEN_WIDTH + Int2Fx(60))
                                       : Fmin(fpos.x, cpos.x - Int2Fx(60));
        fpos.y = (actor->vel.y <= Fx0) ? Fmax(fpos.y, cpos.y) : Fmin(fpos.y, cpos.y);
    }

    if (fpos.x <= FxLower || fpos.x >= FxUpper || fpos.y <= FxLower || fpos.y >= FxUpper)
        return;

    fpos.y += Int2Fx(50 + rng(300));

    GameActor* fuzzy = create_actor(ACT_FUZZY, fpos);
    if (fuzzy != NULL)
        fuzzy->vel.x = Fmul(Fx1 + (rng(12) * 8192), actor->vel.x);
}

const ActorTable TAB_FUZZY_SPAWNER = {
    .load = load_spawner,
    .create = create_spawner,
    .tick = tick_spawner,
};
