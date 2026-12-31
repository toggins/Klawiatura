#include "K_audio.h"
#include "K_replay.h"
#include "K_string.h"
#include "K_video.h"

#include "actors/K_enemies.h"
#include "actors/K_hazards.h"
#include "actors/K_platform.h"
#include "actors/K_player.h"
#include "actors/K_points.h"
#include "actors/K_powerups.h"
#include "actors/K_projectiles.h"
#include "actors/K_screen.h"
#include "actors/K_warp.h"
#include "actors/K_water.h"

static PlayerFrame get_player_frame(const GameActor* actor) {
    if (actor == NULL)
        return PF_IDLE;

    switch (VAL(actor, PLAYER_ANIMATION)) {
    default:
        return VAL(actor, PLAYER_ANIMATION);

    case PF_WALK:
        return PF_WALK1 + (Fx2Int(VAL(actor, PLAYER_FRAME)) % 3);

    case PF_FIRE:
        return PF_FIRE1 + (Fx2Int(VAL(actor, PLAYER_FRAME)) % 2);

    case PF_SWIM:
        return (VAL(actor, PLAYER_FRAME) < Int2Fx(6)) ? (PF_SWIM1 + Fx2Int(VAL(actor, PLAYER_FRAME)))
                                                      : (PF_SWIM7 + (Fx2Int(VAL(actor, PLAYER_FRAME)) % 2));

    case PF_GROW: {
        const GamePlayer* player = get_player(actor->player);
        return PF_GROW1
               + (Fx2Int(VAL(actor, PLAYER_FRAME))
                   % ((player == NULL || player->powerup == POW_NONE || player->powerup == POW_SUPER_MUSHROOM) ? 3
                                                                                                               : 4));
    }
    }

    return PF_IDLE;
}

Bool hit_player(GameActor* actor) {
    if (actor == NULL || actor->type != ACT_PLAYER || VAL(actor, PLAYER_FLASH) > 0 || VAL(actor, PLAYER_STARMAN) > 0
        || get_actor(VAL(actor, PLAYER_WARP)) != NULL || ANY_FLAG(actor, FLG_PLAYER_WARP_OUT) || in_blocking_sequence()
        || get_sequence()->type == GS_BOSS_END)
    {
        return FALSE;
    }

    GamePlayer* player = get_player(actor->player);
    if (player != NULL) {
        if (player->powerup == POW_NONE) {
            kill_player(actor);
            return TRUE;
        }

        player->powerup = (player->powerup == POW_SUPER_MUSHROOM) ? POW_NONE : POW_SUPER_MUSHROOM;
    }

    VAL(actor, PLAYER_FLASH) = 100;
    VAL(actor, PLAYER_ANIMATION) = PF_GROW;
    VAL(actor, PLAYER_FRAME) = Fx0;

    play_state_sound("warp", PLAY_POS, A_ACTOR(actor));

    return TRUE;
}

GameActor* kill_player(GameActor* actor) {
    if (actor == NULL || actor->type != ACT_PLAYER)
        return NULL;

    GameActor* dead = create_actor(ACT_PLAYER_DEAD, actor->pos);
    if (dead == NULL)
        return NULL;
    dead->player = actor->player;
    align_interp(dead, actor);

    const PlayerID num_players = gamecontext()->num_players;
    const GameState* game_state = gamestate();

    GamePlayer* player = get_player(actor->player);
    if (player != NULL) {
        if (num_players > 1) {
            player->lives -= (game_state->flags & GF_STARMAN_RUNNING)
                                 ? ((get_actor(game_state->checkpoint) == NULL) ? 4 : 20)
                                 : 1;
        }
        player->powerup = POW_NONE;
        player->actor = dead->id;

        update_player_track(player);
    }

    FLAG_ON(actor, FLG_DESTROY);

    Bool force_lose = FALSE;

    const GameActor* hazard = get_actor(game_state->hazard);
    if (hazard != NULL && hazard->type == ACT_RISING_LAVA && hazard->vel.y < Fx0) {
        force_lose = TRUE;
        for (PlayerID i = 0; i < num_players; i++) {
            const GamePlayer* oplayer = get_player(i);
            if (oplayer == NULL)
                continue;

            const GameActor* opawn = get_actor(oplayer->actor);
            if (opawn != NULL && opawn->type == ACT_PLAYER) {
                force_lose = FALSE;
                break;
            }
        }
    }

    if (in_blocking_sequence() || num_players <= 1 || all_players_dead() || game_state->clock == 0 || force_lose)
        set_sequence(GS_LOSE, player, 0);
    else
        play_state_sound((player == NULL || player->lives >= 0) ? "lose" : "dead", PLAY_POS, A_ACTOR(dead));

    return dead;
}

void grow_player(GameActor* actor, GameActor* from, PlayerPowerup powerup) {
    if (actor == NULL || actor->type != ACT_PLAYER || powerup == POW_NONE)
        return;

    GamePlayer* player = get_player(actor->player);
    if (player == NULL)
        return;

    play_state_sound("grow", PLAY_POS, A_ACTOR(actor));

    const PlayerPowerup last_powerup = player->powerup;
    if (powerup != POW_SUPER_MUSHROOM && last_powerup == POW_NONE && from != NULL
        && ANY_FLAG(from, FLG_POWERUP_SPROUTED | FLG_POWERUP_DROPPED)
        && (get_player(from->player) == NULL || from->player == player->id))
    {
        powerup = POW_SUPER_MUSHROOM;
    }

    if (last_powerup == powerup || (powerup == POW_SUPER_MUSHROOM && last_powerup != POW_NONE)) {
        give_points(NULL, player, 1000);
        return;
    }

    player->powerup = powerup;
    player->score += 1000;
    VAL(actor, PLAYER_ANIMATION) = PF_GROW;
    VAL(actor, PLAYER_FRAME) = Fx0;

    if (last_powerup == POW_NONE && !ANY_FLAG(actor, FLG_PLAYER_DUCK)) {
        actor->box.start.y = Int2Fx(-51);
        if (!TOUCHING(actor, TOUCH_BOTTOM) && touching_solid(Radd(actor->box, actor->pos), SOL_SOLID)) {
            actor->box.start.y = Int2Fx(-25);
            FLAG_ON(actor, FLG_PLAYER_DUCK_STUCK);
        }
    }
}

void player_starman(GameActor* actor, GameActor* from) {
    if (actor == NULL || from == NULL)
        return;

    Sint32 points = 0;
    switch (VAL(actor, PLAYER_STARMAN_COMBO)++) {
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
        VAL(actor, PLAYER_STARMAN_COMBO) = 0;
        break;
    }
    }

    GameState* game_state = gamestate();
    if (game_state->flags & GF_STARMAN_RUNNING)
        game_state->clock += 2000;

    create_actor(ACT_EXPLODE, Rcenter(Radd(from->box, from->pos)));
    give_points(from, get_player(actor->player), points);
    kill_enemy(from, actor, TRUE);
}

/* ============
   PLAYER SPAWN
   ============ */

static void load_spawn() {
    if (gamecontext()->num_players > 1)
        load_localized_sprite("game.no_respawns", AKL_NEVER);

    load_actor(ACT_PLAYER);
}

static void load_spawn_special(const GameActor* actor) {
    if (ANY_FLAG(actor, FLG_PLAYER_WARP_OUT))
        load_sound("warp", AKL_NEVER);
}

