#include "K_audio.h"
#include "K_string.h"
#include "K_video.h"

#include "actors/K_blocks.h"
#include "actors/K_effects.h"
#include "actors/K_player.h"
#include "actors/K_powerups.h"
#include "actors/K_projectiles.h"
#include "actors/K_pswitch.h"
#include "actors/K_thwomp.h"

static Bool bump_block(GameActor* actor, GameActor* from, Bool strong) {
    if (actor == NULL
        || (ANY_FLAG(actor, FLG_BLOCK_EMPTY) && VAL(actor, BLOCK_TYPE) != BLOCK_NOTE
            && VAL(actor, BLOCK_TYPE) != BLOCK_SWITCH))
    {
        return FALSE;
    }

    if (ANY_FLAG(actor, FLG_BLOCK_REPEAT)) {
        if (VAL(actor, BLOCK_TIME) <= 0) {
            VAL(actor, BLOCK_TIME) = 1;
        } else if (from != NULL && from->type == ACT_PLAYER && VAL(actor, BLOCK_BUMP) > 0
                   && VAL(actor, BLOCK_TIME) <= 301 && VAL(actor, BLOCK_TYPE) != BLOCK_NOTE
                   && VAL(actor, BLOCK_TYPE) != BLOCK_SWITCH)
        {
            return FALSE;
        }
    } else if ((VAL(actor, BLOCK_TYPE) == BLOCK_BRICK || VAL(actor, BLOCK_TYPE) == BLOCK_STONE)
               && VAL(actor, BLOCK_ITEM) == ACT_NULL)
    {
        if (strong) {
            if (from != NULL) {
                GamePlayer* player = get_player(from->player);
                if (player != NULL)
                    player->score += 50;
            }

            const ActorType stype = (VAL(actor, BLOCK_TYPE) == BLOCK_STONE) ? ACT_STONE_SHARD : ACT_BRICK_SHARD;
            GameActor* shard = create_actor(stype, Vadd(actor->pos, (FVec2){Int2Fx(22), Int2Fx(10)}));
            if (shard != NULL) {
                shard->vel.x = Int2Fx(2);
                shard->vel.y = Int2Fx(-8);
                if (ANY_FLAG(actor, FLG_BLOCK_GRAY))
                    FLAG_ON(shard, FLG_EFFECT_ALT);
            }
            shard = create_actor(stype, Vadd(actor->pos, (FVec2){Int2Fx(21), Int2Fx(21)}));
            if (shard != NULL) {
                shard->vel.x = Int2Fx(4);
                shard->vel.y = Int2Fx(-7);
                if (ANY_FLAG(actor, FLG_BLOCK_GRAY))
                    FLAG_ON(shard, FLG_EFFECT_ALT);
            }
            shard = create_actor(stype, Vadd(actor->pos, (FVec2){Int2Fx(10), Int2Fx(22)}));
            if (shard != NULL) {
                shard->vel.x = Int2Fx(-4);
                shard->vel.y = Int2Fx(-7);
                if (ANY_FLAG(actor, FLG_BLOCK_GRAY))
                    FLAG_ON(shard, FLG_EFFECT_ALT);
            }
            shard = create_actor(stype, Vadd(actor->pos, (FVec2){Int2Fx(8), Int2Fx(9)}));
            if (shard != NULL) {
                shard->vel.x = Int2Fx(-2);
                shard->vel.y = Int2Fx(-8);
                if (ANY_FLAG(actor, FLG_BLOCK_GRAY))
                    FLAG_ON(shard, FLG_EFFECT_ALT);
            }

            play_state_sound("break", PLAY_POS, A_ACTOR(actor));

            FLAG_ON(actor, FLG_DESTROY);
        } else if (VAL(actor, BLOCK_TYPE) != BLOCK_STONE) {
            VAL(actor, BLOCK_BUMP) = 1;
            VAL(actor, BLOCK_BUMP_ANGLE) = 3;
            play_state_sound("bump", PLAY_POS, A_ACTOR(actor));
        }

        if (from != NULL && get_player(from->player) != NULL && VAL(actor, BLOCK_TYPE) != BLOCK_STONE) {
            GameActor* bump = create_actor(ACT_BLOCK_BUMP, actor->pos);
            if (bump != NULL)
                bump->player = from->player;
        }

        return TRUE;
    }

    VAL(actor, BLOCK_BUMP) = 1;
    VAL(actor, BLOCK_BUMP_ANGLE) = 3;

    if (VAL(actor, BLOCK_TYPE) == BLOCK_SWITCH) {
        GameActor* block = NULL;
        FOR_EACH_ACTOR (block) {
            if (block->type == ACT_SWITCH_BLOCK && VAL(block, BLOCK_MASK) == VAL(actor, BLOCK_MASK))
                TOGGLE_FLAG(block, FLG_BLOCK_HIDDEN);
        }

        play_state_sound("ui/toggle", 0, NULL);
    }

    if (from != NULL && get_player(from->player) != NULL) {
        GameActor* bump = create_actor(ACT_BLOCK_BUMP, actor->pos);
        if (bump != NULL)
            bump->player = from->player;
    }

    if ((VAL(actor, BLOCK_ITEM) == ACT_NULL || ANY_FLAG(actor, FLG_BLOCK_EMPTY))
        && VAL(actor, BLOCK_TYPE) != BLOCK_SWITCH)
    {
        play_state_sound("bump", PLAY_POS, A_ACTOR(actor));

        return TRUE;
    }

    ActorType item_type = VAL(actor, BLOCK_ITEM);
    if (VAL(actor, BLOCK_ITEM) != ACT_NULL) {
        switch (item_type) {
        default:
            break;

        case ACT_FIRE_FLOWER:
        case ACT_BEETROOT:
        case ACT_GREEN_LUI:
        case ACT_HAMMER_SUIT: {
            if (from != NULL) {
                GamePlayer* player = get_player(from->player);
                if (player != NULL && player->powerup == POW_NONE)
                    item_type = ACT_SUPER_MUSHROOM;
            }

            break;
        }
        }

        GameActor* item = create_actor(item_type, actor->pos);
        if (item != NULL) {
            if (from != NULL)
                item->player = from->player;

            move_actor(item, Vadd(actor->pos, (FVec2){Flerp(actor->box.start.x, actor->box.end.x, FxHalf)
                                                          - Flerp(item->box.start.x, item->box.end.x, FxHalf),
                                                  -item->box.end.y}));
            skip_interp(item);

            if (item->type != ACT_COIN_POP) {
                switch (item->type) {
                default:
                    break;

                case ACT_PSWITCH: {
                    FLAG_ON(item, FLG_PSWITCH_ONCE);
                    break;
                }

                case ACT_SUPER_MUSHROOM:
                case ACT_1UP_MUSHROOM:
                case ACT_POISON_MUSHROOM: {
                    item->vel.x = Int2Fx(2);
                    if (gamestate()->flags & GF_STUPIDITY)
                        FLAG_ON(item, FLG_POWERUP_STUPID);
                }
                case ACT_FIRE_FLOWER:
                case ACT_BEETROOT:
                case ACT_GREEN_LUI:
                case ACT_STARMAN:
                case ACT_HAMMER_SUIT: {
                    FLAG_ON(item, FLG_POWERUP_SPROUTED);
                    break;
                }
                }

                item->sprout = 32;
                play_state_sound("sprout", PLAY_POS, A_ACTOR(item));
            }
        }
    }

    if (!ANY_FLAG(actor, FLG_BLOCK_REPEAT) || VAL(actor, BLOCK_TIME) > 301) {
        FLAG_ON(actor, FLG_BLOCK_EMPTY);

        if (game_in_starman_coop()) {
            const Fixed refill = Fmax(Fmul(500, Fsqr(Fdiv(actor->pos.x, levelinfo()->size.x))), 10);
            VAL(actor, BLOCK_REFILL) = refill + VAL(actor, BLOCK_PENALTY);
            VAL(actor, BLOCK_PENALTY) += refill;

            if (get_actor(gamestate()->checkpoint) != NULL && VAL(actor, BLOCK_REFILL) >= 600)
                VAL(actor, BLOCK_REFILL) = 0;
        }
    }

    return TRUE;
}

