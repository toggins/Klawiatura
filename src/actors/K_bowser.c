#include "K_audio.h"
#include "K_string.h"
#include "K_video.h"

#include "actors/K_bowser.h"
#include "actors/K_enemies.h"
#include "actors/K_player.h"
#include "actors/K_projectiles.h"
#include "actors/K_screen.h"

static const char* get_bowser_sprite(BowserAnimations animation, Uint8 frame, Bool giga) {
    const char* base = giga ? "enemies/bowser/giga/" : "enemies/bowser/";
    switch (animation) {
    default:
        return fmt("%s%i", base, frame % 2);
    case BA_FIRE:
        return fmt("%sfire/%i", base, frame % 6);
    case BA_JUMP:
        return fmt("%sjump/%i", base, frame % 3);
    case BA_FIRE_END:
        return fmt("%sfire/end/%i", base, frame % 2);
    case BA_CHARGE:
        return fmt("%scharge/%i", base, ((frame >= 8) ? (5 + ((frame - 5) % 3)) : frame) % 8);
    case BA_HAMMER_START:
        return fmt("%shammer/start/%i", base, frame % 2);
    case BA_HAMMER:
        return fmt("%shammer/%i", base, frame % 3);
    case BA_VOMIT:
        return fmt("%svomit/%i", base, frame % 9);
    case BA_VOMIT_START:
        return fmt("%svomit/start", base);
    case BA_SHELL:
        return fmt("%sshell/%i", base, frame % 8);
    }

    return NULL;
}

/* ======
   BOWSER
   ====== */

static void load() {
    load_sprite_num("enemies/bowser/%u", 2, AKL_NEVER);
    load_sprite_num("enemies/bowser/jump/%u", 3, AKL_NEVER);
    load_sprite_num("enemies/bowser/fire/%u", 6, AKL_NEVER);
    load_sprite_num("enemies/bowser/fire/end/%u", 2, AKL_NEVER);
    load_sprite("ui/boss/bowser", AKL_NEVER);
    load_sprite("ui/boss/bar", AKL_NEVER);
    load_sprite("ui/boss/bar2", AKL_NEVER);
    load_sound("bowser/fire", AKL_NEVER);
    load_sound("bowser/hurt", AKL_NEVER);
    load_sound("bowser/dead", AKL_NEVER);
    load_sound("kick", AKL_NEVER);
    load_actor(ACT_BOWSER_FIRE_PROJECTILE);
    load_actor(ACT_BOWSER_DEAD);

    if (gamestate()->flags & GF_LOST_MAP)
        load_track("smb3/boss_clear", AKL_NEVER);

    if (gamecontext()->num_players > 1)
        load_sprite("effects/spark", AKL_NEVER);
}

static void load_special(const GameActor* actor) {
    if (ANY_FLAG(actor, FLG_BOWSER_CHARGE))
        load_sprite_num("enemies/bowser/charge/%u", 8, AKL_NEVER);

    if (ANY_FLAG(actor, FLG_BOWSER_HAMMER)) {
        load_sprite_num("enemies/bowser/hammer/start/%u", 2, AKL_NEVER);
        load_sprite_num("enemies/bowser/hammer/%u", 3, AKL_NEVER);
        load_actor(ACT_HAMMER_PROJECTILE);
    }

    if (ANY_FLAG(actor, FLG_BOWSER_VOMIT)) {
        load_sprite("enemies/bowser/vomit/start", AKL_NEVER);
        load_sprite_num("enemies/bowser/vomit/%u", 9, AKL_NEVER);
        load_sound("flame", AKL_NEVER);
        load_actor(ACT_VOMIT_PROJECTILE);
    }

    if (ANY_FLAG(actor, FLG_BOWSER_GUN)) {
        load_sprite("enemies/bowser/gun", AKL_NEVER);
        load_sound("bang/0", AKL_NEVER);
        load_actor(ACT_EXPLODE);
        load_actor(ACT_BULLET_BILL);
    }

    if (ANY_FLAG(actor, FLG_BOWSER_SECRET)) {
        const char* secret = get_game_secret(VAL(actor, BOWSER_SECRET));
        if (secret != NULL && secret[0] != '$')
            load_localized_sprite(secret, AKL_NEVER);
    }

    if (ANY_FLAG(actor, FLG_BOWSER_GIGA)) {
        load_sprite_num("enemies/bowser/giga/%u", 2, AKL_NEVER);
        load_sprite_num("enemies/bowser/giga/jump/%u", 3, AKL_NEVER);
        load_sprite_num("enemies/bowser/giga/fire/%u", 6, AKL_NEVER);
        load_sprite_num("enemies/bowser/giga/fire/end/%u", 2, AKL_NEVER);
        load_sprite_num("enemies/bowser/giga/shell/%u", 8, AKL_NEVER);
        load_sprite_num("enemies/bowser/giga/dead/%u", 2, AKL_NEVER);
        load_sprite("ui/boss/bowser_giga", AKL_NEVER);

        if (ANY_FLAG(actor, FLG_BOWSER_CHARGE))
            load_sprite_num("enemies/bowser/giga/charge/%u", 8, AKL_NEVER);

        if (ANY_FLAG(actor, FLG_BOWSER_HAMMER)) {
            load_sprite_num("enemies/bowser/giga/hammer/start/%u", 2, AKL_NEVER);
            load_sprite_num("enemies/bowser/giga/hammer/%u", 3, AKL_NEVER);
        }

        if (ANY_FLAG(actor, FLG_BOWSER_VOMIT)) {
            load_sprite("enemies/bowser/giga/vomit/start", AKL_NEVER);
            load_sprite_num("enemies/bowser/giga/vomit/%u", 9, AKL_NEVER);
        }
    }
}