static void create_spawn(GameActor* actor) {
    actor->depth = Int2Fx(23);

    VAL(actor, PLAYER_WARP_OUT_ANGLE) = 1;
    if (gamecontext()->num_players <= 1)
        FLAG_OFF(actor, FLG_VISIBLE);

    GameState* game_state = gamestate();
    GameActor* spawn = get_actor(game_state->spawn);
    if (spawn != NULL)
        FLAG_ON(spawn, FLG_DESTROY);
    game_state->spawn = actor->id;
}

static void cleanup_spawn(GameActor* actor) {
    GameState* game_state = gamestate();
    if (game_state->spawn == actor->id)
        game_state->spawn = NULL_ACTOR;
}

static void draw_spawn(const GameActor* actor) {
    const GameActor* hazard = get_actor(gamestate()->hazard);
    if (hazard == NULL || hazard->type != ACT_RISING_LAVA)
        return;

    batch_reset();
    const FVec2 pos = get_interp(actor);
    batch_pos(B_F3_XY(Fx2Int(pos.x), Fx2Int(pos.y)));
    batch_sprite(LFMT("game.no_respawns"));
}

const ActorTable TAB_PLAYER_SPAWN = {
    .load = load_spawn,
    .load_special = load_spawn_special,
    .create = create_spawn,
    .cleanup = cleanup_spawn,
    .draw = draw_spawn,
};

/* ======
   PLAYER
   ====== */

static void load() {
    const GameContext* game_context = gamecontext();
    for (PlayerID i = 0; i < game_context->num_players; i++) {
        for (PlayerPowerup j = 0; j < (PlayerPowerup)POW_SIZE; j++)
            for (PlayerFrame k = 0; k < (PlayerFrame)PF_SIZE; k++)
                load_sprite(get_character_sprite(game_context->players[i].character, j, k), AKL_NEVER);
    }

    load_sprite_num("ui/coins/%u", 3, AKL_NEVER);
    load_sprite_num("effects/shield/%u", 4, AKL_NEVER);
    load_sprite_num("effects/shield/super/%u", 4, AKL_NEVER);

    const GameState* game_state = gamestate();
    if (game_state->flags & GF_STARMAN_RUNNING) {
        load_sprite("ui/starman/gauge", AKL_NEVER);
        if (game_context->num_players > 1)
            load_localized_sprite("hud.starman.score", AKL_NEVER);
    }

    load_font("hud", AKL_NEVER);
    load_sound("jump", AKL_NEVER);
    load_sound("fire", AKL_NEVER);
    load_sound("swim", AKL_NEVER);
    load_sound("warp", AKL_NEVER);
    load_sound("kick", AKL_NEVER);
    load_sound("bump", AKL_NEVER);
    load_sound("stomp", AKL_NEVER);

    if (game_state->clock >= 0) {
        load_sound("hurry", AKL_NEVER);
        load_sound("tick", AKL_NEVER);
    }

    if (game_context->num_players > 1) {
        load_sound("lose", AKL_NEVER);
        load_sound("dead", AKL_NEVER);
        load_sound("respawn", AKL_NEVER);
    }

    load_track(
        (game_state->flags & (GF_LOST_MAP | GF_STARMAN_RUNNING)) ? "smw/bonus_clear" : "smw/castle_clear", AKL_NEVER);
    load_actor(ACT_PLAYER_DEAD);
    load_actor(ACT_FIREBALL_PROJECTILE);
    load_actor(ACT_BEETROOT_PROJECTILE);
    load_actor(ACT_HAMMER_PROJECTILE);
    load_actor(ACT_POINTS);
}

static void create(GameActor* actor) {
    actor->box.start.x = Int2Fx(-9);
    actor->box.start.y = Int2Fx(-25);
    actor->box.end.x = Int2Fx(10);
    actor->box.end.y = Fx1;

    TOUCH_ON(actor, TOUCH_BOTTOM);
    VAL(actor, PLAYER_WARP) = NULL_ACTOR;
}

static void cleanup(GameActor* actor) {
    GamePlayer* player = get_player(actor->player);
    if (player != NULL && player->actor == actor->id)
        player->actor = NULL_ACTOR;
}

// @NOLINTBEGIN(misc-no-recursion)
static void update_animation(GameActor* actor) {
    if (VAL(actor, PLAYER_ANIMATION) == PF_GROW) {
        VAL(actor, PLAYER_FRAME) += 59638;

        const GamePlayer* player = get_player(actor->player);
        if (((player == NULL || player->powerup == POW_NONE || player->powerup == POW_SUPER_MUSHROOM)
                && VAL(actor, PLAYER_FRAME) >= Int2Fx(30))
            || (player != NULL && player->powerup != POW_NONE && player->powerup != POW_SUPER_MUSHROOM
                && VAL(actor, PLAYER_FRAME) >= Int2Fx(40)))
        {
            VAL(actor, PLAYER_ANIMATION) = PF_IDLE;
            VAL(actor, PLAYER_FRAME) = Fx0;
            update_animation(actor);
        }

        return;
    }

    if (!TOUCHING(actor, TOUCH_BOTTOM)) {
        const GameActor* water = get_actor(gamestate()->water);
        if (water != NULL && actor->pos.y > water->pos.y && get_actor(VAL(actor, PLAYER_WARP)) == NULL
            && !ANY_FLAG(actor, FLG_PLAYER_WARP_OUT))
        {
            if (VAL(actor, PLAYER_ANIMATION) != PF_SWIM) {
                VAL(actor, PLAYER_ANIMATION) = PF_SWIM;
                VAL(actor, PLAYER_FRAME) = Fx0;
            }
            VAL(actor, PLAYER_FRAME) += Fclamp(Fdiv(Fabs(actor->vel.x), 819200), 9175, 13763);
        } else {
            VAL(actor, PLAYER_ANIMATION) = (actor->vel.y < Fx0) ? PF_JUMP : PF_FALL;
            VAL(actor, PLAYER_FRAME) = Fx0;
        }

        return;
    }

    if (VAL(actor, PLAYER_ANIMATION) == PF_FIRE) {
        const GamePlayer* player = get_player(actor->player);
        if (player == NULL) {
            VAL(actor, PLAYER_ANIMATION) = PF_IDLE;
            VAL(actor, PLAYER_FRAME) = Fx0;
            update_animation(actor);

            return;
        }

        VAL(actor, PLAYER_FRAME) += (player->powerup == POW_FIRE_FLOWER) ? Fx1 : FxHalf;
        if (VAL(actor, PLAYER_FRAME) >= Int2Fx(2)) {
            VAL(actor, PLAYER_ANIMATION) = PF_IDLE;
            VAL(actor, PLAYER_FRAME) = Fx0;
            update_animation(actor);
        }

        return;
    }

    if (ANY_FLAG(actor, FLG_PLAYER_DUCK)) {
        VAL(actor, PLAYER_ANIMATION) = PF_DUCK;
        VAL(actor, PLAYER_FRAME) = Fx0;

        return;
    }

    if (Fabs(actor->vel.x) >= 8192) {
        VAL(actor, PLAYER_ANIMATION) = PF_WALK;
        VAL(actor, PLAYER_FRAME) += Fclamp(Fdiv(Fabs(actor->vel.x), 819200), 7864, 31457);

        return;
    } else {
        const GameActor* warp = get_actor(VAL(actor, PLAYER_WARP));
        if ((warp != NULL && (VAL(warp, WARP_ANGLE) == 0 || VAL(warp, WARP_ANGLE) == 2))
            || (ANY_FLAG(actor, FLG_PLAYER_WARP_OUT)
                && (VAL(actor, PLAYER_WARP_OUT_ANGLE) == 0 || VAL(actor, PLAYER_WARP_OUT_ANGLE) == 2)))
        {
            VAL(actor, PLAYER_ANIMATION) = PF_WALK;
            VAL(actor, PLAYER_FRAME) += 7864;

            return;
        }
    }

    VAL(actor, PLAYER_ANIMATION) = PF_IDLE;
    VAL(actor, PLAYER_FRAME) = Fx0;
}
// @NOLINTEND(misc-no-recursion)

