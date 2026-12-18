#include "K_string.h"
#include "K_video.h"

#include "actors/K_enemies.h"

enum {
    VAL_ROTODISC_LENGTH,
    VAL_ROTODISC_ANGLE,
    VAL_ROTODISC_SPEED,
    VAL_ROTODISC_OWNER,
    VAL_ROTODISC_FLOWER_LENGTH,
    VAL_ROTODISC_FLOWER_SPEED,
    VAL_ROTODISC_X_SCALE,
    VAL_ROTODISC_Y_SCALE,
    VAL_ROTODISC_ANGLE_X_SCALE,
    VAL_ROTODISC_ANGLE_Y_SCALE,
};

#define FLG_ROTODISC_FLOWER CUSTOM_FLAG(0)
#define FLG_ROTODISC_FLOWER2 CUSTOM_FLAG(1)
#define FLG_ROTODISC_ATTACH CUSTOM_FLAG(2)

/* ==============
   ROTO-DISC BALL
   ============== */

static void load_ball() {
    load_sprite("enemies/rotodisc/ball", AKL_NEVER);
    load_actor(ACT_ROTODISC);
}

static void create_ball(GameActor* actor) {
    actor->depth = 1310719;

    VAL(actor, ROTODISC_FLOWER_LENGTH) = Int2Fx(200);
    VAL(actor, ROTODISC_FLOWER_SPEED) = Int2Fx(5);
    VAL(actor, ROTODISC_X_SCALE) = VAL(actor, ROTODISC_Y_SCALE) = VAL(actor, ROTODISC_ANGLE_X_SCALE)
        = VAL(actor, ROTODISC_ANGLE_Y_SCALE) = Fx1;
}

static void tick_ball(GameActor* actor) {
    if (gamestate()->time > 0)
        return;

    GameActor* rotodisc = create_actor(ACT_ROTODISC, actor->pos);
    if (rotodisc == NULL)
        return;

    VAL(rotodisc, ROTODISC_LENGTH) = VAL(actor, ROTODISC_LENGTH);
    VAL(rotodisc, ROTODISC_ANGLE) = VAL(actor, ROTODISC_ANGLE);
    VAL(rotodisc, ROTODISC_SPEED) = VAL(actor, ROTODISC_SPEED);
    VAL(rotodisc, ROTODISC_FLOWER_LENGTH) = VAL(actor, ROTODISC_FLOWER_LENGTH);
    VAL(rotodisc, ROTODISC_FLOWER_SPEED) = VAL(actor, ROTODISC_FLOWER_SPEED);
    VAL(rotodisc, ROTODISC_X_SCALE) = VAL(actor, ROTODISC_X_SCALE);
    VAL(rotodisc, ROTODISC_Y_SCALE) = VAL(actor, ROTODISC_Y_SCALE);
    VAL(rotodisc, ROTODISC_ANGLE_X_SCALE) = VAL(actor, ROTODISC_ANGLE_X_SCALE);
    VAL(rotodisc, ROTODISC_ANGLE_Y_SCALE) = VAL(actor, ROTODISC_ANGLE_Y_SCALE);
    FLAG_ON(rotodisc, actor->flags & (FLG_ROTODISC_FLOWER | FLG_ROTODISC_FLOWER2));

    if (ANY_FLAG(actor, FLG_ROTODISC_ATTACH)) {
        FLAG_ON(rotodisc, FLG_ROTODISC_ATTACH);
        FLAG_ON(actor, FLG_DESTROY);
    } else {
        VAL(rotodisc, ROTODISC_OWNER) = actor->id;
    }
}

static void draw_ball(const GameActor* actor) {
    batch_reset();
    draw_actor(actor, "enemies/rotodisc/ball", FALSE);
}

const ActorTable TAB_ROTODISC_BALL = {
    .load = load_ball,
    .create = create_ball,
    .tick = tick_ball,
    .draw = draw_ball,
};

/* =========
   ROTO-DISC
   ========= */

static void load() {
    load_sprite_num("enemies/rotodisc/%u", 26, AKL_NEVER);
}