static void create(GameActor* actor) {
    actor->box.start.x = Int2Fx(-30);
    actor->box.start.y = Int2Fx(-69);
    actor->box.end.x = Int2Fx(30);
    actor->box.end.y = Fx1;

    actor->depth = 2;

    VAL(actor, BOWSER_HEALTH) = 5;
    VAL(actor, BOWSER_SPEED) = Int2Fx(2);
    VAL(actor, BOWSER_JUMP_CHANCE) = 5;
    VAL(actor, BOWSER_JUMP_SPEED) = Int2Fx(-5);
    VAL(actor, BOWSER_ATTACK_CHANCE) = 3;
    VAL(actor, BOWSER_ATTACK_SPEED) = Fx1;
    VAL(actor, BOWSER_PROJECTILE_SPEED) = Fx1;
    VAL(actor, BOWSER_HURT_DURATION) = 100;
    VAL(actor, BOWSER_GRAVITY) = 8738;

    VAL(actor, BOWSER_Y) = actor->pos.y;
}

static void pre_tick(GameActor* actor) {
    switch (VAL(actor, BOWSER_ANIMATION)) {
    default:
        break;

    case BA_FIRE: {
        VAL(actor, BOWSER_FRAME) += Fmul(9175, VAL(actor, BOWSER_ATTACK_SPEED));
        if (VAL(actor, BOWSER_FRAME) < Int2Fx(6))
            return;

        VAL(actor, BOWSER_ANIMATION) = BA_FIRE_END;
        VAL(actor, BOWSER_FRAME) = Fx0;

        for (ActorID i = 0, n = ANY_FLAG(actor, FLG_BOWSER_DEVASTATOR) ? 2 : 1; i < n; i++) {
            GameActor* fire = create_actor(ACT_BOWSER_FIRE_PROJECTILE,
                Vadd(actor->pos, (FVec2){ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-17) : Int2Fx(17), Int2Fx(-38)}));
            if (fire != NULL) {
                fire->vel.x
                    = Fmul(ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-4) : Int2Fx(4), VAL(actor, BOWSER_PROJECTILE_SPEED));

                if (ANY_FLAG(actor, FLG_BOWSER_CHARGE)) {
                    VAL(fire, PROJECTILE_Y) = VAL(actor, BOWSER_Y) - Int2Fx(27);
                    const Sint32 r = rng(3);
                    if (r > 0)
                        VAL(fire, PROJECTILE_Y) -= Int2Fx(4) + (r * Int2Fx(32));

                    FLAG_ON(fire, FLG_PROJECTILE_ALT);
                } else {
                    VAL(fire, PROJECTILE_Y) = VAL(actor, BOWSER_Y) - Int2Fx(31) - (rng(3) * Int2Fx(32));
                }

                FLAG_ON(fire, actor->flags & FLG_X_FLIP);
            }
        }

        if (ANY_FLAG(actor, FLG_BOWSER_CHARGE | FLG_BOWSER_VOMIT | FLG_BOWSER_HAMMER)) {
            ++VAL(actor, BOWSER_CHARGE);
            if (ANY_FLAG(actor, FLG_BOWSER_HAMMER) && VAL(actor, BOWSER_CHARGE) == 6) {
                VAL(actor, BOWSER_HAMMERING) = Int2Fx(100);
                VAL(actor, BOWSER_HAMMER_WAVES) = 3;
            }
        }

        play_state_sound("bowser/fire", PLAY_POS, A_ACTOR(actor));
        return;
    }

    case BA_FIRE_END: {
        VAL(actor, BOWSER_FRAME) += 13107;
        if (VAL(actor, BOWSER_FRAME) >= Int2Fx(2)) {
            VAL(actor, BOWSER_ANIMATION) = BA_IDLE;
            VAL(actor, BOWSER_FRAME) = Fx0;
            break;
        }

        return;
    }

    case BA_CHARGE: {
        VAL(actor, BOWSER_FRAME) += VAL(actor, BOWSER_ATTACK_SPEED);
        if (VAL(actor, BOWSER_FRAME) < Int2Fx(65))
            return;

        VAL(actor, BOWSER_ANIMATION) = BA_FIRE_END;
        VAL(actor, BOWSER_FRAME) = Fx0;

        for (ActorID i = 0; i < 3; i++) {
            GameActor* fire = create_actor(ACT_BOWSER_FIRE_PROJECTILE,
                Vadd(actor->pos, (FVec2){ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-17) : Int2Fx(17), Int2Fx(-38)}));
            if (fire != NULL) {
                fire->vel.x
                    = Fmul(ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-4) : Int2Fx(4), VAL(actor, BOWSER_PROJECTILE_SPEED));

                VAL(fire, PROJECTILE_Y) = VAL(actor, BOWSER_Y) - Int2Fx(27);
                if (i > 0)
                    VAL(fire, PROJECTILE_Y) -= Int2Fx(4) + (i * Int2Fx(32));

                FLAG_ON(fire, (actor->flags & FLG_X_FLIP) | FLG_PROJECTILE_ALT);
            }
        }

        if (ANY_FLAG(actor, FLG_BOWSER_VOMIT | FLG_BOWSER_HAMMER)) {
            ++VAL(actor, BOWSER_CHARGE);
            if (ANY_FLAG(actor, FLG_BOWSER_HAMMER) && VAL(actor, BOWSER_CHARGE) == 6) {
                VAL(actor, BOWSER_HAMMERING) = Int2Fx(100);
                VAL(actor, BOWSER_HAMMER_WAVES) = 3;
            }
        } else {
            VAL(actor, BOWSER_CHARGE) = 0;
        }

        play_state_sound("bowser/fire", PLAY_POS, A_ACTOR(actor));
        return;
    }

    case BA_HAMMER_START: {
        VAL(actor, BOWSER_FRAME) = Fmin(VAL(actor, BOWSER_FRAME) + 19661, Fx1);
        return;
    }

    case BA_HAMMER:
    case BA_VOMIT: {
        VAL(actor, BOWSER_FRAME) += Fx1;
        return;
    }

    case BA_VOMIT_START: {
        return;
    }

    case BA_SHELL: {
        VAL(actor, BOWSER_FRAME) += FxHalf;
        return;
    }
    }

    if (TOUCHING(actor, TOUCH_BOTTOM)) {
        if (VAL(actor, BOWSER_ANIMATION) == BA_JUMP) {
            VAL(actor, BOWSER_ANIMATION) = BA_IDLE;
            VAL(actor, BOWSER_FRAME) = Fx0;

            return;
        }
    } else {
        switch (VAL(actor, BOWSER_ANIMATION)) {
        default:
            break;

        case BA_IDLE: {
            VAL(actor, BOWSER_ANIMATION) = BA_JUMP;
            VAL(actor, BOWSER_FRAME) = Fx0;

            return;
        }

        case BA_JUMP: {
            if (VAL(actor, BOWSER_FRAME) < Int2Fx(2))
                VAL(actor, BOWSER_FRAME) += FxHalf;

            return;
        }
        }
    }

    VAL(actor, BOWSER_ANIMATION) = BA_IDLE;
    VAL(actor, BOWSER_FRAME) += 19661;
}

