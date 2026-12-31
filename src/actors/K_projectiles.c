#include "K_audio.h"
#include "K_string.h"
#include "K_video.h"

#include "actors/K_effects.h"
#include "actors/K_enemies.h"
#include "actors/K_player.h"
#include "actors/K_projectiles.h"

/* ========
   FIREBALL
   ======== */

static void load_fireball() {
    load_sprite("projectiles/fireball", AKL_NEVER);
    load_actor(ACT_EXPLODE);
}

static void create_fireball(GameActor* actor) {
    actor->box.start.x = actor->box.start.y = Int2Fx(-7);
    actor->box.end.x = Int2Fx(8);
    actor->box.end.y = Int2Fx(9);
}

static void tick_fireball(GameActor* actor) {
    VAL(actor, PROJECTILE_ANGLE) = Fmod(VAL(actor, PROJECTILE_ANGLE) + 12868, Fx2Pi);

    if (ANY_FLAG(actor, FLG_PROJECTILE_ALT)) {
        move_actor(actor, Vadd(actor->pos, actor->vel));
        collide_actor(actor);

        actor->vel.y += 13107;

        const LevelInfo* level_info = levelinfo();
        if ((level_info->bounds.end.y - level_info->bounds.start.y) <= F_SCREEN_HEIGHT) {
            if (below_nearest_view(actor->pos, Int2Fx(8)))
                FLAG_ON(actor, FLG_DESTROY);
        } else if (!in_any_view(actor->pos, Int2Fx(-64), VEF_ALL)) {
            FLAG_ON(actor, FLG_DESTROY);
        }

        return;
    }

    displace_actor(actor, Int2Fx(10), FALSE);
    collide_actor(actor);

    actor->vel.y += 26214;

    GamePlayer* player = get_player(actor->player);
    if ((player == NULL && !in_any_view(actor->pos, Int2Fx(-8), VEF_IGNORE_TOP))
        || (player != NULL && !in_player_view(player, actor->pos, Int2Fx(-8), VEF_IGNORE_TOP)))
    {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    if (TOUCHING(actor, TOUCH_LEFT | TOUCH_RIGHT))
        FLAG_ON(actor, FLG_PROJECTILE_HIT);
    if (TOUCHING(actor, TOUCH_BOTTOM))
        actor->vel.y = Int2Fx(-5);

    if (!ANY_FLAG(actor, FLG_PROJECTILE_HIT))
        return;

    GameActor* explode = create_actor(ACT_EXPLODE, actor->pos);
    if (explode != NULL)
        align_interp(explode, actor);

    FLAG_ON(actor, FLG_DESTROY);
}

static void draw_fireball(const GameActor* actor) {
    batch_reset();
    batch_angle(Fx2Float(VAL(actor, PROJECTILE_ANGLE)));
    draw_actor(actor, "projectiles/fireball", FALSE);
}

static void collide_fireball(GameActor* actor, GameActor* from) {
    if (from->type == ACT_PLAYER && get_player(actor->player) == NULL)
        hit_player(from);
}

const ActorTable TAB_FIREBALL_PROJECTILE = {
    .load = load_fireball,
    .create = create_fireball,
    .tick = tick_fireball,
    .draw = draw_fireball,
    .collide = collide_fireball,
};

/* ========
   BEETROOT
   ======== */

static void load_beetroot() {
    load_sprite("projectiles/beetroot", AKL_NEVER);
    load_sound("stun", AKL_NEVER);
    load_actor(ACT_EXPLODE);
    load_actor(ACT_BUBBLE);
}

static void create_beetroot(GameActor* actor) {
    actor->box.start.x = Int2Fx(-11);
    actor->box.start.y = Int2Fx(-31);
    actor->box.end.x = Int2Fx(12);
    actor->box.end.y = Fx1;

    VAL(actor, PROJECTILE_HITS) = 3;
}

static void tick_beetroot(GameActor* actor) {
    if (ANY_FLAG(actor, FLG_PROJECTILE_SINK)) {
        VAL(actor, PROJECTILE_COOLDOWN) = 0;

        move_actor(actor, Vadd(actor->pos, (FVec2){Fx0, Int2Fx(rng(3))}));

        const GameState* game_state = gamestate();
        if ((game_state->time % 10) == 0) {
            ActorID num_bubbles = 0;

            const GameActor* bubble = NULL;
            FOR_EACH_ACTOR (bubble) {
                if (bubble->type == ACT_BUBBLE && !ANY_FLAG(bubble, FLG_EFFECT_END)) {
                    if (++num_bubbles >= 20)
                        break;
                }
            }

            if (num_bubbles < 20)
                create_actor(ACT_BUBBLE, Vadd(actor->pos, (FVec2){Fx0, Int2Fx(-3)}));
        }

        const GamePlayer* player = get_player(actor->player);
        if ((player == NULL && !in_any_view(actor->pos, Int2Fx(-32), VEF_ALL))
            || (player != NULL && !in_player_view(player, actor->pos, Int2Fx(-32), VEF_ALL)))
        {
            FLAG_ON(actor, FLG_DESTROY);
            return;
        }

        const GameActor* water = get_actor(game_state->water);
        if (water == NULL || actor->pos.y <= water->pos.y)
            FLAG_OFF(actor, FLG_PROJECTILE_SINK);

        return;
    }

    VAL_TICK(actor, PROJECTILE_COOLDOWN);

    const Bool dead = VAL(actor, PROJECTILE_HITS) <= 0;
    if (dead) {
        move_actor(actor, Vadd(actor->pos, actor->vel));
    } else {
        if (ANY_FLAG(actor, FLG_PROJECTILE_OVERLAP)) {
            if (!touching_solid(Radd(actor->box, actor->pos), SOL_SOLID))
                FLAG_OFF(actor, FLG_PROJECTILE_OVERLAP);

            move_actor(actor, Vadd(actor->pos, actor->vel));
            TOUCH_OFF(actor, TOUCH_SIDES);
        } else {
            displace_actor_soft(actor);
        }

        collide_actor(actor);
    }

    actor->vel.y += 26214;

    if (below_nearest_bounds(actor->pos, Int2Fx(32))) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    const GamePlayer* player = get_player(actor->player);
    if ((player == NULL && !in_any_view(actor->pos, Fx0, VEF_IGNORE_Y))
        || (player != NULL && !in_player_view(player, actor->pos, Fx0, VEF_IGNORE_Y)))
    {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    if (!dead && TOUCHING(actor, TOUCH_SIDES))
        FLAG_ON(actor, FLG_PROJECTILE_HIT | FLG_PROJECTILE_OVERLAP);

    const GameActor* water = get_actor(gamestate()->water);
    if (water != NULL && (actor->pos.y - Fmax(actor->vel.y, Fx0)) > water->pos.y) {
        actor->vel.x = actor->vel.y = Fx0;
        FLAG_ON(actor, FLG_PROJECTILE_SINK | FLG_PROJECTILE_OVERLAP);
    }

    if (!ANY_FLAG(actor, FLG_PROJECTILE_HIT))
        return;

    if (!ANY_FLAG(actor, FLG_PROJECTILE_HIT_ENEMY)) {
        create_actor(ACT_EXPLODE, Vadd(actor->pos, (FVec2){Fx0, Fx1}));
        if (!ANY_FLAG(actor, FLG_PROJECTILE_HIT_BLOCK | FLG_PROJECTILE_HIT_BOSS))
            play_state_sound("stun", PLAY_POS, A_ACTOR(actor));
    }

    actor->vel.x = -actor->vel.x;
    actor->vel.y = Int2Fx(-8);
    VAL_TICK(actor, PROJECTILE_HITS);
    FLAG_OFF(actor, FLG_PROJECTILE_HIT | FLG_PROJECTILE_HIT_ENEMY | FLG_PROJECTILE_HIT_BLOCK | FLG_PROJECTILE_HIT_BOSS);
}

static void draw_beetroot(const GameActor* actor) {
    batch_reset();
    draw_actor(actor, "projectiles/beetroot", FALSE);
}

const ActorTable TAB_BEETROOT_PROJECTILE = {
    .load = load_beetroot,
    .create = create_beetroot,
    .tick = tick_beetroot,
    .draw = draw_beetroot,
};

/* ===========
   BOWSER FIRE
   =========== */

static void load_bowser_fire() {
    load_sprite_num("projectiles/bowser_fire/%u", 3, AKL_NEVER);
    load_sound("kick", AKL_NEVER);
}

static void create_bowser_fire(GameActor* actor) {
    actor->box.start.x = Int2Fx(-17);
    actor->box.start.y = Int2Fx(-11);
    actor->box.end.x = Int2Fx(17);
    actor->box.end.y = Int2Fx(15);

    VAL(actor, PROJECTILE_Y) = actor->pos.y;
}

static void tick_bowser_fire(GameActor* actor) {
    ++VAL(actor, PROJECTILE_FRAME);

    move_actor(actor, Vadd(actor->pos, actor->vel));
    if (actor->pos.y < VAL(actor, PROJECTILE_Y))
        move_actor(actor, Vadd(actor->pos, (FVec2){Fx0, Int2Fx(4)}));
    if (ANY_FLAG(actor, FLG_PROJECTILE_ALT) && actor->pos.y > (VAL(actor, PROJECTILE_Y) + Int2Fx(4)))
        move_actor(actor, Vadd(actor->pos, (FVec2){Fx0, Int2Fx(-4)}));

    if (!in_any_view(actor->pos, Int2Fx(-48), VEF_ALL))
        FLAG_ON(actor, FLG_DESTROY);
}

static void draw_bowser_fire(const GameActor* actor) {
    batch_reset();
    draw_actor(actor, fmt("projectiles/bowser_fire/%i", (VAL(actor, PROJECTILE_FRAME) / 2) % 3), FALSE);
}

static void collide_bowser_fire(GameActor* actor, GameActor* from) {
    (void)actor;

    switch (from->type) {
    default:
        break;
    case ACT_PLAYER:
        hit_player(from);
        break;
    case ACT_FIREBALL_PROJECTILE:
        block_fireball(from);
        break;
    case ACT_BEETROOT_PROJECTILE:
        block_beetroot(from);
        break;
    }
}

const ActorTable TAB_BOWSER_FIRE_PROJECTILE = {
    .load = load_bowser_fire,
    .create = create_bowser_fire,
    .tick = tick_bowser_fire,
    .draw = draw_bowser_fire,
    .collide = collide_bowser_fire,
};

/* ======
   HAMMER
   ====== */

static void load_hammer() {
    load_sprite("projectiles/hammer", AKL_NEVER);
}

static void create_hammer(GameActor* actor) {
    actor->box.start.x = Int2Fx(-12);
    actor->box.start.y = Int2Fx(-18);
    actor->box.end.x = Int2Fx(12);
    actor->box.end.y = Int2Fx(15);

    actor->depth = -1;
}

static void tick_hammer(GameActor* actor) {
    if (ANY_FLAG(actor, FLG_PROJECTILE_ALT)) {
        VAL(actor, PROJECTILE_ANGLE)
            = Fmod(VAL(actor, PROJECTILE_ANGLE) + (ANY_FLAG(actor, FLG_X_FLIP) ? -6434 : 6434), Fx2Pi);

        move_actor(actor, Vadd(actor->pos, actor->vel));
        actor->vel.y += 13107;

        if (!in_any_view(actor->pos, Int2Fx(-32), VEF_ALL))
            FLAG_ON(actor, FLG_DESTROY);

        return;
    }

    const GamePlayer* player = get_player(actor->player);

    const Fixed spd = (player == NULL) ? 6434 : 11438;
    VAL(actor, PROJECTILE_ANGLE)
        = Fmod(VAL(actor, PROJECTILE_ANGLE) + (ANY_FLAG(actor, FLG_X_FLIP) ? -spd : spd), Fx2Pi);

    move_actor(actor, Vadd(actor->pos, actor->vel));
    collide_actor(actor);

    if ((player == NULL && below_nearest_view(actor->pos, Int2Fx(64)))
        || (player != NULL && !in_player_view(player, actor->pos, Int2Fx(-8), VEF_IGNORE_TOP)))
    {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    actor->vel.y += (player == NULL) ? 18725 : 26214;
}

static void draw_hammer(const GameActor* actor) {
    batch_reset();
    batch_angle(Fx2Float(VAL(actor, PROJECTILE_ANGLE)));
    draw_actor(actor, "projectiles/hammer", FALSE);
}

static void collide_hammer(GameActor* actor, GameActor* from) {
    if (from->type == ACT_PLAYER && get_player(actor->player) == NULL)
        hit_player(from);
}

const ActorTable TAB_HAMMER_PROJECTILE = {
    .load = load_hammer,
    .create = create_hammer,
    .tick = tick_hammer,
    .draw = draw_hammer,
    .collide = collide_hammer,
};

/* ==========
   SPIKE BALL
   ========== */

static void load_spike_ball() {
    load_sprite("projectiles/spike_ball", AKL_NEVER);
    load_actor(ACT_SPIKE_BALL_EFFECT);
}

static void create_spike_ball(GameActor* actor) {
    actor->box.start.x = actor->box.start.y = Int2Fx(-20);
    actor->box.end.x = actor->box.end.y = Int2Fx(21);
}

static void tick_spike_ball(GameActor* actor) {
    VAL(actor, PROJECTILE_ANGLE) = Fmod(VAL(actor, PROJECTILE_ANGLE) + 137258, Fx2Pi);

    move_actor(actor, Vadd(actor->pos, actor->vel));
    actor->vel.y += 6554;

    if ((gamestate()->time % 3) == 0 && in_any_view(actor->pos, Int2Fx(-32), VEF_ALL)) {
        GameActor* effect = create_actor(ACT_SPIKE_BALL_EFFECT, actor->pos);
        if (effect != NULL)
            align_interp(effect, actor);
    }

    if (below_nearest_view(actor->pos, Int2Fx(320)))
        FLAG_ON(actor, FLG_DESTROY);
}

static void draw_spike_ball(const GameActor* actor) {
    batch_reset();
    batch_angle(Fx2Float(VAL(actor, PROJECTILE_ANGLE)));
    draw_actor(actor, "projectiles/spike_ball", FALSE);
}

static void collide_spike_ball(GameActor* actor, GameActor* from) {
    (void)actor;

    hit_player(from);
}

const ActorTable TAB_SPIKE_BALL_PROJECTILE = {
    .load = load_spike_ball,
    .create = create_spike_ball,
    .tick = tick_spike_ball,
    .draw = draw_spike_ball,
    .collide = collide_spike_ball,
};

/* =================
   SPIKE BALL EFFECT
   ================= */

static void load_spike_ball_effect() {
    load_sprite("projectiles/spike_ball", AKL_NEVER);
}

static void create_spike_ball_effect(GameActor* actor) {
    VAL(actor, PROJECTILE_FRAME) = Fx1;
}

static void tick_spike_ball_effect(GameActor* actor) {
    ++actor->depth;
    VAL(actor, PROJECTILE_ANGLE) = Fmod(VAL(actor, PROJECTILE_ANGLE) + 137258, Fx2Pi);

    VAL(actor, PROJECTILE_FRAME) -= 2560;
    if (VAL(actor, PROJECTILE_FRAME) <= 4096)
        FLAG_ON(actor, FLG_DESTROY);
}

static void draw_spike_ball_effect(const GameActor* actor) {
    batch_reset();
    batch_color(B_U4_ALPHA(Fx2Float(VAL(actor, PROJECTILE_FRAME)) * 255.f));
    batch_angle(Fx2Float(VAL(actor, PROJECTILE_ANGLE)));
    draw_actor(actor, "projectiles/spike_ball", FALSE);
}

const ActorTable TAB_SPIKE_BALL_EFFECT = {
    .load = load_spike_ball_effect,
    .create = create_spike_ball_effect,
    .tick = tick_spike_ball_effect,
    .draw = draw_spike_ball_effect,
};

/* =====
   FLAME
   ===== */

static void load_flame() {
    load_sprite("projectiles/flame", AKL_NEVER);
}

static void create_flame(GameActor* actor) {
    actor->box.start.x = actor->box.start.y = Int2Fx(-11);
    actor->box.end.x = Int2Fx(12);
    actor->box.end.y = Int2Fx(13);

    actor->depth = 1245183;
}

static void tick_flame(GameActor* actor) {
    VAL(actor, PROJECTILE_ANGLE) = Fmod(VAL(actor, PROJECTILE_ANGLE) + 25736, Fx2Pi);

    move_actor(actor, Vadd(actor->pos, actor->vel));
    actor->vel.y += 13107;

    if (!in_any_view(actor->pos, Int2Fx(-32), VEF_ALL))
        FLAG_ON(actor, FLG_DESTROY);
}

static void draw_flame(const GameActor* actor) {
    batch_reset();
    batch_angle(Fx2Float(VAL(actor, PROJECTILE_ANGLE)));
    draw_actor(actor, "projectiles/flame", FALSE);
}

static void collide_flame(GameActor* actor, GameActor* from) {
    (void)actor;

    hit_player(from);
}

const ActorTable TAB_FLAME_PROJECTILE = {
    .load = load_flame,
    .create = create_flame,
    .tick = tick_flame,
    .draw = draw_flame,
    .collide = collide_flame,
};

/* =====
   VOMIT
   ===== */

static void load_vomit() {
    load_sprite_num("projectiles/vomit/%u", 5, AKL_NEVER);
    load_actor(ACT_VOMIT_EFFECT);
}

static void create_vomit(GameActor* actor) {
    actor->box.start.x = Int2Fx(-13);
    actor->box.start.y = Int2Fx(-15);
    actor->box.end.x = Int2Fx(14);
    actor->box.end.y = Int2Fx(16);
}

static void tick_vomit(GameActor* actor) {
    if (VAL(actor, PROJECTILE_FRAME) < 4)
        ++VAL(actor, PROJECTILE_FRAME);

    move_actor(actor, Vadd(actor->pos, actor->vel));
    actor->vel.y += 13107;

    if (!in_any_view(actor->pos, Int2Fx(-64), VEF_ALL)) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    if (in_any_view(actor->pos, Int2Fx(-32), VEF_ALL)) {
        GameActor* effect = create_actor(ACT_VOMIT_EFFECT, actor->pos);
        if (effect != NULL)
            align_interp(effect, actor);
    }

    ++actor->depth;
}

static void draw_vomit(const GameActor* actor) {
    batch_reset();
    draw_actor(actor, fmt("projectiles/vomit/%i", VAL(actor, PROJECTILE_FRAME) % 5), FALSE);
}

static void collide_vomit(GameActor* actor, GameActor* from) {
    (void)actor;

    hit_player(from);
}

const ActorTable TAB_VOMIT_PROJECTILE = {
    .load = load_vomit,
    .create = create_vomit,
    .tick = tick_vomit,
    .draw = draw_vomit,
    .collide = collide_vomit,
};

/* ============
   VOMIT EFFECT
   ============ */

static void load_vomit_effect() {
    load_sprite_num("projectiles/vomit/%u", 5, AKL_NEVER);
}

static void create_vomit_effect(GameActor* actor) {
    VAL(actor, PROJECTILE_ANGLE) = Fx1;
}

static void tick_vomit_effect(GameActor* actor) {
    ++actor->depth;

    if (VAL(actor, PROJECTILE_FRAME) < 4)
        ++VAL(actor, PROJECTILE_FRAME);

    VAL(actor, PROJECTILE_ANGLE) -= 2560;
    if (VAL(actor, PROJECTILE_ANGLE) <= 4096)
        FLAG_ON(actor, FLG_DESTROY);
}

static void draw_vomit_effect(const GameActor* actor) {
    batch_reset();
    batch_color(B_U4_ALPHA(Fx2Float(VAL(actor, PROJECTILE_ANGLE)) * 255.f));
    draw_actor(actor, fmt("projectiles/vomit/%i", VAL(actor, PROJECTILE_FRAME) % 5), FALSE);
}

const ActorTable TAB_VOMIT_EFFECT = {
    .load = load_vomit_effect,
    .create = create_vomit_effect,
    .tick = tick_vomit_effect,
    .draw = draw_vomit_effect,
};

/* =============
   SILVER HAMMER
   ============= */

static void load_silver_hammer() {
    load_sprite("projectiles/hammer/silver", AKL_NEVER);
    load_sound("kick", AKL_NEVER);
    load_actor(ACT_EXPLODE);
}

static void create_silver_hammer(GameActor* actor) {
    actor->box.start.x = Int2Fx(-12);
    actor->box.start.y = Int2Fx(-18);
    actor->box.end.x = Int2Fx(12);
    actor->box.end.y = Int2Fx(15);

    actor->depth = -1;

    VAL(actor, PROJECTILE_HITS) = 2;
}

static void tick_silver_hammer(GameActor* actor) {
    VAL(actor, PROJECTILE_ANGLE) = Fmod(VAL(actor, PROJECTILE_ANGLE) + 45753, Fx2Pi);
    actor->vel.y += 26214;

    const Bool dead = VAL(actor, PROJECTILE_HITS) <= 0;
    if (dead) {
        move_actor(actor, Vadd(actor->pos, actor->vel));
    } else {
        if (ANY_FLAG(actor, FLG_PROJECTILE_OVERLAP)) {
            if (!touching_solid(Radd(actor->box, actor->pos), SOL_SOLID))
                FLAG_OFF(actor, FLG_PROJECTILE_OVERLAP);

            move_actor(actor, Vadd(actor->pos, actor->vel));
            TOUCH_OFF(actor, TOUCH_SIDES);
        } else {
            displace_actor_soft(actor);
        }

        collide_actor(actor);
    }

    if (below_nearest_view(actor->pos, Int2Fx(64))) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    if (!dead && TOUCHING(actor, TOUCH_SIDES))
        FLAG_ON(actor, FLG_PROJECTILE_HIT | FLG_PROJECTILE_OVERLAP);

    if (!ANY_FLAG(actor, FLG_PROJECTILE_HIT))
        return;

    actor->vel.x = -actor->vel.x;
    if (ANY_FLAG(actor, FLG_PROJECTILE_HIT_BLOCK)) {
        actor->vel.y = -actor->vel.y;
    } else {
        actor->vel.y = Int2Fx(-5);
        create_actor(ACT_EXPLODE, actor->pos);

        play_state_sound("kick", PLAY_POS, A_ACTOR(actor));
    }

    VAL_TICK(actor, PROJECTILE_HITS);
    FLAG_OFF(actor, FLG_PROJECTILE_HIT | FLG_PROJECTILE_HIT_BLOCK);
}

static void draw_silver_hammer(const GameActor* actor) {
    batch_reset();
    batch_angle(Fx2Float(VAL(actor, PROJECTILE_ANGLE)));
    draw_actor(actor, "projectiles/hammer/silver", FALSE);
}

const ActorTable TAB_SILVER_HAMMER_PROJECTILE = {
    .load = load_silver_hammer,
    .create = create_silver_hammer,
    .tick = tick_silver_hammer,
    .draw = draw_silver_hammer,
    .collide = collide_hammer,
};

/* =====
   SHELL
   ===== */

static void load_shell() {
    load_sprite("projectiles/shell", AKL_NEVER);
    load_sound("swim", AKL_NEVER);
    load_actor(ACT_EXPLODE);
}

static void create_shell(GameActor* actor) {
    actor->box.start.x = Int2Fx(-16);
    actor->box.start.y = Int2Fx(-14);
    actor->box.end.x = Int2Fx(17);
    actor->box.end.y = Int2Fx(14);

    actor->depth = -1;
}

static void tick_shell(GameActor* actor) {
    VAL(actor, PROJECTILE_ANGLE) = Fmod(VAL(actor, PROJECTILE_ANGLE) + 13725, Fx2Pi);

    if (ANY_FLAG(actor, FLG_PROJECTILE_HIT))
        move_actor(actor, Vadd(actor->pos, actor->vel));
    else
        displace_actor_soft(actor);
    collide_actor(actor);

    if (below_nearest_view(actor->pos, Int2Fx(64))) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    actor->vel.y += 18725;

    if (!ANY_FLAG(actor, FLG_PROJECTILE_HIT) && TOUCHING(actor, TOUCH_SIDES)) {
        actor->touch = 0;
        actor->vel.y = Int2Fx(-8);
        FLAG_ON(actor, FLG_PROJECTILE_HIT);

        create_actor(ACT_EXPLODE, actor->pos);

        play_state_sound("swim", PLAY_POS, A_ACTOR(actor));
    }
}

static void draw_shell(const GameActor* actor) {
    batch_reset();
    batch_angle(Fx2Float(VAL(actor, PROJECTILE_ANGLE)));
    draw_actor(actor, "projectiles/shell", FALSE);
}

const ActorTable TAB_SHELL_PROJECTILE = {
    .load = load_shell,
    .create = create_shell,
    .tick = tick_shell,
    .draw = draw_shell,
    .collide = collide_hammer,
};

/* ======
   BULLET
   ====== */

static void load_bullet() {
    load_sprite("projectiles/bullet", AKL_NEVER);
    load_actor(ACT_EXPLODE2);
}

static void create_bullet(GameActor* actor) {
    actor->box.start.x = Int2Fx(-20);
    actor->box.start.y = -Fx1;
    actor->box.end.x = Int2Fx(20);
    actor->box.end.y = Fx1;

    actor->depth = -2;
}

static void tick_bullet(GameActor* actor) {
    if (VAL(actor, PROJECTILE_FRAME) <= 0) {
        const FVec2 ovel = actor->vel;
        actor->vel.x = actor->vel.y = 1;

        displace_actor_soft(actor);
        collide_actor(actor);

        move_actor(actor, actor->last_pos);
        actor->vel = ovel;

        if (!TOUCHING(actor, TOUCH_SIDES) && !ANY_FLAG(actor, FLG_PROJECTILE_HIT)) {
            displace_actor_soft(actor);
            collide_actor(actor);
        }
    } else {
        displace_actor_soft(actor);
        collide_actor(actor);
    }

    if (TOUCHING(actor, TOUCH_SIDES) || ANY_FLAG(actor, FLG_PROJECTILE_HIT)) {
        GameActor* explode = create_actor(ACT_EXPLODE2, actor->pos);
        if (explode != NULL) {
            VAL(explode, EFFECT_SPEED) = 125;
            align_interp(explode, actor);
        }

        FLAG_ON(actor, FLG_DESTROY);

        return;
    }

    if (++VAL(actor, PROJECTILE_FRAME) > 9) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }
}

static void draw_bullet(const GameActor* actor) {
    if (VAL(actor, PROJECTILE_FRAME) > 0) {
        batch_reset();
        batch_angle(SDL_atan2f(Fx2Float(actor->vel.y), Fx2Float(actor->vel.x)));
        draw_actor(actor, "projectiles/bullet", FALSE);
    }
}

static void collide_bullet(GameActor* actor, GameActor* from) {
    if (from->type == ACT_PLAYER && get_player(actor->player) == NULL)
        hit_player(from);
}

const ActorTable TAB_BULLET_PROJECTILE = {
    .load = load_bullet,
    .create = create_bullet,
    .tick = tick_bullet,
    .draw = draw_bullet,
    .collide = collide_bullet,
};

/* =============
   EXHAUST FLAME
   ============= */

static void load_exhaust() {
    load_sprite_num("effects/explode/alt/%u", 25, AKL_NEVER);
}

static void create_exhaust(GameActor* actor) {
    actor->box.start.x = actor->box.start.y = Int2Fx(-11);
    actor->box.end.x = Int2Fx(13);
    actor->box.end.y = Int2Fx(11);

    actor->depth = -2;
}

static void tick_exhaust(GameActor* actor) {
    ++VAL(actor, PROJECTILE_FRAME);
    if (VAL(actor, PROJECTILE_FRAME) >= 13) {
        actor->vel.x = actor->vel.y = Fx0;
        ++actor->depth;
    }
    if (VAL(actor, PROJECTILE_FRAME) >= 25) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    move_actor(actor, Vadd(actor->pos, actor->vel));
}

static void draw_exhaust(const GameActor* actor) {
    batch_reset();
    draw_actor(actor, fmt("effects/explode/alt/%i", VAL(actor, PROJECTILE_FRAME) % 25), FALSE);
}

static void collide_exhaust(GameActor* actor, GameActor* from) {
    if (from->type == ACT_PLAYER && VAL(actor, PROJECTILE_FRAME) < 13)
        hit_player(from);
}

const ActorTable TAB_EXHAUST_PROJECTILE = {
    .load = load_exhaust,
    .create = create_exhaust,
    .tick = tick_exhaust,
    .draw = draw_exhaust,
    .collide = collide_exhaust,
};