static void create(GameActor* actor) {
    actor->box.start.x = Int2Fx(-17);
    actor->box.start.y = Int2Fx(-15);
    actor->box.end.x = actor->box.end.y = Int2Fx(17);

    VAL(actor, ROTODISC_LENGTH) = Int2Fx(150);
    VAL(actor, ROTODISC_SPEED) = 1144;
    VAL(actor, ROTODISC_OWNER) = NULL_ACTOR;
    VAL(actor, ROTODISC_FLOWER_LENGTH) = Int2Fx(200);
    VAL(actor, ROTODISC_FLOWER_SPEED) = Int2Fx(5);
    VAL(actor, ROTODISC_X_SCALE) = VAL(actor, ROTODISC_Y_SCALE) = VAL(actor, ROTODISC_ANGLE_X_SCALE)
        = VAL(actor, ROTODISC_ANGLE_Y_SCALE) = Fx1;
}

static void tick(GameActor* actor) {
    const GameActor* owner = get_actor(VAL(actor, ROTODISC_OWNER));
    if (owner == NULL) {
        if (ANY_FLAG(actor, FLG_ROTODISC_ATTACH)) {
            const FRect abox = Radd(actor->box, actor->pos);
            for (const GameActor* neighbor = get_actor(gamestate()->grid[actor->cell]); neighbor != NULL;
                neighbor = get_actor(neighbor->previous_cell))
            {
                if (neighbor->id != actor->id && Rcollide(abox, Radd(neighbor->box, neighbor->pos))) {
                    VAL(actor, ROTODISC_OWNER) = neighbor->id;
                    owner = neighbor;

                    break;
                }
            }

            FLAG_OFF(actor, FLG_ROTODISC_ATTACH);
        }

        if (owner == NULL) {
            FLAG_ON(actor, FLG_DESTROY);
            return;
        }
    }

    move_actor(actor, Vadd(Rcenter(Radd(owner->box, owner->pos)),
                          (FVec2){
                              Fmul(Fmul(Fcos(Fmul(VAL(actor, ROTODISC_ANGLE), VAL(actor, ROTODISC_ANGLE_X_SCALE))),
                                       VAL(actor, ROTODISC_LENGTH)),
                                  VAL(actor, ROTODISC_X_SCALE)),
                              Fmul(Fmul(-Fsin(Fmul(VAL(actor, ROTODISC_ANGLE), VAL(actor, ROTODISC_ANGLE_Y_SCALE))),
                                       VAL(actor, ROTODISC_LENGTH)),
                                  VAL(actor, ROTODISC_Y_SCALE)),
                          }));

    VAL(actor, ROTODISC_ANGLE) = Fmod(VAL(actor, ROTODISC_ANGLE) + VAL(actor, ROTODISC_SPEED),
        Fdiv(Fx2Pi, Fmin(VAL(actor, ROTODISC_ANGLE_X_SCALE), VAL(actor, ROTODISC_ANGLE_Y_SCALE))));

    if (ANY_FLAG(actor, FLG_ROTODISC_FLOWER)) {
        if (ANY_FLAG(actor, FLG_ROTODISC_FLOWER2))
            VAL(actor, ROTODISC_LENGTH) -= VAL(actor, ROTODISC_FLOWER_SPEED);
        else
            VAL(actor, ROTODISC_LENGTH) += VAL(actor, ROTODISC_FLOWER_SPEED);

        if (VAL(actor, ROTODISC_LENGTH) >= VAL(actor, ROTODISC_FLOWER_LENGTH) && !ANY_FLAG(actor, FLG_ROTODISC_FLOWER2))
        {
            VAL(actor, ROTODISC_LENGTH) = VAL(actor, ROTODISC_FLOWER_LENGTH);
            FLAG_ON(actor, FLG_ROTODISC_FLOWER2);
        } else if (VAL(actor, ROTODISC_LENGTH) <= Fx0 && ANY_FLAG(actor, FLG_ROTODISC_FLOWER2)) {
            VAL(actor, ROTODISC_LENGTH) = Fx0;
            FLAG_OFF(actor, FLG_ROTODISC_FLOWER2);
        }
    }
}

static void draw(const GameActor* actor) {
    batch_reset();
    draw_actor(actor, fmt("enemies/rotodisc/%i", gamestate()->time % 26), FALSE);
}

static void collide(GameActor* actor, GameActor* from) {
    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        maybe_hit_player(actor, from);
        break;
    }

    case ACT_HAMMER_PROJECTILE: {
        hit_hammer(actor, from, 500);
        break;
    }
    }
}

const ActorTable TAB_ROTODISC = {
    .load = load,
    .create = create,
    .tick = tick,
    .draw = draw,
    .collide = collide,
};