static void bump_note_block(GameActor* actor, GameActor* from, ActorValue angle) {
    VAL(actor, BLOCK_BUMP) = 1;
    VAL(actor, BLOCK_BUMP_ANGLE) = angle;
    FLAG_OFF(actor, FLG_BLOCK_HIDDEN);

    switch (angle) {
    default: {
        from->vel.x = Int2Fx(5);

        play_state_sound("bump", PLAY_POS, A_ACTOR(actor));
        break;
    }

    case 1: {
        from->vel.y = (from->type == ACT_PLAYER) ? Fmul((VAL(from, PLAYER_SPRING) > 0) ? Int2Fx(-19) : Int2Fx(-10),
                                                       get_player_jump(get_player(from->player)))
                                                 : Int2Fx(-10);

        play_state_sound("spring", PLAY_POS, A_ACTOR(actor));
        break;
    }

    case 2: {
        from->vel.x = Int2Fx(-5);

        play_state_sound("bump", PLAY_POS, A_ACTOR(actor));
        break;
    }

    case 3:
        play_state_sound("bump", PLAY_POS, A_ACTOR(actor));
        break;
    }
}

/* =====
   BLOCK
   ===== */

static SolidFlags is_solid(const GameActor* actor) {
    return ANY_FLAG(actor, FLG_BLOCK_HIDDEN)
               ? (((VAL(actor, BLOCK_TYPE) == BLOCK_NOTE) ? SOL_SEMISOLID : SOL_BOTTOM) | SOL_GHOST)
               : SOL_SOLID;
}