static void pre_tick(GameActor* actor) {
    if (VAL(actor, PLAYER_FLASH) > 0 && !ANY_FLAG(actor, FLG_PLAYER_RESPAWNING))
        --VAL(actor, PLAYER_FLASH);

    update_animation(actor);

    const GamePlayer* player = get_player(actor->player);
    if (player != NULL && player->powerup == POW_GREEN_LUI && !TOUCHING(actor, TOUCH_BOTTOM)
        && (gamestate()->time % 3) == 0 && get_actor(VAL(actor, PLAYER_WARP)) == NULL
        && !ANY_FLAG(actor, FLG_PLAYER_WARP_OUT))
    {
        GameActor* effect = create_actor(ACT_PLAYER_EFFECT, actor->pos);
        if (effect != NULL) {
            effect->player = player->id;
            VAL(effect, PLAYER_EFFECT_CHARACTER) = gamecontext()->players[player->id].character;
            VAL(effect, PLAYER_EFFECT_POWERUP) = player->powerup;
            VAL(effect, PLAYER_EFFECT_FRAME) = get_player_frame(actor);
            FLAG_ON(effect, actor->flags & FLG_X_FLIP);
            align_interp(effect, actor);
        }
    }
}

static void tick(GameActor* actor) {
    GamePlayer* player = get_player(actor->player);
    if (player == NULL) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    const GameCharacter* character = get_character(gamecontext()->players[player->id].character);
    if (character == NULL) {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }

    // DECLARE HERE TO BE USED AFTER `skip_physics`
    const GameState* game_state = gamestate();
    const GameActor *warp = get_actor(VAL(actor, PLAYER_WARP)), *autoscroll = get_actor(game_state->autoscroll),
                    *water = get_actor(game_state->water), *hazard = get_actor(gamestate()->hazard);
    const Bool was_warping = warp != NULL || ANY_FLAG(actor, FLG_PLAYER_WARP_OUT);

    if (ANY_FLAG(actor, FLG_PLAYER_RESPAWNING)) {
        FVec2 npos = Vadd(actor->pos, (FVec2){Fx0, Fx1});
        if (autoscroll != NULL)
            npos = Vadd(npos, Vsub(autoscroll->pos, autoscroll->last_pos));

        move_actor(actor, npos);
        actor->box.start.y
            = (player->powerup == POW_NONE || ANY_FLAG(actor, FLG_PLAYER_DUCK)) ? Int2Fx(-25) : Int2Fx(-51);

        if (touching_solid(Radd(actor->box, actor->pos), SOL_SOLID))
            goto skip_physics;
        else
            FLAG_OFF(actor, FLG_PLAYER_RESPAWNING);
    }

    if (was_warping) {
        Bool still_warping = TRUE;

        actor->depth = Int2Fx(22);
        actor->vel.x = actor->vel.y = Fx0;
        actor->touch = TOUCH_BOTTOM;
        FLAG_OFF(actor, FLG_PLAYER_DUCK);

        if (ANY_FLAG(actor, FLG_PLAYER_WARP_OUT)) {
            switch (VAL(actor, PLAYER_WARP_OUT_ANGLE)) {
            default: {
                move_actor(actor, Vadd(actor->pos, (FVec2){Fx1, Fx0}));
                FLAG_OFF(actor, FLG_X_FLIP);
                break;
            }

            case 1: {
                move_actor(actor, Vadd(actor->pos, (FVec2){Fx0, -Fx1}));
                FLAG_ON(actor, FLG_PLAYER_DUCK);
                break;
            }

            case 2: {
                move_actor(actor, Vadd(actor->pos, (FVec2){-Fx1, Fx0}));
                FLAG_ON(actor, FLG_X_FLIP);
                break;
            }

            case 3: {
                move_actor(actor, Vadd(actor->pos, (FVec2){Fx0, Fx1}));
                TOUCH_OFF(actor, TOUCH_SIDES);
                break;
            }
            }

            if (!touching_solid(Radd(actor->box, actor->pos), SOL_SOLID)) {
                actor->depth = Fx0;
                FLAG_OFF(actor, FLG_PLAYER_WARP_OUT);
                still_warping = FALSE;
            }
        } else if (warp != NULL) {
            if (VAL(actor, PLAYER_WARP_STATE) <= 60) {
                switch (VAL(warp, WARP_ANGLE)) {
                default:
                    FLAG_OFF(actor, FLG_X_FLIP);
                    break;
                case 1:
                    TOUCH_OFF(actor, TOUCH_SIDES);
                    break;
                case 2:
                    FLAG_ON(actor, FLG_X_FLIP);
                    break;
                case 3:
                    FLAG_ON(actor, FLG_PLAYER_DUCK);
                    break;
                }

                if (VAL(actor, PLAYER_WARP_STATE) < 60) {
                    switch (VAL(warp, WARP_ANGLE)) {
                    default:
                        move_actor(actor, Vadd(actor->pos, (FVec2){Fx1, Fx0}));
                        break;
                    case 1:
                        move_actor(actor, Vadd(actor->pos, (FVec2){Fx0, -Fx1}));
                        break;
                    case 2:
                        move_actor(actor, Vadd(actor->pos, (FVec2){-Fx1, Fx0}));
                        break;
                    case 3:
                        move_actor(actor, Vadd(actor->pos, (FVec2){Fx0, Fx1}));
                        break;
                    }

                    ++VAL(actor, PLAYER_WARP_STATE);
                }
            }

            if (!ANY_FLAG(warp, FLG_WARP_WORLD | FLG_WARP_LEVEL) && VAL(actor, PLAYER_WARP_STATE) == 60) {
                if (ANY_FLAG(warp, FLG_WARP_GOAL)) {
                    win_player(player);
                    ++VAL(actor, PLAYER_WARP_STATE);
                } else {
                    switch (VAL(warp, WARP_OUT_ANGLE)) {
                    default:
                        move_actor(actor, (FVec2){VAL(warp, WARP_X) - Int2Fx(30), VAL(warp, WARP_Y)});
                        break;
                    case 1:
                        move_actor(actor, (FVec2){VAL(warp, WARP_X), VAL(warp, WARP_Y) + Int2Fx(49)});
                        break;
                    case 2:
                        move_actor(actor, (FVec2){VAL(warp, WARP_X) + Int2Fx(30), VAL(warp, WARP_Y)});
                        break;
                    case 3:
                        move_actor(actor, (FVec2){VAL(warp, WARP_X), VAL(warp, WARP_Y) - Int2Fx(49)});
                        break;
                    }
                    actor->last_pos = actor->pos;

                    if (VAL(warp, WARP_BOUNDS_X1) != VAL(warp, WARP_BOUNDS_X2)
                        && VAL(warp, WARP_BOUNDS_Y1) != VAL(warp, WARP_BOUNDS_Y2))
                    {
                        player->bounds.start.x = VAL(warp, WARP_BOUNDS_X1);
                        player->bounds.start.y = VAL(warp, WARP_BOUNDS_Y1);
                        player->bounds.end.x = VAL(warp, WARP_BOUNDS_X2);
                        player->bounds.end.y = VAL(warp, WARP_BOUNDS_Y2);
                    }

                    VAL(actor, PLAYER_WARP) = NULL_ACTOR;
                    VAL(actor, PLAYER_WARP_OUT_ANGLE) = VAL(warp, WARP_OUT_ANGLE);
                    FLAG_ON(actor, FLG_PLAYER_WARP_OUT);
                    set_player_track(player, VAL(warp, WARP_TRACK));

                    skip_interp(actor);
                    play_state_sound("warp", PLAY_POS, A_ACTOR(actor));
                }
            }
        }

        actor->box.start.y
            = (player->powerup == POW_NONE || ANY_FLAG(actor, FLG_PLAYER_DUCK)) ? Int2Fx(-25) : Int2Fx(-51);

        if (still_warping)
            goto skip_physics;
    }

    if (get_sequence()->type == GS_WIN) {
        actor->vel.x = 155648;
        FLAG_OFF(actor, FLG_X_FLIP | FLG_PLAYER_JUMP | FLG_PLAYER_DUCK);
    }

    // EVENTS FROM "Level 1 - 1"

    // 179, 180, 181, 182
    if (!ANY_FLAG(actor, FLG_PLAYER_DUCK)) {
        if (actor->vel.x == Fx0 && !TOUCHING(actor, TOUCH_LEFT | TOUCH_RIGHT)) {
            if (ANY_INPUT(player, GI_RIGHT))
                FLAG_OFF(actor, FLG_X_FLIP);
            else if (ANY_INPUT(player, GI_LEFT))
                FLAG_ON(actor, FLG_X_FLIP);
        }

        // 181, 182, 183 (modified), 184 (modified)
        if (!ANY_INPUT(player, GI_RUN)) {
            if (ANY_INPUT(player, GI_RIGHT) && !TOUCHING(actor, TOUCH_RIGHT) && actor->vel.x >= Fx0
                && actor->vel.x < 278528)
            {
                actor->vel.x += 8192;
            }
            if (ANY_INPUT(player, GI_LEFT) && !TOUCHING(actor, TOUCH_LEFT) && actor->vel.x <= Fx0
                && actor->vel.x > -278528)
            {
                actor->vel.x -= 8192;
            }
        } else {
            if (ANY_INPUT(player, GI_RIGHT) && !TOUCHING(actor, TOUCH_RIGHT) && actor->vel.x >= Fx0
                && actor->vel.x < Int2Fx(7))
            {
                actor->vel.x = Fmin(actor->vel.x + 8192, Int2Fx(7));
            }
            if (ANY_INPUT(player, GI_LEFT) && !TOUCHING(actor, TOUCH_LEFT) && actor->vel.x <= Fx0
                && actor->vel.x > Int2Fx(-7))
            {
                actor->vel.x = Fmax(actor->vel.x - 8192, Int2Fx(-7));
            }
        }
    }

    // 185, 186
    if (!ANY_INPUT(player, GI_RIGHT) && actor->vel.x > Fx0)
        actor->vel.x = Fmax(actor->vel.x - 8192, Fx0);
    if (!ANY_INPUT(player, GI_LEFT) && actor->vel.x < Fx0)
        actor->vel.x = Fmin(actor->vel.x + 8192, Fx0);

    // 187, 188, 191, 192
    if (!ANY_FLAG(actor, FLG_PLAYER_DUCK)) {
        if (ANY_INPUT(player, GI_RIGHT) && !TOUCHING(actor, TOUCH_RIGHT) && actor->vel.x < Fx0)
            actor->vel.x = Fmin(actor->vel.x + Fmul(24576, character->steer), Fx0);
        if (ANY_INPUT(player, GI_LEFT) && !TOUCHING(actor, TOUCH_LEFT) && actor->vel.x > Fx0)
            actor->vel.x = Fmax(actor->vel.x - Fmul(24576, character->steer), Fx0);

        if (ANY_INPUT(player, GI_RIGHT) && !TOUCHING(actor, TOUCH_RIGHT) && actor->vel.x < Fx1 && actor->vel.x >= Fx0)
            actor->vel.x += Fx1;
        if (ANY_INPUT(player, GI_LEFT) && !TOUCHING(actor, TOUCH_LEFT) && actor->vel.x > -Fx1 && actor->vel.x <= Fx0)
            actor->vel.x -= Fx1;
    }

    // 193, 194
    if (!ANY_INPUT(player, GI_RUN)) {
        if (actor->vel.x < -278528)
            actor->vel.x += 8192;
        if (actor->vel.x > 278528)
            actor->vel.x -= 8192;
    }

    // 214 (modified), 215 (modified)
    if (ANY_FLAG(actor, FLG_PLAYER_DUCK)) {
        if (!ANY_FLAG(actor, FLG_X_FLIP) && actor->vel.x > Fx0)
            actor->vel.x = Fmax(actor->vel.x - 8192, Fx0);
        if (ANY_FLAG(actor, FLG_X_FLIP) && actor->vel.x < Fx0)
            actor->vel.x = Fmin(actor->vel.x + 8192, Fx0);
    }

    // 189, 190
    if (ANY_INPUT(player, GI_RIGHT) && actor->vel.x > Fx0)
        FLAG_OFF(actor, FLG_X_FLIP);
    if (ANY_INPUT(player, GI_LEFT) && actor->vel.x < Fx0)
        FLAG_ON(actor, FLG_X_FLIP);

    // 209, 210, 211, 212, 213 (modified)
    if (ANY_INPUT(player, GI_DOWN) && !ANY_INPUT(player, GI_LEFT | GI_RIGHT) && TOUCHING(actor, TOUCH_BOTTOM)
        && player->powerup != POW_NONE)
    {
        FLAG_ON(actor, FLG_PLAYER_DUCK);
    }
    if (ANY_FLAG(actor, FLG_PLAYER_DUCK)
        && (!TOUCHING(actor, TOUCH_BOTTOM) || !ANY_INPUT(player, GI_DOWN) || player->powerup == POW_NONE))
    {
        FLAG_OFF(actor, FLG_PLAYER_DUCK);
        if (player->powerup != POW_NONE && !TOUCHING(actor, TOUCH_BOTTOM)) {
            actor->box.start.y = Int2Fx(-51);
            if (touching_solid(Radd(actor->box, actor->pos), SOL_SOLID)) {
                actor->box.start.y = Int2Fx(-25);
                FLAG_ON(actor, FLG_PLAYER_DUCK_STUCK);
            }
        }
    }

    // 242, 243
    // Moved here to replicate jump buffer while sinking underwater, like in Clickteam.
    if (!ANY_INPUT(player, GI_JUMP) && (water == NULL || actor->pos.y < water->pos.y) && !ANY_INPUT(player, GI_DOWN)
        && TOUCHING(actor, TOUCH_BOTTOM) && ANY_FLAG(actor, FLG_PLAYER_JUMP))
    {
        FLAG_OFF(actor, FLG_PLAYER_JUMP);
    }
    if (ANY_PRESSED(player, GI_JUMP) && !TOUCHING(actor, TOUCH_BOTTOM) && actor->vel.y > Fx0)
        FLAG_ON(actor, FLG_PLAYER_JUMP);

    // 221 (modified), 222 (modified)
    if (ANY_PRESSED(player, GI_JUMP) && water != NULL && actor->pos.y >= water->pos.y && !TOUCHING(actor, TOUCH_TOP)
        && !ANY_INPUT(player, GI_DOWN) && !ANY_FLAG(water, FLG_WATER_UNSWIMMABLE))
    {
        actor->vel.y = Fmul(((actor->pos.y + actor->box.end.y) <= water->pos.y
                                || (actor->pos.y + actor->box.start.y) >= (water->pos.y + Int2Fx(16)))
                                ? Int2Fx(-3)
                                : Int2Fx(-9),
            character->jump);
        if (VAL(actor, PLAYER_ANIMATION) == PF_SWIM)
            VAL(actor, PLAYER_FRAME) = Fx0;
        FLAG_OFF(actor, FLG_PLAYER_DUCK);

        play_state_sound("swim", PLAY_POS, A_ACTOR(actor));
    }

    // 223, 224, 474 (modified)
    if (water == NULL || (actor->pos.y + actor->box.end.y) <= water->pos.y
        || (actor->pos.y + actor->box.start.y) >= (water->pos.y + Int2Fx(16)))
    {
        FLAG_OFF(actor, FLG_PLAYER_TOUCHED_WATER);
    } else if ((actor->pos.y + actor->box.end.y) > water->pos.y
               && (actor->pos.y + actor->box.start.y) < (water->pos.y + Int2Fx(16)))
    {
        if (!ANY_FLAG(actor, FLG_PLAYER_TOUCHED_WATER)) {
            if (actor->vel.x > 24576)
                actor->vel.x = Fmax(actor->vel.x - FxHalf, Fx0);
            else if (actor->vel.x < -24576)
                actor->vel.x = Fmin(actor->vel.x + FxHalf, Fx0);

            if (actor->pos.y < (water->pos.y + Int2Fx(11)))
                create_actor(ACT_WATER_SPLASH, actor->pos);
        }

        FLAG_ON(actor, FLG_PLAYER_TOUCHED_WATER);
    }

    // 225 (modified), 229
    if (water != NULL && actor->pos.y >= water->pos.y)
        actor->vel.y += 6554;
    else
        actor->vel.y += Fx1;

    // 230
    if (actor->vel.y > Int2Fx(10))
        actor->vel.y = Int2Fx(10);

    // 240, 241
    if ((water == NULL || actor->pos.y < water->pos.y) && !ANY_INPUT(player, GI_DOWN) && TOUCHING(actor, TOUCH_BOTTOM)
        && ((ANY_PRESSED(player, GI_JUMP) && !ANY_FLAG(actor, FLG_PLAYER_JUMP))
            || (ANY_INPUT(player, GI_JUMP) && ANY_FLAG(actor, FLG_PLAYER_JUMP)))
        && !ANY_FLAG(actor, FLG_PLAYER_ASCEND))
    {
        actor->vel.y = Fmul(Int2Fx(-13), character->jump);
        FLAG_OFF(actor, FLG_PLAYER_JUMP | FLG_PLAYER_DUCK);

        play_state_sound("jump", PLAY_POS, A_ACTOR(actor));
    }

    // 249, 250, 258, 259
    if (ANY_PRESSED(player, GI_FIRE) && !ANY_FLAG(actor, FLG_PLAYER_DUCK | FLG_PLAYER_WEAPON)) {
        Bool do_fire = FALSE;
        switch (player->powerup) {
        default:
            break;

        case POW_FIRE_FLOWER: {
            ActorID num_fireballs = 0;

            const GameActor* ofireball = NULL;
            FOR_EACH_ACTOR (ofireball) {
                if (ofireball->type == ACT_FIREBALL_PROJECTILE && ofireball->player == actor->player) {
                    if (++num_fireballs >= MAX_PROJECTILES)
                        break;
                }
            }

            if (num_fireballs >= MAX_PROJECTILES)
                break;

            GameActor* fireball = create_actor(ACT_FIREBALL_PROJECTILE,
                Vadd(actor->pos, (FVec2){ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-5) : Int2Fx(5), Int2Fx(-28)}));
            if (fireball != NULL) {
                fireball->player = actor->player;
                fireball->vel.x = ANY_FLAG(actor, FLG_X_FLIP) ? -507904 : 507904;
            }

            do_fire = TRUE;
            break;
        }

        case POW_BEETROOT: {
            ActorID num_beetroots = 0, num_sinking = 0;

            const GameActor* obeetroot = NULL;
            FOR_EACH_ACTOR (obeetroot) {
                if (obeetroot->type == ACT_BEETROOT_PROJECTILE && obeetroot->player == actor->player) {
                    if (ANY_FLAG(obeetroot, FLG_PROJECTILE_SINK)) {
                        if (++num_sinking >= MAX_SINKING_PROJECTILES)
                            break;
                    } else if (++num_beetroots >= MAX_PROJECTILES) {
                        break;
                    }
                }
            }

            if (num_beetroots >= MAX_PROJECTILES || num_sinking >= MAX_SINKING_PROJECTILES)
                break;

            GameActor* beetroot = create_actor(ACT_BEETROOT_PROJECTILE,
                Vadd(actor->pos, (FVec2){ANY_FLAG(actor, FLG_X_FLIP) ? -Fx1 : Fx1, Int2Fx(-39)}));
            if (beetroot != NULL) {
                beetroot->player = actor->player;
                beetroot->vel.x = ANY_FLAG(actor, FLG_X_FLIP) ? -155648 : 155648;
                beetroot->vel.y = Int2Fx(-5);
            }

            do_fire = TRUE;
            break;
        }

        case POW_HAMMER_SUIT: {
            ActorID num_hammers = 0;

            const GameActor* ohammer = NULL;
            FOR_EACH_ACTOR (ohammer) {
                if (ohammer->type == ACT_HAMMER_PROJECTILE && ohammer->player == actor->player) {
                    if (++num_hammers >= MAX_PROJECTILES)
                        break;
                }
            }

            if (num_hammers >= MAX_PROJECTILES)
                break;

            GameActor* hammer = create_actor(ACT_HAMMER_PROJECTILE,
                Vadd(actor->pos, (FVec2){ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-5) : Int2Fx(5), Int2Fx(-28)}));
            if (hammer != NULL) {
                hammer->player = actor->player;
                hammer->vel.x = (ANY_FLAG(actor, FLG_X_FLIP) ? -122880 : 122880) + actor->vel.x;
                hammer->vel.y = Int2Fx(-9);
                FLAG_ON(hammer, actor->flags & FLG_X_FLIP);
            }

            do_fire = TRUE;
            break;
        }
        }

        if (do_fire) {
            if (TOUCHING(actor, TOUCH_BOTTOM)) {
                VAL(actor, PLAYER_ANIMATION) = PF_FIRE;
                VAL(actor, PLAYER_FRAME) = Fx0;
            }
            play_state_sound("fire", PLAY_POS, A_ACTOR(actor));
        }
    }

    // 467, 468, 469: TODO

    // 471, 472, 473, 561, 562
    if (water != NULL && actor->pos.y > water->pos.y) {
        if (actor->vel.y > Int2Fx(3))
            actor->vel.y -= Fx1;

        if (actor->vel.x > 245760)
            actor->vel.x -= 24576;
        if (actor->vel.x < -245760)
            actor->vel.x += 24576;
    }

    actor->box.start.y = (player->powerup == POW_NONE || ANY_FLAG(actor, FLG_PLAYER_DUCK | FLG_PLAYER_DUCK_STUCK))
                             ? Int2Fx(-25)
                             : Int2Fx(-51);

    if (VAL(actor, PLAYER_SLIP) != 0
        && (autoscroll == NULL
            || ((actor->pos.x + actor->box.start.x) >= autoscroll->pos.x
                && (actor->pos.x + actor->box.end.x) <= (autoscroll->pos.x + F_SCREEN_WIDTH))))
    {
        if (VAL(actor, PLAYER_SLIP) > 0)
            --VAL(actor, PLAYER_SLIP);
        else
            ++VAL(actor, PLAYER_SLIP);

        FVec2 spos = actor->pos;
        spos.x += Int2Fx(VAL(actor, PLAYER_SLIP));
        if (!touching_solid(Radd(actor->box, spos), SOL_SOLID))
            move_actor(actor, spos);
    }

    VAL_TICK(actor, PLAYER_SPRING);
    if (ANY_PRESSED(player, GI_JUMP))
        VAL(actor, PLAYER_SPRING) = 7;

    if (ANY_FLAG(actor, FLG_PLAYER_ASCEND)) {
        TOUCH_OFF(actor, TOUCH_SIDES);
        actor->vel.x = Fx0;

        if (autoscroll != NULL && ANY_FLAG(autoscroll, FLG_SCROLL_TANKS)
            && ((actor->pos.y + actor->box.end.y) >= (get_player_view(player).y + F_SCREEN_HEIGHT - 4194305)
                || !TOUCHING(actor, TOUCH_BOTTOM)))
        {
            move_actor(actor, Vadd(actor->pos, Vsub(autoscroll->pos, autoscroll->last_pos)));
        }

        if (hazard != NULL && hazard->type == ACT_WAVING_LEVEL && !TOUCHING(actor, TOUCH_BOTTOM))
            move_actor(actor, Vadd(actor->pos, Vsub(hazard->pos, hazard->last_pos)));

        move_actor(actor, Vadd(actor->pos, actor->vel));

        if (actor->vel.y > Fx0 && !touching_solid(Radd(actor->box, actor->pos), SOL_SOLID))
            FLAG_OFF(actor, FLG_PLAYER_ASCEND);
    } else {
        SolidFlags displace = 0;
        if (autoscroll != NULL && ANY_FLAG(autoscroll, FLG_SCROLL_TANKS)
            && ((actor->pos.y + actor->box.end.y) >= (get_player_view(player).y + F_SCREEN_HEIGHT - 4194305)
                || !TOUCHING(actor, TOUCH_BOTTOM)))
        {
            const FVec2 ovel = actor->vel;
            actor->vel = Vsub(autoscroll->pos, autoscroll->last_pos);
            displace |= displace_actor(actor, Fx0, FALSE);
            actor->vel = ovel;
        }

        if (hazard != NULL && hazard->type == ACT_WAVING_LEVEL && !TOUCHING(actor, TOUCH_BOTTOM)) {
            const FVec2 ovel = actor->vel;
            actor->vel = Vsub(hazard->pos, hazard->last_pos);
            displace |= displace_actor(actor, Fx0, FALSE);
            actor->vel = ovel;
        }

        displace |= displace_actor(actor, Int2Fx(10), TRUE);
        if (displace & SOL_HURT)
            hit_player(actor);
    }

    if (ANY_FLAG(actor, FLG_PLAYER_DUCK_STUCK)) {
        if (player->powerup == POW_NONE) {
            FLAG_OFF(actor, FLG_PLAYER_DUCK_STUCK);
        } else {
            actor->box.start.y = Int2Fx(-51);
            if (touching_solid(Radd(actor->box, actor->pos), SOL_SOLID))
                actor->box.start.y = Int2Fx(-25);
            else
                FLAG_OFF(actor, FLG_PLAYER_DUCK_STUCK);
        }
    }

    const GameSequence* sequence = get_sequence();
    if ((autoscroll != NULL && sequence->type != GS_WIN && sequence->type != GS_RESCUE) || sequence->type == GS_AMBUSH)
    {
        Fixed sx = (autoscroll == NULL) ? player->bounds.start.x : autoscroll->pos.x;
        if ((actor->pos.x + actor->box.start.x) < sx) {
            if (actor->vel.x <= Fx0) {
                actor->vel.x = Fx0;
                TOUCH_ON(actor, TOUCH_LEFT);
            }

            move_actor(actor, (FVec2){sx - actor->box.start.x, actor->pos.y});
            if (touching_solid(Radd(actor->box, actor->pos), SOL_SOLID)) {
                kill_player(actor);
                return;
            }
        }

        sx = (autoscroll == NULL) ? player->bounds.end.x : (autoscroll->pos.x + F_SCREEN_WIDTH);
        if ((actor->pos.x + actor->box.end.x) > sx) {
            if (actor->vel.x >= Fx0) {
                actor->vel.x = Fx0;
                TOUCH_ON(actor, TOUCH_RIGHT);
            }

            move_actor(actor, (FVec2){sx - actor->box.end.x, actor->pos.y});
            if (touching_solid(Radd(actor->box, actor->pos), SOL_SOLID)) {
                kill_player(actor);
                return;
            }
        }
    }

    collide_actor(actor);
    FLAG_OFF(actor, FLG_PLAYER_STOMP);

    // 218 (modified), 219 (modified), 220 (modified)
    // Moved below events 240, 241 to improve jump height and to prevent jump buffs against a wall.
    if ((ANY_INPUT(player, GI_JUMP) && actor->vel.y < Fx0 && (water == NULL || actor->pos.y < water->pos.y)
            && !ANY_INPUT(player, GI_DOWN))
        || ANY_FLAG(actor, FLG_PLAYER_ASCEND))
    {
        actor->vel.y
            -= (!ANY_FLAG(actor, FLG_PLAYER_ASCEND) && player->powerup != POW_GREEN_LUI && Fabs(actor->vel.x) < 40960)
                   ? 26214
                   : FxHalf;
    }