static void tick(GameActor* actor) {
    GameState* game_state = gamestate();
    if (game_state->time == 0) {
        if (ANY_FLAG(actor, FLG_BOWSER_VOMIT))
            VAL(actor, BOWSER_CHARGE) = 5;
        if (ANY_FLAG(actor, FLG_BOWSER_HAMMER))
            VAL(actor, BOWSER_HAMMER_WAVES) = 22;
    }

    // EVENTS FROM "Level 1 - 4"

    // 800
    if ((game_state->time % 50) == 0 && ANY_FLAG(actor, FLG_BOWSER_ACTIVE))
        VAL(actor, BOWSER_MOVE) = rng(64);

    // 801 (modified)
    if (!ANY_FLAG(actor, FLG_BOWSER_ACTIVE) && in_any_view(actor->pos, Int2Fx(-32), VEF_ALL)) {
        FLAG_ON(actor, FLG_BOWSER_ACTIVE);

        // !!! CLIENT-SIDE !!!
        VideoBoss* vboss = &videostate()->boss;
        vboss->active = TRUE;
        vboss->type = ANY_FLAG(actor, FLG_BOWSER_GIGA) ? VBT_BOWSER_GIGA : VBT_BOWSER;
        // !!! CLIENT-SIDE !!!
    }

    // 802
    if (ANY_FLAG(actor, FLG_BOWSER_ACTIVE) && !ANY_FLAG(actor, FLG_BOWSER_RIGHT) && (game_state->time % 50) == 0)
        VAL(actor, BOWSER_MOVE) = rng(128);

    // 803, 804 (modified)
    if (VAL(actor, BOWSER_MOVE) > 0 && VAL(actor, BOWSER_ANIMATION) != BA_HAMMER_START
        && VAL(actor, BOWSER_ANIMATION) != BA_HAMMER && VAL(actor, BOWSER_ANIMATION) != BA_VOMIT
        && VAL(actor, BOWSER_ANIMATION) != BA_VOMIT_START && VAL(actor, BOWSER_ANIMATION) != BA_SHELL)
    {
        actor->vel.x = ANY_FLAG(actor, FLG_BOWSER_RIGHT) ? VAL(actor, BOWSER_SPEED) : -VAL(actor, BOWSER_SPEED);
        --VAL(actor, BOWSER_MOVE);
    } else {
        actor->vel.x = Fx0;
    }

    if (VAL(actor, BOWSER_ANIMATION) == BA_SHELL && VAL(actor, BOWSER_ATTACK) > 60) {
        actor->vel.x
            = Fmul(ANY_FLAG(actor, FLG_BOWSER_RIGHT) ? VAL(actor, BOWSER_SPEED) : -VAL(actor, BOWSER_SPEED), Int2Fx(2));
    }

    // 805, 806 (modified)
    if (VAL(actor, BOWSER_START_X) != VAL(actor, BOWSER_END_X)) {
        if ((actor->pos.x + actor->box.start.x) < VAL(actor, BOWSER_START_X) || TOUCHING(actor, TOUCH_LEFT))
            FLAG_ON(actor, FLG_BOWSER_RIGHT);
        if ((actor->pos.x + actor->box.end.x) > VAL(actor, BOWSER_END_X) || TOUCHING(actor, TOUCH_RIGHT))
            FLAG_OFF(actor, FLG_BOWSER_RIGHT);
    }

    // 807 (modified)
    if (VAL(actor, BOWSER_JUMP_CHANCE) > 0 && (game_state->time % VAL(actor, BOWSER_JUMP_CHANCE)) == 0
        && ANY_FLAG(actor, FLG_BOWSER_ACTIVE))
    {
        VAL(actor, BOWSER_JUMP) = rng((VAL(actor, BOWSER_ANIMATION) == BA_SHELL) ? 11 : 20);
    }

    // 811 (modified)
    // Moved above 808 for full jump speed on the first frame.
    actor->vel.y += VAL(actor, BOWSER_GRAVITY);

    // 808 (modified)
    if (VAL(actor, BOWSER_JUMP) == 10 && TOUCHING(actor, TOUCH_BOTTOM) && VAL(actor, BOWSER_ANIMATION) != BA_VOMIT) {
        actor->vel.y = VAL(actor, BOWSER_JUMP_SPEED);
        TOUCH_OFF(actor, TOUCH_BOTTOM);
    }

    // 813, 814
    if (VAL(actor, BOWSER_ANIMATION) != BA_VOMIT && VAL(actor, BOWSER_ANIMATION) != BA_VOMIT_START
        && VAL(actor, BOWSER_ANIMATION) != BA_SHELL)
    {
        const FVec2 ppos = nearest_player_pos(actor->pos);
        if (actor->pos.x > ppos.x)
            FLAG_ON(actor, FLG_X_FLIP);
        if (actor->pos.x < ppos.x)
            FLAG_OFF(actor, FLG_X_FLIP);
    }

    // 817 (modified)
    if (ANY_FLAG(actor, FLG_BOWSER_ACTIVE)) {
        if (VAL(actor, BOWSER_ANIMATION) == BA_SHELL) {
            VAL(actor, BOWSER_ATTACK) += VAL(actor, BOWSER_ATTACK_CHANCE);
        } else {
            const Bool neutral
                = VAL(actor, BOWSER_ANIMATION) != BA_FIRE && VAL(actor, BOWSER_ANIMATION) != BA_CHARGE
                  && VAL(actor, BOWSER_ANIMATION) != BA_HAMMER_START && VAL(actor, BOWSER_ANIMATION) != BA_HAMMER
                  && VAL(actor, BOWSER_ANIMATION) != BA_VOMIT && VAL(actor, BOWSER_ANIMATION) != BA_VOMIT_START;
            if (ANY_FLAG(actor, FLG_BOWSER_DEVASTATOR | FLG_BOWSER_CHARGE)) {
                if (VAL(actor, BOWSER_ATTACK) <= 150 && neutral)
                    VAL(actor, BOWSER_ATTACK) += VAL(actor, BOWSER_ATTACK_CHANCE);
            } else {
                if (VAL(actor, BOWSER_ATTACK_CHANCE) <= 5 || neutral)
                    VAL(actor, BOWSER_ATTACK) += rng(VAL(actor, BOWSER_ATTACK_CHANCE));
            }
        }
    }

    // 818
    if (VAL(actor, BOWSER_ATTACK) > 150 && VAL(actor, BOWSER_ANIMATION) != BA_SHELL) {
        switch (VAL(actor, BOWSER_CHARGE)) {
        default: {
            VAL(actor, BOWSER_ATTACK) = 0;
            VAL(actor, BOWSER_ANIMATION) = BA_FIRE;
            VAL(actor, BOWSER_FRAME) = Fx0;

            break;
        }

        case 1: {
            VAL(actor, BOWSER_ATTACK) = 0;
            if (ANY_FLAG(actor, FLG_BOWSER_GIGA)) {
                VAL(actor, BOWSER_ANIMATION) = BA_SHELL;
                FLAG_OFF(actor, FLG_X_FLIP);
            } else {
                VAL(actor, BOWSER_ANIMATION) = BA_FIRE;
            }
            VAL(actor, BOWSER_FRAME) = Fx0;

            break;
        }

        case 5: {
            VAL(actor, BOWSER_ATTACK) = 0;
            VAL(actor, BOWSER_ANIMATION) = ANY_FLAG(actor, FLG_BOWSER_CHARGE) ? BA_CHARGE : BA_FIRE;
            VAL(actor, BOWSER_FRAME) = Fx0;

            break;
        }

        case 6: {
            VAL(actor, BOWSER_ATTACK) = 0;

            if (!ANY_FLAG(actor, FLG_BOWSER_HAMMER)) {
                VAL(actor, BOWSER_ANIMATION) = ANY_FLAG(actor, FLG_BOWSER_CHARGE) ? BA_CHARGE : BA_FIRE;
                VAL(actor, BOWSER_FRAME) = Fx0;

                break;
            }

            VAL(actor, BOWSER_HAMMERING) = Int2Fx(100);
            VAL(actor, BOWSER_HAMMER_WAVES) = 3;
            VAL(actor, BOWSER_ANIMATION) = BA_HAMMER_START;
            VAL(actor, BOWSER_FRAME) = Fx0;

            break;
        }

        case 9: {
            if (!ANY_FLAG(actor, FLG_BOWSER_VOMIT)) {
                VAL(actor, BOWSER_ATTACK) = 0;
                VAL(actor, BOWSER_ANIMATION) = ANY_FLAG(actor, FLG_BOWSER_CHARGE) ? BA_CHARGE : BA_FIRE;
                VAL(actor, BOWSER_FRAME) = Fx0;

                break;
            }

            if (actor->pos.x <= (VAL(actor, BOWSER_START_X) + Int2Fx(100))
                || actor->pos.x >= (VAL(actor, BOWSER_END_X) - Int2Fx(148)))
            {
                break;
            }

            VAL(actor, BOWSER_ATTACK) = 0;
            VAL(actor, BOWSER_VOMIT) = VAL(actor, BOWSER_ATTACK_SPEED);
            VAL(actor, BOWSER_ANIMATION) = BA_VOMIT_START;
            VAL(actor, BOWSER_FRAME) = Fx0;

            break;
        }
        }
    }
    if (VAL(actor, BOWSER_ANIMATION) == BA_SHELL && VAL(actor, BOWSER_ATTACK) > 600) {
        VAL(actor, BOWSER_ATTACK) = 0;
        VAL(actor, BOWSER_ANIMATION) = BA_IDLE;
        VAL(actor, BOWSER_FRAME) = Fx0;
        ++VAL(actor, BOWSER_CHARGE);
    }

    if (VAL(actor, BOWSER_CHARGE) == 9 && VAL(actor, BOWSER_VOMIT) > Fx0)
        VAL(actor, BOWSER_VOMIT) += VAL(actor, BOWSER_ATTACK_SPEED);

    if (VAL(actor, BOWSER_VOMIT) >= Int2Fx(150)) {
        if (VAL(actor, BOWSER_ANIMATION) == BA_VOMIT_START) {
            VAL(actor, BOWSER_ANIMATION) = BA_VOMIT;
            VAL(actor, BOWSER_FRAME) = Fx0;
        }

        if (((game_state->time * 2) % 15) <= 1) {
            GameActor* vomit = create_actor(ACT_VOMIT_PROJECTILE,
                Vadd(actor->pos, (FVec2){ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-17) : Int2Fx(17), Int2Fx(-38)}));
            if (vomit != NULL) {
                vomit->vel.x = Int2Fx(5) + Int2Fx(rng(10));
                vomit->vel.y = Int2Fx(-3) - Int2Fx(rng(4));
                if (ANY_FLAG(actor, FLG_X_FLIP))
                    vomit->vel.x = -vomit->vel.x;
            }

            play_state_sound("flame", PLAY_POS, A_ACTOR(actor));
        }

        if (VAL(actor, BOWSER_VOMIT) >= Int2Fx(400)) {
            VAL(actor, BOWSER_CHARGE) = 0;
            VAL(actor, BOWSER_VOMIT) = Fx0;
            VAL(actor, BOWSER_ANIMATION) = BA_IDLE;
            VAL(actor, BOWSER_FRAME) = Fx0;
        }
    }

    if (VAL(actor, BOWSER_CHARGE) == 6) {
        if (VAL(actor, BOWSER_ANIMATION) != BA_HAMMER_START && VAL(actor, BOWSER_ANIMATION) != BA_HAMMER) {
            VAL(actor, BOWSER_ANIMATION) = BA_HAMMER_START;
            VAL(actor, BOWSER_FRAME) = Fx0;
        }

        if (VAL(actor, BOWSER_HAMMERS) <= 0) {
            if (VAL(actor, BOWSER_HAMMERING) > Fx0)
                VAL(actor, BOWSER_HAMMERING) -= VAL(actor, BOWSER_ATTACK_SPEED);

            if (VAL(actor, BOWSER_HAMMERING) <= Fx0 && VAL(actor, BOWSER_HAMMER_WAVES) > 0) {
                VAL(actor, BOWSER_HAMMERING) = Int2Fx(100);
                VAL(actor, BOWSER_HAMMERS) = 10;
                --VAL(actor, BOWSER_HAMMER_WAVES);
            }
        }

        if (VAL(actor, BOWSER_HAMMERS) > 0) {
            if (((game_state->time * 2) % 15) <= 1) {
                GameActor* hammer = create_actor(ACT_HAMMER_PROJECTILE,
                    Vadd(actor->pos, (FVec2){ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-21) : Int2Fx(21), Int2Fx(-30)}));
                if (hammer != NULL) {
                    hammer->vel.x = Fx1 + Int2Fx(rng(6));
                    hammer->vel.y = Int2Fx(-8) - Int2Fx(rng(5));

                    if (ANY_FLAG(actor, FLG_X_FLIP)) {
                        hammer->vel.x = -hammer->vel.x;
                        FLAG_ON(hammer, FLG_X_FLIP);
                    }

                    FLAG_ON(hammer, FLG_PROJECTILE_ALT);
                }

                --VAL(actor, BOWSER_HAMMERS);
            }

            if (VAL(actor, BOWSER_ANIMATION) == BA_HAMMER_START) {
                VAL(actor, BOWSER_ANIMATION) = BA_HAMMER;
                VAL(actor, BOWSER_FRAME) = Fx0;
            }
        }

        if (VAL(actor, BOWSER_HAMMERS) <= 0) {
            if (VAL(actor, BOWSER_ANIMATION) == BA_HAMMER) {
                VAL(actor, BOWSER_ANIMATION) = BA_HAMMER_START;
                VAL(actor, BOWSER_FRAME) = Fx0;
            }

            if (VAL(actor, BOWSER_HAMMER_WAVES) <= 0 && get_num_actors(ACT_HAMMER_PROJECTILE) <= 0) {
                VAL(actor, BOWSER_CHARGE) = 7;
                VAL(actor, BOWSER_ANIMATION) = BA_IDLE;
                VAL(actor, BOWSER_FRAME) = Fx0;
            }
        }
    }

    // 835
    if (VAL(actor, BOWSER_HITS) < -4) {
        --VAL(actor, BOWSER_HEALTH);
        VAL(actor, BOWSER_HURT) = VAL(actor, BOWSER_HURT_DURATION);
        VAL(actor, BOWSER_HITS) = 0;

        play_state_sound("bowser/hurt", PLAY_POS, A_ACTOR(actor));
    }

    // 836, 837, 838
    if (VAL(actor, BOWSER_HURT) > 0) {
        --VAL(actor, BOWSER_HURT);

        if (VAL(actor, BOWSER_FADE) < 100 && !ANY_FLAG(actor, FLG_BOWSER_FADE_IN))
            VAL(actor, BOWSER_FADE) += 5;
        if (VAL(actor, BOWSER_FADE) >= 100)
            FLAG_ON(actor, FLG_BOWSER_FADE_IN);
    }

    // 839 (modified)
    if (VAL(actor, BOWSER_FADE) > 0 && (ANY_FLAG(actor, FLG_BOWSER_FADE_IN) || VAL(actor, BOWSER_HURT) <= 0))
        VAL(actor, BOWSER_FADE) -= 5;

    // 840
    if (VAL(actor, BOWSER_HURT) > 0 && VAL(actor, BOWSER_FADE) <= 0)
        FLAG_OFF(actor, FLG_BOWSER_FADE_IN);

    if (ANY_FLAG(actor, FLG_BOWSER_GIGA)) {
        if (VAL(actor, BOWSER_ANIMATION) == BA_SHELL) {
            actor->box.start.x = Int2Fx(-28);
            actor->box.start.y = Int2Fx(-37);
            actor->box.end.x = Int2Fx(29);
            actor->box.end.y = Fx1;
        } else {
            actor->box.start.x = Int2Fx(-30);
            actor->box.start.y = Int2Fx(-69);
            actor->box.end.x = Int2Fx(30);
            actor->box.end.y = Fx1;
        }
    }

    // 848
    if (VAL(actor, BOWSER_HEALTH) <= 0) {
        if (get_num_actors(ACT_BOWSER) <= 1 && get_num_actors(ACT_BIG_BOO) <= 0) {
            set_sequence(GS_BOSS_END, get_player(actor->player), 0);

            if (ANY_FLAG(actor, FLG_BOWSER_SECRET)) {
                GameActor* text = create_actor(
                    ACT_SECRET_TEXT, (FVec2){Fx0, (game_state->flags & GF_HARDCORE) ? Int2Fx(96) : Int2Fx(-73)});
                if (text != NULL) {
                    VAL(text, TEXT_SECRET) = VAL(actor, BOWSER_SECRET);
                    VAL(text, TEXT_ANIMATION) = (game_state->flags & GF_HARDCORE) ? TXTA_REAPPEAR : TXTA_SMOOTH;
                }
            }

            if (game_state->flags & GF_LOST_MAP) {
                game_state->flags |= GF_LOST_MAP_END;
                play_state_track(ALL_TRACKS, "smb3/boss_clear", 0, 0);
            }
        }

        if (ANY_FLAG(actor, FLG_BOWSER_DEVASTATOR))
            game_state->flags |= GF_1UP;

        GameActor* dead = create_actor(ACT_BOWSER_DEAD, actor->pos);
        if (dead != NULL) {
            FLAG_ON(dead, actor->flags & (FLG_X_FLIP | FLG_BOWSER_GIGA));
            align_interp(dead, actor);
        }
        FLAG_ON(actor, FLG_DESTROY);

        play_state_sound("bowser/dead", PLAY_POS, A_ACTOR(actor));
        return;
    }

    displace_actor(actor, Int2Fx(10), FALSE);

    if (ANY_FLAG(actor, FLG_BOWSER_GUN) && VAL(actor, BOWSER_ANIMATION) != BA_SHELL) {
        if (VAL(actor, BOWSER_GUN) > 100) {
            VAL(actor, BOWSER_GUN) = 0;

            const FVec2 bpos
                = Vadd(actor->pos, (FVec2){ANY_FLAG(actor, FLG_X_FLIP) ? Int2Fx(-23) : Int2Fx(23), Int2Fx(-22)});
            GameActor* bullet = create_actor(ACT_BULLET_BILL, bpos);
            if (bullet != NULL) {
                bullet->depth = actor->depth - 1;
                bullet->vel.x
                    = Fmul(ANY_FLAG(actor, FLG_X_FLIP) ? -212992 : 212992, VAL(actor, BOWSER_PROJECTILE_SPEED));
                FLAG_ON(bullet, actor->flags & FLG_X_FLIP);
            }
            create_actor(ACT_EXPLODE, bpos);

            play_state_sound("bang/0", PLAY_POS, A_FVEC2(bpos));
        }

        if (ANY_FLAG(actor, FLG_BOWSER_ACTIVE) && VAL(actor, BOWSER_ANIMATION) != BA_FIRE
            && VAL(actor, BOWSER_ANIMATION) != BA_CHARGE)
        {
            ++VAL(actor, BOWSER_GUN);
        }
    }
}