static void load() {
    load_sprite("items/block/brick", AKL_NEVER);
    load_sound("bump", AKL_NEVER);
    load_sound("break", AKL_NEVER);
    load_actor(ACT_BLOCK_BUMP);
    load_actor(ACT_BRICK_SHARD);
}

static void load_special(const GameActor* actor) {
    switch (VAL(actor, BLOCK_TYPE)) {
    default: {
        load_sprite_num("items/block/%u", 3, AKL_NEVER);
        load_sprite("items/block/empty", AKL_NEVER);

        break;
    }

    case BLOCK_BRICK: {
        if (ANY_FLAG(actor, FLG_BLOCK_GRAY))
            load_sprite("items/block/brick_gray", AKL_NEVER);
        if (VAL(actor, BLOCK_ITEM) != ACT_NULL || ANY_FLAG(actor, FLG_BLOCK_REPEAT))
            load_sprite("items/block/empty", AKL_NEVER);

        break;
    }

    case BLOCK_STONE: {
        load_sprite("items/block/stone", AKL_NEVER);
        if (VAL(actor, BLOCK_ITEM) != ACT_NULL)
            load_sprite("items/block/empty", AKL_NEVER);
        load_actor(ACT_STONE_SHARD);

        break;
    }

    case BLOCK_NOTE: {
        load_sprite_num("items/block/note/%u", 4, AKL_NEVER);
        load_sound("spring", AKL_NEVER);

        break;
    }

    case BLOCK_SWITCH: {
        switch (VAL(actor, BLOCK_MASK)) {
        default:
            load_sprite_num("items/block/switch/red/%u", 4, AKL_NEVER);
            break;
        case 1:
            load_sprite_num("items/block/switch/blue/%u", 4, AKL_NEVER);
            break;
        }

        load_sound("toggle", AKL_NEVER);

        break;
    }
    }

    if (VAL(actor, BLOCK_ITEM) != ACT_NULL) {
        if (VAL(actor, BLOCK_ITEM) != ACT_COIN_POP)
            load_sound("sprout", AKL_NEVER);

        load_actor(VAL(actor, BLOCK_ITEM));
        switch (VAL(actor, BLOCK_ITEM)) {
        default:
            break;
        case ACT_FIRE_FLOWER:
        case ACT_BEETROOT:
        case ACT_GREEN_LUI:
        case ACT_HAMMER_SUIT:
            load_actor(ACT_SUPER_MUSHROOM);
            break;
        }
    }
}

static void create(GameActor* actor) {
    actor->box.start.x = actor->box.start.y = Fx0;
    actor->box.end.x = actor->box.end.y = Int2Fx(32);

    actor->depth = 1310719;

    VAL(actor, BLOCK_BUMP_ANGLE) = 3;
}