skip_physics:
    const Bool is_warping
        = was_warping && (get_actor(VAL(actor, PLAYER_WARP)) != NULL || ANY_FLAG(actor, FLG_PLAYER_WARP_OUT));
    if (is_warping) {
        collide_actor(actor);
        FLAG_OFF(actor, FLG_PLAYER_STOMP);
    }

    // 563 (modified)
    if (water != NULL && actor->pos.y > water->pos.y && (game_state->time % 5) == 0 && rng(10) == 5) {
        create_actor(ACT_BUBBLE, Vadd(actor->pos, (player->powerup == POW_NONE) ? (FVec2){Fx0, Int2Fx(-18)}
                                                                                : (FVec2){Int2Fx(2), Int2Fx(-39)}));
    }

    player->pos = actor->pos;

    if ((hazard == NULL || hazard->type != ACT_WAVING_LEVEL || !is_warping)
        && actor->pos.y > (get_player_view(player).y + F_SCREEN_HEIGHT + Int2Fx(64)))
    {
        kill_player(actor);
    }
}

static void post_tick(GameActor* actor) {
    GamePlayer* player = get_player(actor->player);

    if (VAL(actor, PLAYER_STARMAN) > 0) {
        --VAL(actor, PLAYER_STARMAN);
        if (VAL(actor, PLAYER_STARMAN) == 99) {
            if (can_affect_track() && !(gamestate()->flags & GF_STARMAN_RUNNING))
                fade_state_track(actor->player, 0.f, 100.f);
        } else if (VAL(actor, PLAYER_STARMAN) <= 0) {
            VAL(actor, PLAYER_STARMAN_COMBO) = 0;
            update_player_track(player);
        }
    }

    if (player == NULL || !gamecontext()->players[player->id].xscroll)
        return;

    // EVENTS FROM "Level 1 - 1"
    // Modified to not jitter while slow walking (holding left+right).

    if (!ALL_INPUT(player, GI_LEFT | GI_RIGHT)) {
        // 532, 533
        if (ANY_INPUT(player, GI_RIGHT) && actor->vel.x > Fx0 && !TOUCHING(actor, TOUCH_RIGHT)
            && player->xscroll < Int2Fx(200))
        {
            player->xscroll = Fmin(player->xscroll + Fx1, Int2Fx(200));
        }
        if (ANY_INPUT(player, GI_LEFT) && actor->vel.x < Fx0 && !TOUCHING(actor, TOUCH_LEFT)
            && player->xscroll > Int2Fx(-200))
        {
            player->xscroll = Fmax(player->xscroll - Fx1, Int2Fx(-200));
        }
    }

    // 534 (modified), 535 (modified)
    if (!ANY_INPUT(player, GI_LEFT | GI_RIGHT) || ALL_INPUT(player, GI_LEFT | GI_RIGHT)) {
        if (player->xscroll > Fx0)
            player->xscroll = Fmax(player->xscroll - Int2Fx(2), Fx0);
        if (player->xscroll < Fx0)
            player->xscroll = Fmin(player->xscroll + Int2Fx(2), Fx0);
    }

    if (!ALL_INPUT(player, GI_LEFT | GI_RIGHT)) {
        // 536, 537
        if (ANY_INPUT(player, GI_RIGHT) && player->xscroll < Fx0)
            player->xscroll += Int2Fx(4);
        if (ANY_INPUT(player, GI_LEFT) && player->xscroll > Fx0)
            player->xscroll -= Int2Fx(4);
    }
}

