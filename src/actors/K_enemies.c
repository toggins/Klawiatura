#include "K_audio.h"

#include "actors/K_artillery.h"
#include "actors/K_enemies.h"
#include "actors/K_goomba.h"
#include "actors/K_koopa.h"
#include "actors/K_lakitu.h"
#include "actors/K_player.h"
#include "actors/K_points.h"
#include "actors/K_projectiles.h"

void move_enemy(GameActor* actor, FVec2 speed, Bool edge) {
    const LevelInfo* level_info = levelinfo();
    if (actor->pos.y
        > (level_info->size.y
            + ((actor->type == ACT_KOOPA && (gamestate()->flags & GF_LIBERATION)) ? Int2Fx(100) : Int2Fx(32))))
    {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    if (!ANY_FLAG(actor, FLG_ENEMY_ACTIVE)) {
        switch (actor->type) {
        default: {
            if (in_any_view(actor->pos, Int2Fx(-32), VEF_ALL)) {
                actor->vel.x = ANY_FLAG(actor, FLG_X_FLIP) ? -speed.x : speed.x;
                FLAG_ON(actor, FLG_ENEMY_ACTIVE);
            }

            break;
        }

        case ACT_CLONE:
        case ACT_CODER_CLONE:
        case ACT_CLONE_3A: {
            if (in_any_view(actor->pos,
                    ((level_info->bounds.end.y - level_info->bounds.start.y) <= F_SCREEN_HEIGHT) ? Int2Fx(-32)
                                                                                                 : Int2Fx(-64),
                    VEF_ALL))
            {
                actor->vel.x = ANY_FLAG(actor, FLG_X_FLIP) ? -speed.x : speed.x;
                FLAG_ON(actor, FLG_ENEMY_ACTIVE);
            }

            break;
        }
        }
    }

    actor->vel.y += speed.y;
    displace_actor(actor, Int2Fx(10), FALSE);

    if (edge && TOUCHING(actor, TOUCH_BOTTOM)) {
        const Fixed ex = ANY_FLAG(actor, FLG_X_FLIP) ? (actor->pos.x + actor->box.start.x - Fx1)
                                                     : (actor->pos.x + actor->box.end.x);
        if (!touching_solid(
                (FRect){
                    {ex,       actor->pos.y + actor->box.start.y    },
                    {ex + Fx1, actor->pos.y + actor->box.end.y + Fx1}
        },
                SOL_SOLID | SOL_SLOPE | SOL_TOP))
        {
            if (actor->vel.x < Fx0) {
                actor->vel.x = speed.x;
                FLAG_OFF(actor, FLG_X_FLIP);
            } else if (actor->vel.x > Fx0) {
                actor->vel.x = -speed.x;
                FLAG_ON(actor, FLG_X_FLIP);
            }
        }
    }

    collide_actor(actor);
    VAL_TICK(actor, ENEMY_TURN);

    if (TOUCHING(actor, TOUCH_LEFT | TOUCH_RIGHT)) {
        actor->vel.x = TOUCHING(actor, TOUCH_RIGHT) ? -speed.x : speed.x;
        if (actor->vel.x < Fx0)
            FLAG_ON(actor, FLG_X_FLIP);
        else
            FLAG_OFF(actor, FLG_X_FLIP);
    }
}

void turn_enemy(GameActor* actor) {
    if (VAL(actor, ENEMY_TURN) > 0) {
        ++VAL(actor, ENEMY_TURN);
        return;
    }

    actor->vel.x = -actor->vel.x;
    if (actor->vel.x < Fx0)
        FLAG_ON(actor, FLG_X_FLIP);
    else if (actor->vel.x > Fx0)
        FLAG_OFF(actor, FLG_X_FLIP);

    VAL(actor, ENEMY_TURN) = 2;
}

GameActor* kill_enemy(GameActor* actor, GameActor* from, Bool kick) {
    if (actor == NULL)
        return NULL;

    switch (actor->type) {
    default:
        break;

    case ACT_GOOMBA: {
        if (!ANY_FLAG(actor, FLG_GOOMBA_STONE))
            break;

        GameActor* shard = create_actor(ACT_STONE_SHARD, Vadd(actor->pos, (FVec2){Int2Fx(8), Int2Fx(-16)}));
        if (shard != NULL) {
            shard->vel.x = Int2Fx(2);
            shard->vel.y = Int2Fx(-8);
        }
        shard = create_actor(ACT_STONE_SHARD, Vadd(actor->pos, (FVec2){Int2Fx(8), Int2Fx(-8)}));
        if (shard != NULL) {
            shard->vel.x = Int2Fx(4);
            shard->vel.y = Int2Fx(-7);
        }
        shard = create_actor(ACT_STONE_SHARD, Vadd(actor->pos, (FVec2){Int2Fx(-8), Int2Fx(-8)}));
        if (shard != NULL) {
            shard->vel.x = Int2Fx(-4);
            shard->vel.y = Int2Fx(-7);
        }
        shard = create_actor(ACT_STONE_SHARD, Vadd(actor->pos, (FVec2){Int2Fx(-8), Int2Fx(-16)}));
        if (shard != NULL) {
            shard->vel.x = Int2Fx(-2);
            shard->vel.y = Int2Fx(-8);
        }

        FLAG_ON(actor, FLG_DESTROY);

        play_state_sound("break", PLAY_POS, A_ACTOR(actor));

        return NULL;
    }

    case ACT_PIRANHA_PLANT:
    case ACT_ROTODISC:
    case ACT_PODOBOO: {
        FLAG_ON(actor, FLG_DESTROY);

        if (kick)
            play_state_sound("kick", PLAY_POS, A_ACTOR(actor));

        return NULL;
    }

    case ACT_BULLET_BILL:
    case ACT_CANNON_BALL: {
        if (ANY_FLAG(actor, FLG_ARTILLERY_DEAD))
            return actor;

        if (actor->vel.x > Fx0)
            actor->vel.x = 147456;
        else if (actor->vel.x < Fx0)
            actor->vel.x = -147456;
        actor->vel.y = Fx0;

        FLAG_ON(actor, FLG_ARTILLERY_DEAD);

        if (kick)
            play_state_sound("kick", PLAY_POS, A_ACTOR(actor));

        return actor;
    }

    case ACT_JAWS_CLONE: {
        FLAG_ON(actor, FLG_DESTROY);

        if (kick)
            play_state_sound("vo/clone/jaws_dead", PLAY_POS, A_ACTOR(actor));

        return NULL;
    }
    }

    GameActor* dead = create_actor(ACT_DEAD, actor->pos);
    if (dead != NULL) {
        VAL(dead, DEAD_TYPE) = actor->type;
        dead->flags = actor->flags & ~(FLG_DESTROY | FLG_FREEZE);

        switch (actor->type) {
        default:
            break;

        case ACT_KOOPA: {
            if (gamestate()->flags & GF_LIBERATION)
                create_actor(ACT_KOOPA_SIGN, Vadd(actor->pos, (FVec2){Fx0, Int2Fx(-19)}));

            break;
        }

        case ACT_LAKITU: {
            VAL(dead, LAKITU_SPEED) = VAL(actor, LAKITU_SPEED);
            VAL(dead, LAKITU_THROW_SPEED) = VAL(actor, LAKITU_THROW_SPEED);
            VAL(dead, LAKITU_THROW_SPEED2) = VAL(actor, LAKITU_THROW_SPEED2);
            VAL(dead, LAKITU_AGGRO) = VAL(actor, LAKITU_AGGRO);
            VAL(dead, LAKITU_AGGRO_START) = VAL(actor, LAKITU_AGGRO_START);
            VAL(dead, LAKITU_AGGRO_END) = VAL(actor, LAKITU_AGGRO_END);

            break;
        }

        case ACT_CLONE: {
            FLAG_OFF(dead, FLG_X_FLIP);
            break;
        }

        case ACT_CODER_CLONE: {
            create_actor(ACT_CODER_CLONE_KEYBOARD, Vadd(actor->pos, (FVec2){Int2Fx(2), Int2Fx(-15)}));
            break;
        }
        }

        if (kick) {
            const Fixed r = Int2Fx(rng(5));
            const Fixed dir = 77208 + Fmul(r, 12868);
            dead->vel.x = Fmul(Fcos(dir), Int2Fx(3));
            dead->vel.y = Fmul(Fsin(dir), Int2Fx(-3));

            switch (actor->type) {
            default: {
                play_state_sound("kick", PLAY_POS, A_ACTOR(actor));
                break;
            }

            case ACT_CLONE: {
                play_state_sound("vo/clone/a_dead", PLAY_POS, A_ACTOR(actor));
                break;
            }

            case ACT_BIG_CLONE: {
                play_state_sound("vo/clone/big_dead", PLAY_POS, A_ACTOR(actor));
                break;
            }

            case ACT_CODER_CLONE: {
                if (from != NULL && from->type == ACT_CODER_CLONE_RUN) {
                    // !!! CLIENT-SIDE !!!
                    play_state_sound(LFMT("vo.clone.coder_hurt"), PLAY_POS, A_ACTOR(actor));
                    // !!! CLIENT-SIDE !!!
                } else {
                    play_state_sound("kick", PLAY_POS, A_ACTOR(actor));
                }

                break;
            }

            case ACT_CLONE_3A: {
                play_state_sound("vo/clone/3a_dead", PLAY_POS, A_ACTOR(actor));
                break;
            }
            }
        }

        align_interp(dead, actor);
    }

    FLAG_ON(actor, FLG_DESTROY);
    mark_ambush_winner(from);
    return dead;
}

Bool check_stomp(GameActor* actor, GameActor* from, Fixed offset, Sint32 points, Bool hurt) {
    if (actor == NULL || from == NULL || from->type != ACT_PLAYER)
        return FALSE;

    if ((VAL(from, PLAYER_STARMAN) > 0 && hurt) || from->pos.y >= (actor->pos.y + offset)) {
        if (hurt)
            maybe_hit_player(actor, from);

        return FALSE;
    }

    if (from->vel.y >= Fx0 || ANY_FLAG(from, FLG_PLAYER_STOMP)) {
        GamePlayer* player = get_player(from->player);
        from->vel.y
            = Fmul((player != NULL && ANY_INPUT(player, GI_JUMP)) ? Int2Fx(-13) : Int2Fx(-8), get_player_jump(player));
        FLAG_ON(from, FLG_PLAYER_STOMP);

        give_points(actor, player, points);

        switch (actor->type) {
        default: {
            play_state_sound("stomp", PLAY_POS, A_ACTOR(actor));
            break;
        }

        case ACT_GOOMBA: {
            if (ANY_FLAG(actor, FLG_GOOMBA_STONE)) {
                if (!ANY_FLAG(actor, FLG_GOOMBA_STONE_HURT))
                    play_state_sound("bump", PLAY_POS, A_ACTOR(actor));
            } else {
                play_state_sound("stomp", PLAY_POS, A_ACTOR(actor));
            }

            break;
        }

        case ACT_CLONE: {
            play_state_sound("vo/clone/a_stomp", PLAY_POS, A_ACTOR(actor));
            break;
        }

        case ACT_BIG_CLONE: {
            play_state_sound("vo/clone/big_dead", PLAY_POS, A_ACTOR(actor));
            break;
        }

        case ACT_CODER_CLONE: {
            // !!! CLIENT SIDE !!!
            play_state_sound(LFMT("vo.clone.coder_hurt"), PLAY_POS, A_ACTOR(actor));
            // !!! CLIENT SIDE !!!

            break;
        }
        }

        return TRUE;
    }

    return FALSE;
}

Bool maybe_hit_player(GameActor* actor, GameActor* from) {
    if (actor == NULL || from == NULL || from->type != ACT_PLAYER)
        return FALSE;

    if (VAL(from, PLAYER_STARMAN) > 0) {
        player_starman(from, actor);
        return FALSE;
    }

    return hit_player(from);
}

void hit_bump(GameActor* actor, GameActor* from, Sint32 points) {
    if (actor == NULL || from == NULL || actor->sprout > 0)
        return;

    GamePlayer* player = get_player(from->player);
    if (player == NULL)
        return;

    give_points(actor, player, points);
    kill_enemy(actor, from, TRUE);
}

Bool hit_shell(GameActor* actor, GameActor* from) {
    if (actor == NULL || from == NULL || (from->vel.x == Fx0 && from->type != ACT_CODER_CLONE_RUN))
        return FALSE;

    if (from->type == ACT_CODER_CLONE_RUN) {
        const LevelInfo* level_info = levelinfo();
        if (!in_any_view(actor->pos,
                ((level_info->bounds.end.y - level_info->bounds.start.y) <= F_SCREEN_HEIGHT) ? Int2Fx(-32)
                                                                                             : Int2Fx(-64),
                VEF_ALL))
        {
            return TRUE;
        }
    } else {
        if (!in_any_view(actor->pos, Int2Fx(-32), VEF_ALL))
            return TRUE;
    }

    if ((actor->type == ACT_KOOPA_SHELL || actor->type == ACT_CODER_CLONE_RUN || actor->type == ACT_BUZZY_SHELL)
        && (actor->vel.x != Fx0 || actor->type == ACT_CODER_CLONE_RUN))
    {
        VAL(actor, SHELL_COMBO) = VAL(from, SHELL_COMBO) = 0;
        give_points(from, get_player(from->player), 100);
        kill_enemy(from, from, TRUE);
    }

    Sint32 points = 0;
    switch (VAL(from, SHELL_COMBO)++) {
    case 0:
        points = 100;
        break;
    case 1:
        points = 200;
        break;
    case 2:
        points = 500;
        break;
    case 3:
        points = 1000;
        break;
    case 4:
        points = 2000;
        break;
    case 5:
        points = 5000;
        break;

    default: {
        points = -1;
        VAL(from, SHELL_COMBO) = 0;
        break;
    }
    }
    give_points(actor, get_player(from->player), points);

    kill_enemy(actor, from, TRUE);
    return TRUE;
}

void hit_fireball(GameActor* actor, GameActor* from, Sint32 points) {
    if (actor == NULL || from == NULL)
        return;

    GamePlayer* player = get_player(from->player);
    if (player == NULL)
        return;

    give_points(actor, player, points);
    kill_enemy(actor, from, TRUE);
    FLAG_ON(from, FLG_PROJECTILE_HIT | FLG_PROJECTILE_HIT_ENEMY);
}

void hit_beetroot(GameActor* actor, GameActor* from, Sint32 points) {
    if (actor == NULL || from == NULL || ANY_FLAG(from, FLG_PROJECTILE_SINK))
        return;

    GamePlayer* player = get_player(from->player);
    if (player == NULL)
        return;

    give_points(actor, player, points);
    kill_enemy(actor, from, TRUE);
    FLAG_ON(from, FLG_PROJECTILE_HIT | FLG_PROJECTILE_HIT_ENEMY);
}

void hit_hammer(GameActor* actor, GameActor* from, Sint32 points) {
    hit_fireball(actor, from, points);
}

void hit_bullet(GameActor* actor, GameActor* from, Sint32 points) {
    hit_fireball(actor, from, points);
}

void block_fireball(GameActor* from) {
    if (from != NULL && get_player(from->player) != NULL) {
        FLAG_ON(from, FLG_PROJECTILE_HIT | FLG_PROJECTILE_HIT_BLOCK);
        play_state_sound("bump", PLAY_POS, A_ACTOR(from));
    }
}

void block_beetroot(GameActor* from) {
    block_fireball(from);
}

void block_bullet(GameActor* from) {
    block_fireball(from);
}

void mark_ambush_winner(GameActor* actor) {
    GameSequence* sequence = get_sequence();
    if (sequence->type == GS_AMBUSH && actor != NULL && get_player(actor->player) != NULL)
        sequence->activator = actor->player;
}

void increase_ambush() {
    GameSequence* sequence = get_sequence();
    if (sequence->type == GS_AMBUSH)
        ++sequence->state;
}

void decrease_ambush() {
    GameSequence* sequence = get_sequence();
    if (sequence->type == GS_AMBUSH)
        --sequence->state;
}

/* ==========
   DEAD ENEMY
   ========== */

static void create_dead(GameActor* actor) {
    actor->depth = -1;
}

static void tick_dead(GameActor* actor) {
    ++VAL(actor, DEAD_FRAME);

    move_actor(actor, Vadd(actor->pos, actor->vel));
    actor->vel.y += 13107;

    switch (VAL(actor, DEAD_TYPE)) {
    default: {
        if (below_nearest_view(actor->pos, Int2Fx(128)))
            FLAG_ON(actor, FLG_DESTROY);

        break;
    }

    case ACT_LAKITU: {
        if (below_nearest_view(actor->pos, Int2Fx(50))) {
            FLAG_OFF(actor, FLG_VISIBLE);
            actor->vel.y = Fx0;
            ++VAL(actor, DEAD_RESPAWN);
        }

        if (VAL(actor, DEAD_RESPAWN) <= 300)
            break;

        const GamePlayer* nearest = NULL;
        const PlayerID num_players = gamecontext()->num_players;
        for (PlayerID i = 0; i < num_players; i++) {
            const GamePlayer* player = get_player(i);
            if (player != NULL && (nearest == NULL || nearest->pos.x < player->pos.x))
                nearest = player;
        }

        if (nearest != NULL) {
            FVec2 lpos = get_player_view(nearest);
            if ((gamestate()->flags & GF_STARMAN_RUNNING) && num_players <= 1) {
                lpos.x += Int2Fx(800) + Int2Fx(rng(800));
                lpos.y += Int2Fx(200) + Int2Fx(rng(300));
            } else {
                lpos.x += F_SCREEN_WIDTH + Int2Fx(200);
                lpos.y += Int2Fx(72) + Int2Fx(rng(16));
                lpos.y -= Int2Fx(rng(16));
            }

            GameActor* lakitu = create_actor(ACT_LAKITU, lpos);
            if (lakitu != NULL) {
                VAL(lakitu, LAKITU_SPEED) = VAL(actor, LAKITU_SPEED);
                VAL(lakitu, LAKITU_THROW_SPEED) = VAL(actor, LAKITU_THROW_SPEED);
                VAL(lakitu, LAKITU_THROW_SPEED2) = VAL(actor, LAKITU_THROW_SPEED2);
                VAL(lakitu, LAKITU_AGGRO) = VAL(actor, LAKITU_AGGRO);
                VAL(lakitu, LAKITU_AGGRO_START) = VAL(actor, LAKITU_AGGRO_START);
                VAL(lakitu, LAKITU_AGGRO_END) = VAL(actor, LAKITU_AGGRO_END);
                FLAG_ON(lakitu, actor->flags & (FLG_LAKITU_FAST | FLG_LAKITU_SPAWNED));
            }
        }

        FLAG_ON(actor, FLG_DESTROY);
        break;
    }

    case ACT_BOSS_BASS: {
        if (below_nearest_view(actor->pos, Int2Fx(50))) {
            FLAG_OFF(actor, FLG_VISIBLE);
            actor->vel.y = Fx0;
            ++VAL(actor, DEAD_RESPAWN);
        }

        if (VAL(actor, DEAD_RESPAWN) <= 0)
            break;

        const GamePlayer* nearest = NULL;
        const Fixed lend = levelinfo()->size.x - Int2Fx(1200);
        for (PlayerID i = 0, n = gamecontext()->num_players; i < n; i++) {
            const GamePlayer* player = get_player(i);
            if (player != NULL && player->pos.x < lend && (nearest == NULL || nearest->pos.x < player->pos.x))
                nearest = player;
        }

        if (nearest == NULL) {
            VAL(actor, DEAD_RESPAWN) = 0;
            break;
        }
        if (VAL(actor, DEAD_RESPAWN) <= 300)
            break;

        FVec2 lpos = get_player_view(nearest);
        lpos.x += F_SCREEN_WIDTH + Int2Fx(200);

        const GameActor* water = get_actor(gamestate()->water);
        if (water != NULL)
            lpos.y = water->pos.y;

        create_actor(ACT_BOSS_BASS, lpos);

        FLAG_ON(actor, FLG_DESTROY);
        break;
    }
    }
}

const ActorTable TAB_DEAD = {
    .tick = tick_dead,
    .draw = draw_dead_actor,
};