static void pre_tick(GameActor* actor) {
    if (VAL(actor, BLOCK_BUMP) > 0) {
        ++VAL(actor, BLOCK_BUMP);
        if (VAL(actor, BLOCK_BUMP) > (((VAL(actor, BLOCK_TYPE) == BLOCK_BRICK || VAL(actor, BLOCK_TYPE) == BLOCK_NOTE)
                                          && ANY_FLAG(actor, FLG_BLOCK_EMPTY))
                                          ? (ANY_FLAG(actor, FLG_BLOCK_GRAY) ? 10 : 11)
                                          : (ANY_FLAG(actor, FLG_BLOCK_GRAY) ? 6 : 10)))
        {
            VAL(actor, BLOCK_BUMP) = 0;
        }
    }

    if (VAL(actor, BLOCK_TIME) >= 1 && VAL(actor, BLOCK_TIME) <= 301)
        ++VAL(actor, BLOCK_TIME);

    if (VAL(actor, BLOCK_REFILL) > 0) {
        if (--VAL(actor, BLOCK_REFILL) <= 0)
            FLAG_OFF(actor, FLG_BLOCK_EMPTY);

        if (VAL(actor, BLOCK_PENALTY) > 0 && get_actor(gamestate()->checkpoint) == NULL
            && !in_any_view(actor->pos, Int2Fx(-200), VEF_ALL))
        {
            --VAL(actor, BLOCK_PENALTY);
        }
    }
}

static void post_tick(GameActor* actor) {
    if (VAL(actor, BLOCK_BUMP) > 0)
        VAL(actor, BLOCK_FRAME) = 0;
    else
        VAL(actor, BLOCK_FRAME) += 9;
}

static void draw(const GameActor* actor) {
    if (ANY_FLAG(actor, FLG_BLOCK_HIDDEN))
        return;

    batch_reset();

    Uint8 bump = 0;
    if (VAL(actor, BLOCK_BUMP) > 0) {
        switch (VAL(actor, BLOCK_TYPE)) {
        default: {
            switch (VAL(actor, BLOCK_BUMP)) {
            default:
                break;
            case 2:
            case 9:
                bump = 1;
                break;
            case 3:
            case 8:
                bump = 2;
                break;
            case 4:
            case 7:
                bump = 3;
                break;
            case 5:
            case 6:
                bump = 4;
                break;
            }

            break;
        }

        case BLOCK_BRICK:
        case BLOCK_NOTE: {
            if (ANY_FLAG(actor, FLG_BLOCK_EMPTY) && VAL(actor, BLOCK_TYPE) != BLOCK_NOTE) {
                if (ANY_FLAG(actor, FLG_BLOCK_GRAY)) {
                    switch (VAL(actor, BLOCK_BUMP)) {
                    default:
                        break;
                    case 2:
                    case 9:
                        bump = 1;
                        break;
                    case 3:
                    case 8:
                        bump = 2;
                        break;
                    case 4:
                    case 7:
                        bump = 3;
                        break;
                    case 5:
                    case 6:
                        bump = 4;
                        break;
                    }
                } else {
                    switch (VAL(actor, BLOCK_BUMP)) {
                    default:
                        break;
                    case 2:
                        bump = 2;
                        break;
                    case 3:
                        bump = 4;
                        break;
                    case 4:
                        bump = 6;
                        break;
                    case 5:
                    case 8:
                        bump = 7;
                        break;
                    case 6:
                    case 7:
                        bump = 8;
                        break;
                    case 9:
                        bump = 5;
                        break;
                    case 10:
                        bump = 3;
                        break;
                    }
                }
            } else if (ANY_FLAG(actor, FLG_BLOCK_GRAY)) {
                switch (VAL(actor, BLOCK_BUMP)) {
                default:
                    break;
                case 2:
                case 6:
                    bump = 1;
                    break;
                case 3:
                case 5:
                    bump = 2;
                    break;
                case 4:
                    bump = 3;
                    break;
                }
            } else {
                switch (VAL(actor, BLOCK_BUMP)) {
                default:
                    break;
                case 2:
                case 10:
                    bump = 3;
                    break;
                case 3:
                case 9:
                    bump = 6;
                    break;
                case 4:
                case 8:
                    bump = 8;
                    break;
                case 5:
                case 7:
                    bump = 10;
                    break;
                case 6:
                    bump = 11;
                    break;
                }
            }

            break;
        }
        }
    }
    switch (VAL(actor, BLOCK_BUMP_ANGLE)) {
    default:
        batch_offset(B_F3_XY(bump, 0.f));
        break;
    case 1:
        batch_offset(B_F3_XY(0.f, -bump));
        break;
    case 2:
        batch_offset(B_F3_XY(-bump, 0.f));
        break;
    case 3:
        batch_offset(B_F3_XY(0.f, bump));
        break;
    }

    const char* sprite = "items/block/empty";
    if (!ANY_FLAG(actor, FLG_BLOCK_EMPTY) || VAL(actor, BLOCK_TYPE) == BLOCK_NOTE
        || VAL(actor, BLOCK_TYPE) == BLOCK_SWITCH || VAL(actor, BLOCK_REFILL) > 0)
    {
        switch (VAL(actor, BLOCK_TYPE)) {
        default:
            sprite = fmt("items/block/%i", (VAL(actor, BLOCK_FRAME) / 100) % 3);
            break;
        case BLOCK_BRICK:
            sprite = ANY_FLAG(actor, FLG_BLOCK_GRAY) ? "items/block/brick_gray" : "items/block/brick";
            break;
        case BLOCK_STONE:
            sprite = "items/block/stone";
            break;
        case BLOCK_NOTE:
            sprite = fmt("items/block/note/%i", (VAL(actor, BLOCK_FRAME) / 100) % 4);
            break;
        case BLOCK_SWITCH:
            sprite = fmt((VAL(actor, BLOCK_MASK) == 1) ? "items/block/switch/blue/%i" : "items/block/switch/red/%i",
                (VAL(actor, BLOCK_FRAME) / 100) % 3);
            break;
        }
    }

    if (VAL(actor, BLOCK_REFILL) > 0)
        batch_color(B_U4_GRAY);

    draw_actor(actor, sprite, FALSE);
    if (VAL(actor, BLOCK_REFILL) >= 50) {
        batch_offset(B_F3_XY(-16.f, -16.f + bump));
        batch_color(B_U4_WHITE);
        batch_align(B_ALIGN_CENTER);
        batch_string("hud", 16.f, fmt("%i", VAL(actor, BLOCK_REFILL) / 50));
    }
}