static void draw_name(const GameActor* actor) {
    const GamePlayer* player = get_player(actor->player);
    if (player == NULL || player->id == viewplayer())
        return;

    const char* name = get_player_name(player->id);
    if (name == NULL)
        return;

    batch_offset(B_F3_XY(0.f, Fx2Float(actor->box.end.y - actor->box.start.y) + 16.f));
    batch_color(B_U4_ALPHA(192));
    batch_align(B_ALIGN(FA_CENTER, FA_BOTTOM));
    batch_filter(TRUE);
    batch_string("main", 16.f, name);
    batch_filter(FALSE);
}

static Bool is_opaque(const GamePlayer* player) {
    return (player == NULL)
               ? FALSE
               : (player->id == localplayer() || (get_replay_state() == RPS_PLAYING && player->id == viewplayer()));
}

static void draw(const GameActor* actor) {
    const GamePlayer* player = get_player(actor->player);
    if (player == NULL)
        return;

    Bool antijitter = FALSE;

    const GameState* game_state = gamestate();
    const GameActor* autoscroll = get_actor(game_state->autoscroll);
    if (autoscroll != NULL && ANY_FLAG(autoscroll, FLG_SCROLL_TANKS) && autoscroll->pos.x != autoscroll->last_pos.x
        && ((actor->pos.y + actor->box.end.y) >= (get_player_view(player).y + F_SCREEN_HEIGHT - 4194305)
            || !TOUCHING(actor, TOUCH_BOTTOM)))
    {
        antijitter = TRUE;
    }

    batch_reset();
    batch_color(B_U4_ALPHA(is_opaque(player) ? 255 : 192));
    if ((VAL(actor, PLAYER_FLASH) <= 0 && VAL(actor, PLAYER_STARMAN) <= 0) || (gamestate()->time % 2) > 0) {
        draw_actor(actor,
            get_character_sprite(
                gamecontext()->players[player->id].character, player->powerup, get_player_frame(actor)),
            antijitter);
    }
    if (VAL(actor, PLAYER_STARMAN) > 0) {
        batch_logic(BL_XOR);
        draw_actor(actor,
            fmt((player->powerup == POW_NONE || ANY_FLAG(actor, FLG_PLAYER_DUCK)) ? "effects/shield/%i"
                                                                                  : "effects/shield/super/%i",
                (500 - VAL(actor, PLAYER_STARMAN)) % 4),
            antijitter);
        batch_logic(BL_NORMAL);
    }

    if (gamecontext()->num_players > 1) {
        const GameSequence* sequence = get_sequence();
        if (sequence->type == GS_BOSS_END && sequence->activator == player->id) {
            batch_flip(B_B2_FALSE);
            for (Uint8 i = 0; i < 8; i++) {
                const float dir = ((float)(gamestate()->time) * 0.02f) + ((float)i * (SDL_PI_F * 0.25f));
                batch_offset(B_F3_XY((Sint32)(SDL_cosf(dir) * -45.f),
                    (Sint32)(Fx2Float(Fhalf(actor->box.end.y - actor->box.start.y)) + (SDL_sinf(dir) * 45.f))));
                batch_sprite("effects/spark");
            }
        }
    }

    draw_name(actor);
}