static void post_tick(GameActor* actor) {
    if (!ALL_FLAG(actor, FLG_BOWSER_ACTIVE | FLG_BOWSER_DEVASTATOR))
        return;

    GameActor* effect = create_actor(ACT_BOWSER_EFFECT, actor->pos);
    if (effect == NULL)
        return;

    VAL(effect, BOWSER_EFFECT_ANIMATION) = VAL(actor, BOWSER_ANIMATION);
    VAL(effect, BOWSER_EFFECT_FRAME) = Fx2Int(VAL(actor, BOWSER_FRAME));
    FLAG_ON(effect, actor->flags & (FLG_X_FLIP | FLG_BOWSER_GIGA));

    align_interp(effect, actor);
}

static void draw(const GameActor* actor) {
    batch_reset();
    batch_color(B_U4_ALPHA((1.f - ((float)VAL(actor, BOWSER_FADE) / 128.f)) * 255.f));
    draw_actor(actor,
        get_bowser_sprite(
            VAL(actor, BOWSER_ANIMATION), Fx2Int(VAL(actor, BOWSER_FRAME)), ANY_FLAG(actor, FLG_BOWSER_GIGA)),
        FALSE);

    if (ANY_FLAG(actor, FLG_BOWSER_GUN) && VAL(actor, BOWSER_ANIMATION) != BA_SHELL) {
        batch_offset(B_F3_XY(ANY_FLAG(actor, FLG_X_FLIP) ? 23.f : -23.f, 22.f));
        batch_flip(B_B2_FALSE);
        batch_color(B_U4_WHITE);
        batch_sprite("enemies/bowser/gun");
    }
}