static void on_other_sides(GameActor* actor, GameActor* from) {
    switch (from->type) {
    default:
        break;

    case ACT_KOOPA_SHELL:
    case ACT_BUZZY_SHELL: {
        if (from->vel.x != Fx0)
            bump_block(actor, from, TRUE);

        break;
    }

    case ACT_CODER_CLONE_RUN: {
        bump_block(actor, from, TRUE);
        break;
    }

    case ACT_THWOMP: {
        if (VAL(actor, BLOCK_ITEM) == ACT_NULL) {
            bump_block(actor, from, TRUE);
            if (ANY_FLAG(actor, FLG_DESTROY))
                FLAG_ON(from, FLG_THWOMP_HIT_BRICK);
        }

        break;
    }

    case ACT_BEETROOT_PROJECTILE:
    case ACT_SILVER_HAMMER_PROJECTILE: {
        const GamePlayer* player = get_player(from->player);
        if ((player != NULL
                || ((VAL(actor, BLOCK_TYPE) == BLOCK_BRICK || VAL(actor, BLOCK_TYPE) == BLOCK_STONE)
                    && VAL(actor, BLOCK_ITEM) == ACT_NULL))
            && bump_block(actor, from, TRUE))
        {
            FLAG_ON(from, FLG_PROJECTILE_HIT_BLOCK);
        }

        break;
    }

    case ACT_BULLET_PROJECTILE: {
        if (VAL(actor, BLOCK_TYPE) != BLOCK_STONE)
            bump_block(actor, from, TRUE);

        break;
    }
    }
}

static void on_top(GameActor* actor, GameActor* from) {
    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        if (VAL(actor, BLOCK_TYPE) == BLOCK_NOTE) {
            bump_note_block(actor, from, 1);
            return;
        }

        break;
    }

    case ACT_KOOPA_SHELL:
    case ACT_CODER_CLONE_RUN:
    case ACT_BUZZY_SHELL:
        return;
    }

    on_other_sides(actor, from);
}