static void draw_hud(const GameActor* actor) {
    if (actor->player == localplayer() || in_blocking_sequence())
        return;

    const GamePlayer* player = get_player(actor->player);
    if (player == NULL)
        return;

    const GamePlayer* view_player = get_player(viewplayer());
    if (view_player == NULL || !Rcollide(player->bounds, view_player->bounds))
        return;

    static const FRect cbox = {
        {Int2Fx(32) - F_HALF_SCREEN_WIDTH, Int2Fx(80) - F_HALF_SCREEN_HEIGHT},
        {F_HALF_SCREEN_WIDTH - Int2Fx(32), F_HALF_SCREEN_HEIGHT - Int2Fx(32)}
    };

    FVec2 apos = get_interp(actor);
    const FVec2 cpos = videostate()->camera.pos;
    if (Rcollide(Radd(actor->box, apos), Radd(cbox, cpos)))
        return;

    batch_reset();
    apos.y += Flerp(actor->box.start.y, actor->box.end.y, FxHalf);
    apos = Vadd(Vclamp(Vsub(apos, cpos), cbox.start, cbox.end), F_HALF_SCREEN);
    batch_pos(B_F3_XY(Fx2Int(apos.x), Fx2Int(apos.y)));
    batch_color((actor->type == ACT_PLAYER_DEAD) ? B_U4(255, 0, 0, 128) : B_U4_ALPHA(128));
    batch_sprite(fmt(get_character_cursor(gamecontext()->players[player->id].character), 0));
}

