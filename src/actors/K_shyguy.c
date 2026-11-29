#include "K_audio.h"
#include "K_string.h"
#include "K_video.h"

#include "actors/K_koopa.h"
#include "actors/K_player.h"

#define FLG_SHYGUY_BLUE CUSTOM_ENEMY_FLAG(0)

static void load() {
    load_sprite_num("enemies/shyguy/%u", 2, AKL_NEVER);
    load_sprite("enemies/shyguy/dead", AKL_NEVER);
    load_sprite_num("enemies/shyguy/blue/%u", 2, AKL_NEVER);
    load_sprite("enemies/shyguy/blue/dead", AKL_NEVER);
    load_sound("kick", AKL_NEVER);
    load_actor(ACT_POINTS);
}

static void create(GameActor* actor) {
    actor->box.start.x = Int2Fx(-15);
    actor->box.start.y = Int2Fx(-29);
    actor->box.end.x = Int2Fx(16);
    actor->box.end.y = Fx1;

    actor->depth = Fx1;
}

static void pre_tick(GameActor* actor) {
    VAL(actor, ENEMY_FRAME) += 3;
    move_enemy(actor, (FVec2){Fx1, 19005}, ANY_FLAG(actor, FLG_SHYGUY_BLUE));
}

static void draw(const GameActor* actor) {
    batch_reset();
    draw_actor(actor,
        fmt(ANY_FLAG(actor, FLG_SHYGUY_BLUE) ? "enemies/shyguy/blue/%i" : "enemies/shyguy/%i",
            (VAL(actor, ENEMY_FRAME) / 25) % 2),
        FALSE);
}

static void draw_dead(const GameActor* actor) {
    batch_reset();
    draw_actor(actor, ANY_FLAG(actor, FLG_SHYGUY_BLUE) ? "enemies/shyguy/blue/dead" : "enemies/shyguy/dead", FALSE);
}

static void collide(GameActor* actor, GameActor* from) {
    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        if (VAL(from, PLAYER_STARMAN) > 0)
            player_starman(from, actor);
        else if (from->pos.y > (actor->pos.y - Int2Fx(16)))
            hit_player(from);

        break;
    }

    case ACT_GOOMBA:
    case ACT_KOOPA:
    case ACT_SPINY:
    case ACT_CLONE:
    case ACT_CODER_CLONE:
    case ACT_CLONE_3A:
    case ACT_BUZZY:
    case ACT_SHY_GUY: {
        turn_enemy(actor);
        turn_enemy(from);
        break;
    }

    case ACT_PARATROOPA: {
        if (ANY_FLAG(from, FLG_KOOPA_BOUNCE)) {
            turn_enemy(actor);
            turn_enemy(from);
        }

        break;
    }

    case ACT_KOOPA_SHELL:
    case ACT_CODER_CLONE_RUN:
    case ACT_BUZZY_SHELL: {
        if (!hit_shell(actor, from))
            turn_enemy(actor);

        break;
    }

    case ACT_BLOCK_BUMP:
        hit_bump(actor, from, 100);
        break;
    case ACT_FIREBALL_PROJECTILE:
        hit_fireball(actor, from, 100);
        break;
    case ACT_BEETROOT_PROJECTILE:
        hit_beetroot(actor, from, 100);
        break;
    case ACT_HAMMER_PROJECTILE:
        hit_hammer(actor, from, 100);
        break;
    case ACT_BULLET_PROJECTILE:
        hit_bullet(actor, from, 100);
        break;
    }
}

static void on_top(GameActor* actor, GameActor* from) {
    from->platform = actor->id;
    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        if (VAL(actor, PLAYER_STARMAN) > 0)
            player_starman(from, actor);

        break;
    }

    case ACT_KOOPA_SHELL:
    case ACT_CODER_CLONE_RUN:
    case ACT_BUZZY_SHELL:
        hit_shell(actor, from);
        break;

    case ACT_FIREBALL_PROJECTILE:
        hit_fireball(actor, from, 100);
        break;
    case ACT_BEETROOT_PROJECTILE:
        hit_beetroot(actor, from, 100);
        break;
    case ACT_BULLET_PROJECTILE:
        hit_bullet(actor, from, 100);
        break;
    }
}

const ActorTable TAB_SHY_GUY = {
    .is_solid = always_top,
    .load = load,
    .create = create,
    .pre_tick = pre_tick,
    .draw = draw,
    .draw_dead = draw_dead,
    .collide = collide,
    .on_top = on_top,
};