static void on_left(GameActor* actor, GameActor* from) {
    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        if (VAL(actor, BLOCK_TYPE) == BLOCK_NOTE) {
            bump_note_block(actor, from, 2);
            return;
        }

        break;
    }
    }

    on_other_sides(actor, from);
}

static void on_bottom(GameActor* actor, GameActor* from) {
    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        FLAG_OFF(actor, FLG_BLOCK_HIDDEN);
        if (VAL(actor, BLOCK_TYPE) != BLOCK_STONE) {
            const GamePlayer* player = get_player(from->player);
            bump_block(actor, from, player != NULL && player->powerup != POW_NONE);
        }

        break;
    }

    case ACT_BEETROOT_PROJECTILE:
    case ACT_SILVER_HAMMER_PROJECTILE: {
        if (!ANY_FLAG(actor, FLG_BLOCK_HIDDEN))
            on_other_sides(actor, from);

        break;
    }

    case ACT_BULLET_PROJECTILE: {
        if (!ANY_FLAG(actor, FLG_BLOCK_HIDDEN) && VAL(actor, BLOCK_TYPE) != BLOCK_STONE)
            on_other_sides(actor, from);

        break;
    }
    }
}

static void on_right(GameActor* actor, GameActor* from) {
    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        if (VAL(actor, BLOCK_TYPE) == BLOCK_NOTE) {
            bump_note_block(actor, from, 0);
            return;
        }

        break;
    }
    }

    on_other_sides(actor, from);
}

const ActorTable TAB_BLOCK = {
    .is_solid = is_solid,
    .load = load,
    .load_special = load_special,
    .create = create,
    .pre_tick = pre_tick,
    .post_tick = post_tick,
    .draw = draw,
    .on_top = on_top,
    .on_left = on_left,
    .on_bottom = on_bottom,
    .on_right = on_right,
};

/* ==========
   BLOCK BUMP
   ========== */

static void create_bump(GameActor* actor) {
    actor->box.start.y = Int2Fx(-8);
    actor->box.end.x = Int2Fx(32);

    FLAG_OFF(actor, FLG_VISIBLE);
}

static void tick_bump(GameActor* actor) {
    if (VAL(actor, BLOCK_BUMP) > 6) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    collide_actor(actor);
    ++VAL(actor, BLOCK_BUMP);
}

const ActorTable TAB_BLOCK_BUMP = {
    .create = create_bump,
    .tick = tick_bump,
};

/* ==============
   P-SWITCH BLOCK
   ============== */

const ActorTable TAB_PSWITCH_BLOCK = {
    .is_solid = is_solid,
    .load = load,
    .create = create,
    .pre_tick = pre_tick,
    .post_tick = post_tick,
    .draw = draw,
    .on_top = on_top,
    .on_left = on_left,
    .on_bottom = on_bottom,
    .on_right = on_right,
};

/* ============
   SWITCH BLOCK
   ============ */

SolidFlags switch_is_solid(const GameActor* actor) {
    return ANY_FLAG(actor, FLG_BLOCK_HIDDEN) ? 0 : SOL_SOLID;
}

static void load_switch() {
    load_sprite("items/block/switch/red", AKL_NEVER);
}

static void load_switch_special(const GameActor* actor) {
    switch (VAL(actor, BLOCK_MASK)) {
    default:
        break;
    case 1:
        load_sprite("items/block/switch/blue", AKL_NEVER);
        break;
    }
}

static void create_switch(GameActor* actor) {
    actor->box.end.x = actor->box.end.y = Int2Fx(32);
    actor->depth = 1310719;
}

static void draw_switch(const GameActor* actor) {
    batch_reset();

    const char* sprite = "items/block/switch/red";
    switch (VAL(actor, BLOCK_MASK)) {
    default:
        break;
    case 1:
        sprite = "items/block/switch/blue";
        break;
    }

    batch_color(B_U4_ALPHA(ANY_FLAG(actor, FLG_BLOCK_HIDDEN) ? 56 : 255));
    draw_actor(actor, sprite, FALSE);
}

const ActorTable TAB_SWITCH_BLOCK = {
    .is_solid = switch_is_solid,
    .load = load_switch,
    .load_special = load_switch_special,
    .create = create_switch,
    .draw = draw_switch,
};