static void collide(GameActor* actor, GameActor* from) {
    if (get_actor(VAL(actor, PLAYER_WARP)) != NULL || ANY_FLAG(actor, FLG_PLAYER_WARP_OUT))
        return;

    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        if (get_sequence()->type == GS_RESCUE)
            break;

        if (check_stomp(actor, from, Int2Fx(-16) - Fmin(actor->vel.y, Fx0), 0, FALSE)) {
            if (actor->vel.y < Fx0)
                actor->vel.y = Fx0;

            break;
        }

        if (Fabs(from->vel.x) <= Fabs(actor->vel.x)
            || ((from->vel.x <= Fx0 || from->pos.x >= actor->pos.x)
                && (from->vel.x >= Fx0 || from->pos.x <= actor->pos.x)))
        {
            break;
        }

        const Fixed push = Fhalf(from->vel.x);
        actor->vel.x += push;
        from->vel.x = -push;

        if (Fabs(push) > Int2Fx(2))
            play_state_sound("bump", PLAY_POS, A_ACTOR(actor));

        break;
    }

    case ACT_BLOCK_BUMP: {
        if (from->player != actor->player && TOUCHING(actor, TOUCH_BOTTOM))
            actor->vel.y = Fmul(Int2Fx(-8), get_player_jump(get_player(actor->player)));

        break;
    }
    }
}