static void draw_hud(const GameActor* actor) {
    videostate()->boss.health += VAL(actor, BOWSER_HEALTH);
}

static void collide(GameActor* actor, GameActor* from) {
    switch (from->type) {
    default:
        break;

    case ACT_PLAYER: {
        if (VAL(from, PLAYER_STARMAN) > 0)
            break;

        if (VAL(actor, BOWSER_ANIMATION) != BA_SHELL && from->pos.y < (actor->pos.y - Int2Fx(45))) {
            if (VAL(actor, BOWSER_HURT) > 0 || (from->vel.y < Fx0 && !ANY_FLAG(from, FLG_PLAYER_STOMP)))
                break;

            actor->player = from->player;
            --VAL(actor, BOWSER_HEALTH);
            VAL(actor, BOWSER_HURT) = VAL(actor, BOWSER_HURT_DURATION);
            VAL(actor, BOWSER_HITS) = 0;

            GamePlayer* player = get_player(from->player);
            if (player != NULL)
                player->score += 100;
            from->vel.y = Fmul(Int2Fx(-8), get_player_jump(player));
            VAL(from, PLAYER_SLIP) = ANY_FLAG(from, FLG_X_FLIP) ? -8 : 8;

            play_state_sound("bowser/hurt", PLAY_POS, A_ACTOR(actor));
        } else {
            hit_player(from);
        }

        break;
    }

    case ACT_FIREBALL_PROJECTILE:
    case ACT_BULLET_PROJECTILE: {
        if (VAL(actor, BOWSER_ANIMATION) == BA_SHELL) {
            if (from->type == ACT_BULLET_PROJECTILE)
                block_bullet(from);
            else
                block_fireball(from);

            break;
        }

        if (get_player(from->player) == NULL || VAL(actor, BOWSER_HURT) > 0)
            break;

        actor->player = from->player;
        --VAL(actor, BOWSER_HITS);

        FLAG_ON(from, FLG_PROJECTILE_HIT | FLG_PROJECTILE_HIT_ENEMY);

        play_state_sound("kick", PLAY_POS, A_ACTOR(from));
        break;
    }

    case ACT_BEETROOT_PROJECTILE: {
        if (VAL(actor, BOWSER_ANIMATION) == BA_SHELL) {
            block_beetroot(from);
            break;
        }

        if (get_player(from->player) == NULL || VAL(actor, BOWSER_HURT) > 0)
            break;

        if (VAL(from, PROJECTILE_COOLDOWN) > 0) {
            VAL(from, PROJECTILE_COOLDOWN) = 2;
            break;
        }

        actor->player = from->player;
        --VAL(actor, BOWSER_HITS);

        VAL(from, PROJECTILE_COOLDOWN) = 2;
        FLAG_ON(from, FLG_PROJECTILE_HIT | FLG_PROJECTILE_HIT_BOSS);

        play_state_sound("kick", PLAY_POS, A_ACTOR(from));
        break;
    }

    case ACT_HAMMER_PROJECTILE: {
        if (get_player(from->player) == NULL)
            break;

        if (VAL(from, PROJECTILE_COOLDOWN) > 0) {
            VAL(from, PROJECTILE_COOLDOWN) = 2;
            break;
        }

        actor->player = from->player;
        --VAL(actor, BOWSER_HITS);

        VAL(from, PROJECTILE_COOLDOWN) = 2;
        FLAG_ON(from, FLG_PROJECTILE_HIT | FLG_PROJECTILE_HIT_BOSS);
        create_actor(ACT_EXPLODE, from->pos);

        play_state_sound("kick", PLAY_POS, A_ACTOR(from));
        break;
    }
    }
}