const ActorTable TAB_PLAYER = {
    .load = load,
    .create = create,
    .cleanup = cleanup,
    .pre_tick = pre_tick,
    .tick = tick,
    .post_tick = post_tick,
    .draw = draw,
    .draw_hud = draw_hud,
    .collide = collide,
};

/* =============
   PLAYER EFFECT
   ============= */

static void create_effect(GameActor* actor) {
    actor->box.start.x = Int2Fx(-9);
    actor->box.start.y = Int2Fx(-25);
    actor->box.end.x = Int2Fx(10);
    actor->box.end.y = Fx1;

    actor->depth = 1;

    VAL(actor, PLAYER_EFFECT_ALPHA) = Fx1;
}

static void tick_effect(GameActor* actor) {
    actor->box.start.y = (VAL(actor, PLAYER_EFFECT_POWERUP) == POW_NONE || VAL(actor, PLAYER_EFFECT_FRAME) == PF_DUCK)
                             ? Int2Fx(-25)
                             : Int2Fx(-51);
    ++actor->depth;

    VAL(actor, PLAYER_EFFECT_ALPHA) -= 2560;
    if (VAL(actor, PLAYER_EFFECT_ALPHA) <= Fx0)
        FLAG_ON(actor, FLG_DESTROY);
}

static void draw_effect(const GameActor* actor) {
    batch_reset();
    batch_color(
        B_U4_ALPHA(Fx2Float(VAL(actor, PLAYER_EFFECT_ALPHA)) * (is_opaque(get_player(actor->player)) ? 255.f : 192.f)));
    draw_actor(actor,
        get_character_sprite(
            VAL(actor, PLAYER_EFFECT_CHARACTER), VAL(actor, PLAYER_EFFECT_POWERUP), VAL(actor, PLAYER_EFFECT_FRAME)),
        FALSE);
}

const ActorTable TAB_PLAYER_EFFECT = {
    .create = create_effect,
    .tick = tick_effect,
    .draw = draw_effect,
};

/* ===========
   DEAD PLAYER
   =========== */

static void load_dead() {
    const GameFlags flags = gamestate()->flags;
    if (flags & GF_STUPIDITY)
        load_sound("vo/baby/jump", AKL_NEVER);

    if (flags & (GF_LOST_MAP | GF_STARMAN_RUNNING))
        load_track("smw/lose2", AKL_NEVER);
    else if (flags & GF_HARDCORE)
        load_track("smw/lose_hardcore", AKL_NEVER);
    else
        load_track("smw/lose", AKL_NEVER);

    load_track("smb/game_over", AKL_NEVER);
}

static void create_dead(GameActor* actor) {
    actor->box.start.x = Int2Fx(-15);
    actor->box.start.y = Int2Fx(-30);
    actor->box.end.x = Int2Fx(16);
    actor->box.end.y = Fx1;

    actor->depth = Int2Fx(-20);
}

static void tick_dead(GameActor* actor) {
    const GameActor* hazard = get_actor(gamestate()->autoscroll);
    if (hazard != NULL && ANY_FLAG(hazard, FLG_SCROLL_TANKS))
        move_actor(actor, Vadd(actor->pos, Vsub(hazard->pos, hazard->last_pos)));

    hazard = get_actor(gamestate()->hazard);
    if (hazard != NULL && hazard->type == ACT_WAVING_LEVEL)
        move_actor(actor, Vadd(actor->pos, Vsub(hazard->pos, hazard->last_pos)));

    switch (++VAL(actor, PLAYER_DEAD)) {
    default:
        break;

    case 25: {
        if (gamestate()->clock != 0)
            actor->vel.y = Int2Fx(-10);

        break;
    }

    case 201: {
        if (in_blocking_sequence() || gamecontext()->num_players <= 1 || all_players_dead())
            break;

        const GameState* game_state = gamestate();
        if (gamestate()->clock == 0)
            break;

        GamePlayer* player = get_player(actor->player);
        if (player != NULL && player->lives >= 0) {
            const GameActor* hazard = get_actor(game_state->hazard);
            if (hazard != NULL && hazard->type == ACT_SPIKE_CEILING
                && (VAL(hazard, HAZARD_STATE) >= 300 || VAL(hazard, HAZARD_STATE2) > 0))
            {
                VAL(actor, PLAYER_DEAD) -= 10;
                FLAG_OFF(actor, FLG_VISIBLE);

                break;
            }

            hazard = get_actor(game_state->autoscroll);
            if (hazard != NULL && !ANY_FLAG(hazard, FLG_SCROLL_BOWSER)
                && touching_solid(
                    (FRect){
                        {hazard->pos.x + F_HALF_SCREEN_WIDTH - Int2Fx(96), hazard->pos.y + Int2Fx(64) },
                        {hazard->pos.x + F_HALF_SCREEN_WIDTH + Int2Fx(96), hazard->pos.y + Int2Fx(160)}
            },
                    SOL_SOLID | SOL_HAZARD))
            {
                VAL(actor, PLAYER_DEAD) -= 10;
                FLAG_OFF(actor, FLG_VISIBLE);

                break;
            }
        }

        respawn_player(player);

        const GameActor* autoscroll = get_actor(game_state->autoscroll);
        if (autoscroll == NULL || ANY_FLAG(autoscroll, FLG_SCROLL_BOWSER))
            break;

        GameActor* pawn = get_actor(player->actor);
        if (pawn == NULL || pawn->type != ACT_PLAYER)
            break;

        GameActor* platform
            = create_actor(ACT_PLATFORM, Vadd(autoscroll->pos, (FVec2){F_HALF_SCREEN_WIDTH - Int2Fx(63), Int2Fx(128)}));
        if (platform == NULL)
            break;

        platform->player = player->id;
        VAL(platform, PLATFORM_TYPE) = PLAT_CLOUD;
        VAL(platform, PLATFORM_MASK) = FxUpper;
        VAL(platform, PLATFORM_FADE) = Fx0;
        init_platform(platform);

        move_actor(pawn, Vadd(autoscroll->pos, (FVec2){F_HALF_SCREEN_WIDTH, Int2Fx(128) - pawn->box.end.y}));
        pawn->platform = platform->id;

        skip_interp(pawn);

        break;
    }

    case 211: {
        FLAG_ON(actor, FLG_DESTROY);
        return;
    }
    }

    if (VAL(actor, PLAYER_DEAD) >= 25 && ANY_FLAG(actor, FLG_VISIBLE)) {
        move_actor(actor, Vadd(actor->pos, actor->vel));
        actor->vel.y += 26214;
    }
}

static void draw_dead(const GameActor* actor) {
    const GamePlayer* player = get_player(actor->player);
    if (player == NULL)
        return;

    Bool antijitter = FALSE;

    const GameActor* autoscroll = get_actor(gamestate()->autoscroll);
    if (autoscroll != NULL && ANY_FLAG(autoscroll, FLG_SCROLL_TANKS) && autoscroll->pos.x != autoscroll->last_pos.x)
        antijitter = TRUE;

    batch_reset();
    batch_color(B_U4_ALPHA(is_opaque(player) ? 255 : 192));
    draw_actor(
        actor, get_character_sprite(gamecontext()->players[player->id].character, POW_NONE, PF_DEAD), antijitter);
    draw_name(actor);
}

const ActorTable TAB_PLAYER_DEAD = {
    .load = load_dead,
    .cleanup = cleanup,
    .create = create_dead,
    .tick = tick_dead,
    .draw = draw_dead,
    .draw_hud = draw_hud,
};