const ActorTable TAB_BOWSER = {
    .load = load,
    .load_special = load_special,
    .create = create,
    .pre_tick = pre_tick,
    .tick = tick,
    .post_tick = post_tick,
    .draw = draw,
    .draw_hud = draw_hud,
    .collide = collide,
};

/* ============
   BOWSER, DEAD
   ============ */

static void load_dead() {
    load_sprite_num("enemies/bowser/dead/%u", 2, AKL_NEVER);
    load_sound("bowser/fall", AKL_NEVER);
    load_sound("bowser/lava", AKL_NEVER);
    load_actor(ACT_LAVA_SPLASH);
    load_actor(ACT_LAVA_BUBBLE);
}

static void create_dead(GameActor* actor) {
    actor->box.start.x = Int2Fx(-32);
    actor->box.start.y = Int2Fx(-71);
    actor->box.end.x = Int2Fx(31);
    actor->box.end.y = Fx1;

    actor->depth = 2;
}

static void tick_dead(GameActor* actor) {
    move_actor(actor, Vadd(actor->pos, actor->vel));

    if (++VAL(actor, BOWSER_DEAD) > 100) {
        if (VAL(actor, BOWSER_DEAD) == 101)
            play_state_sound("bowser/fall", PLAY_POS, A_ACTOR(actor));

        actor->vel.y += 8738;
    }

    if (VAL(actor, BOWSER_DEAD_LAVA) > 0) {
        if ((actor->pos.y + actor->box.end.y) > VAL(actor, BOWSER_DEAD_Y)
            && (actor->pos.y + actor->box.start.y) < (VAL(actor, BOWSER_DEAD_Y) + Int2Fx(51)))
        {
            if (actor->vel.y > Fx1) {
                actor->vel.y -= Fx1;
                if (actor->vel.y < Fx1)
                    actor->vel.y = Fx1;
            }

            if (VAL(actor, BOWSER_DEAD_LAVA) < 50) {
                FVec2 bpos = actor->pos;
                bpos.x += Int2Fx(rng(24));
                bpos.x -= Int2Fx(rng(24));
                GameActor* bubble = create_actor(ACT_LAVA_BUBBLE, bpos);
                if (bubble != NULL) {
                    bubble->vel.x += Int2Fx(rng(3));
                    bubble->vel.x -= Int2Fx(rng(3));
                    bubble->vel.y = Int2Fx(-2) - Int2Fx(rng(4));
                }
            }

            ++VAL(actor, BOWSER_DEAD_LAVA);
            if (VAL(actor, BOWSER_DEAD_LAVA) == 50) {
                GameSequence* sequence = get_sequence();
                if (sequence->type == GS_BOSS_END && get_num_actors(ACT_PEACH_CAGE) > 0)
                    set_sequence(GS_RESCUE, get_player(sequence->activator), 0);
            }
        } else {
            VAL(actor, BOWSER_DEAD_LAVA) = 0;
        }
    }

    if (below_nearest_bounds(actor->pos, Int2Fx(100)))
        FLAG_ON(actor, FLG_DESTROY);
    else
        collide_actor(actor);
}

static void draw_dead(const GameActor* actor) {
    batch_reset();
    draw_actor(actor,
        fmt(ANY_FLAG(actor, FLG_BOWSER_GIGA) ? "enemies/bowser/giga/dead/%i" : "enemies/bowser/dead/%i",
            (VAL(actor, BOWSER_DEAD) / 2) % 2),
        FALSE);
}

const ActorTable TAB_BOWSER_DEAD = {
    .load = load_dead,
    .create = create_dead,
    .tick = tick_dead,
    .draw = draw_dead,
};

/* =============
   BOWSER EFFECT
   ============= */

static void create_effect(GameActor* actor) {
    actor->depth = 3;

    VAL(actor, BOWSER_EFFECT_ALPHA) = Fx1;
}

static void tick_effect(GameActor* actor) {
    VAL(actor, BOWSER_EFFECT_ALPHA) -= 2560;
    if (VAL(actor, BOWSER_EFFECT_ALPHA) <= Fx0)
        FLAG_ON(actor, FLG_DESTROY);
}

static void draw_effect(const GameActor* actor) {
    batch_reset();
    batch_color(B_U4_ALPHA(Fx2Float(VAL(actor, BOWSER_EFFECT_ALPHA)) * 255.f));
    draw_actor(actor,
        get_bowser_sprite(
            VAL(actor, BOWSER_EFFECT_ANIMATION), VAL(actor, BOWSER_EFFECT_FRAME), ANY_FLAG(actor, FLG_BOWSER_GIGA)),
        FALSE);
}

const ActorTable TAB_BOWSER_EFFECT = {
    .create = create_effect,
    .tick = tick_effect,
    .draw = draw_effect,
};
