#include "K_audio.h"
#include "K_cmd.h"
#include "K_input.h"
#include "K_interface.h"
#include "K_levels.h"
#include "K_net.h"
#include "K_string.h"
#include "K_tick.h"
#include "K_video.h"

typedef Uint8 MapBossType;
enum {
    MBT_BOWSER,
    MBT_BIG_BOO,
};

typedef struct {
    PlayerID players[MAX_PLAYERS];
    Uint16 state;
} MapScore;

typedef struct {
    float y, y_speed;
    struct {
        float from, to, y;
    } interp;
} MapLabel;

typedef struct {
    Uint8 frame;
    float pos[2], speed[2];
    struct {
        float from[2], to[2], pos[2];
    } interp;
} MapBubble;

typedef struct {
    Uint8 appear_speed;
    Bool swimming;
    float pos[2], speed, frame;
    struct {
        float from[2], to[2], pos[2];
    } interp;
    MapBubble* bubbles;
} MapPlayer;

typedef struct {
    float pos[2];
    struct {
        float from[2], to[2], pos[2];
    } interp;
} MapCamera;

typedef struct {
    Uint8 appear;
    Bool cross;
    Sint32 pos[2];
} MapPoint;

typedef struct {
    Sint32 pos[2];
} MapPathNode;

typedef struct {
    MapBossType type;
    Uint8 level;
    Sint32 pos[2];
} MapBoss;

typedef struct {
    Uint8 enter, ambush;
    Uint16 size[2];
    Sint32 water[4];

    MapScore score;
    MapLabel label;
    MapPlayer player;
    MapCamera camera;

    TinyHash level;
    size_t current_node;

    const char *title, *track;
    Surface* surface;
    TileMap* tilemap;
    MapPoint* points;
    MapPathNode* path;
    MapBoss* bosses;
} MapState;

static MapState* map_state = NULL;

static int qsort_callback(const void* a, const void* b) {
    const WorldPlayerContext* players = worldcontext()->players;
    return players[*(PlayerID*)a].score < players[*(PlayerID*)b].score;
}

static void start(const void* secret, size_t secret_size) {
    EXPECT(secret_size == sizeof(WorldContext), "Secret isn't WorldContext?");
    start_world(secret);
    const WorldContext* wctx = worldcontext();

    const World* world = get_world_key(wctx->world);
    EXPECT(world, "Invalid world key %" SDL_PRIu64, wctx->world);

    const char* error = NULL;
    yyjson_doc* json = load_world_json(world->name, &error);
    EXPECT(json, "Failed to load world \"%s\": %s", world->name, error);

    yyjson_val* root = yyjson_doc_get_root(json);
    EXPECT(yyjson_is_obj(root), "Expected world \"%s\" JSON root as object, got %s", world->name,
        yyjson_get_type_desc(root));

    yyjson_val* jmap = yyjson_obj_get(root, "map");
    if (world->has_map) {
        EXPECT(yyjson_is_obj(jmap), "Expected world \"%s\" map data as object, got %s", world->name,
            yyjson_get_type_desc(jmap));
    }

    map_state = SDL_calloc(1, sizeof(*map_state));
    EXPECT(map_state, "Failed to allocate map state");

    PlayerID* gamers = map_state->score.players;
    for (PlayerID i = 0; i < MAX_PLAYERS; i++)
        gamers[i] = (i < wctx->num_players) ? i : NULL_PLAYER;
    SDL_qsort(gamers, wctx->num_players, sizeof(*gamers), qsort_callback);

    Uint32 offset = 0;
    if (world->has_map) {
        map_state->title = SDL_strdup(fmt("map.world.%s", world->name));
        EXPECT(map_state->title, "Failed to allocate map title");

        yyjson_val* jarray = yyjson_obj_get(jmap, "size");
        map_state->size[0] = yyjson_get_uint(yyjson_arr_get(jarray, 0));
        map_state->size[1] = yyjson_get_uint(yyjson_arr_get(jarray, 1));

        map_state->tilemap = create_tilemap();
        read_tilemap(map_state->tilemap, yyjson_obj_get(jmap, "backdrops"));

        yyjson_val* jpath = yyjson_arr_get(yyjson_obj_get(jmap, "paths"), wctx->level);
        if (yyjson_is_obj(jpath)) {
            map_state->ambush = yyjson_get_bool(yyjson_obj_get(jpath, "ambush"));

            jarray = yyjson_obj_get(jpath, "nodes");
            for (size_t i = 0, n = yyjson_arr_size(jarray); i < n; i++) {
                yyjson_val* jnode = yyjson_arr_get(jarray, i);
                if (!yyjson_is_arr(jnode))
                    continue;

                if (map_state->path == NULL)
                    map_state->path = MakeTinyDPro(1, sizeof(*map_state->path));

                MapPathNode node = {0};
                node.pos[0] = (Sint32)yyjson_get_sint(yyjson_arr_get(jnode, 0));
                node.pos[1] = (Sint32)yyjson_get_sint(yyjson_arr_get(jnode, 1));

                map_state->path = TinyDPush(map_state->path, &node);
            }

            jarray = yyjson_obj_get(jpath, "water");
            map_state->water[0] = (Sint32)yyjson_get_sint(yyjson_arr_get(jarray, 0));
            map_state->water[1] = (Sint32)yyjson_get_sint(yyjson_arr_get(jarray, 1));
            map_state->water[2] = (Sint32)yyjson_get_sint(yyjson_arr_get(jarray, 2));
            map_state->water[3] = (Sint32)yyjson_get_sint(yyjson_arr_get(jarray, 3));

            offset = yyjson_get_uint(yyjson_obj_get(jpath, "offset"));
        }

        if (map_state->path != NULL) {
            jarray = yyjson_obj_get(jmap, "points");
            for (size_t i = 0, n = yyjson_arr_size(jarray); i < n; i++) {
                yyjson_val* jpoint = yyjson_arr_get(jarray, i);
                if (!yyjson_is_arr(jpoint))
                    continue;

                if (map_state->points == NULL)
                    map_state->points = MakeTinyDPro(1, sizeof(*map_state->points));

                MapPoint point = {0};
                point.pos[0] = (Sint32)yyjson_get_sint(yyjson_arr_get(jpoint, 0));
                point.pos[1] = (Sint32)yyjson_get_sint(yyjson_arr_get(jpoint, 1));
                point.cross = yyjson_get_bool(yyjson_arr_get(jpoint, 2));

                map_state->points = TinyDPush(map_state->points, &point);
            }

            jarray = yyjson_obj_get(jmap, "bosses");
            for (size_t i = 0, n = yyjson_arr_size(jarray); i < n; i++) {
                yyjson_val* jboss = yyjson_arr_get(jarray, i);
                if (!yyjson_is_arr(jboss))
                    continue;

                MapBoss boss = {0};

                const char* btype = yyjson_get_str(yyjson_arr_get(jboss, 0));
                if (btype != NULL) {
                    if (SDL_strcmp(btype, "big_boo") == 0) {
                        boss.type = MBT_BIG_BOO;
                        load_sprite("ui/map/boss/big_boo", AKL_NEVER);
                    } else {
                        load_sprite("ui/map/boss/bowser", AKL_NEVER);
                    }
                }

                if (map_state->bosses == NULL)
                    map_state->bosses = MakeTinyDPro(1, sizeof(*map_state->bosses));

                boss.level = yyjson_get_uint(yyjson_arr_get(jboss, 1));
                boss.pos[0] = (Sint32)yyjson_get_sint(yyjson_arr_get(jboss, 2));
                boss.pos[1] = (Sint32)yyjson_get_sint(yyjson_arr_get(jboss, 3));

                map_state->bosses = TinyDPush(map_state->bosses, &boss);
            }
        }

        map_state->level = S_HashStr(yyjson_get_str(yyjson_arr_get(yyjson_obj_get(root, "levels"), wctx->level)));
    } else {
        map_state->size[0] = SCREEN_WIDTH;
        map_state->size[1] = SCREEN_HEIGHT;
    }

    const char* track = (map_state->path == NULL) ? "yi/score" : yyjson_get_str(yyjson_obj_get(jmap, "track"));
    if (track != NULL) {
        map_state->track = SDL_strdup(track);
        EXPECT(map_state->track, "Failed to allocate map track name");
    }

    yyjson_doc_free(json);

    // ===========
    // MAIN ASSETS
    // ===========

    if (world->has_map) {
        load_localized_sprite(map_state->title, AKL_NEVER);
        load_sprite("ui/map/logo", AKL_NEVER);
    } else {
        load_sprite("ui/backgrounds/score", AKL_NEVER);
        load_localized_sprite("map.congrats", AKL_NEVER);
    }

    if (map_state->path == NULL) {
        if (world->has_map)
            load_localized_sprite_num("map.completed", SDL_atoi(LFMT("map.completed.frames")), AKL_NEVER);

        if (wctx->num_players > 1) {
            load_sound("kick", AKL_NEVER);
            load_sound("score", AKL_NEVER);
            load_sound("score2", AKL_NEVER);
            load_sound(get_character_voice(wctx->players[map_state->score.players[0]].character, PV_READY), AKL_NEVER);
        }
    } else {
        load_sprite_num("ui/map/point/%u", 6, AKL_NEVER);
        load_sprite_num("ui/map/point/extra/%u", 10, AKL_NEVER);
        load_sprite_num("ui/map/cross/%u", 11, AKL_NEVER);

        const WorldPlayerContext* pctx = &wctx->players[wctx->winner];
        for (PlayerFrame i = PF_WALK1; i <= (PlayerFrame)PF_WALK3; i++)
            load_sprite(get_character_sprite(pctx->character, pctx->powerup, i), AKL_NEVER);
        for (PlayerFrame i = PF_SWIM1; i <= (PlayerFrame)PF_SWIM8; i++)
            load_sprite(get_character_sprite(pctx->character, pctx->powerup, i), AKL_NEVER);
        if (wctx->num_players > 1)
            for (PlayerID i = 0; i < wctx->num_players; i++)
                load_sprite(fmt(get_character_cursor(wctx->players[i].character), 0), AKL_NEVER);

        load_sprite("ui/map/bubble", AKL_NEVER);

        if (map_state->ambush > 0) {
            load_sprite("ui/map/bro", AKL_NEVER);
            load_sound("ambush", AKL_NEVER);
            load_sound(get_character_voice(pctx->character, PV_PANIC), AKL_NEVER);
        }

        load_sound("ui/enter", AKL_ONCE);
    }

    load_sprite("ui/bezel_l", AKL_NEVER);
    load_sprite("ui/bezel_r", AKL_NEVER);
    load_track(map_state->track, AKL_NEVER);
    load_ui(UI_PAUSE);

    // ==================
    // START OF MAP FRAME
    // ==================

    map_state->surface = create_surface(SCREEN_WIDTH, SCREEN_HEIGHT, TRUE, FALSE);

    if (map_state->path != NULL) {
        MapLabel* label = &map_state->label;
        label->y = label->interp.from = label->interp.to = label->interp.y = -69.f;

        const MapPathNode* node = &map_state->path[0];
        MapPlayer* player = &map_state->player;
        player->pos[0] = player->interp.from[0] = player->interp.to[0] = player->interp.pos[0] = (float)node->pos[0];
        player->pos[1] = player->interp.from[1] = player->interp.to[1] = player->interp.pos[1] = (float)node->pos[1];
        player->speed = 1.f;
        player->appear_speed = 1;

        for (size_t i = 0, n = TinyDLength(map_state->points); i < n; i++) {
            MapPoint* point = &map_state->points[i];
            if ((map_state->player.pos[0] + 8.f) < (float)(point->pos[0] + 7))
                break;

            point->appear = 21;
        }

        MapCamera* camera = &map_state->camera;
        camera->pos[0] = camera->interp.from[0] = camera->interp.to[0] = camera->interp.pos[0]
            = SDL_clamp(map_state->player.pos[0], HALF_SCREEN_WIDTH, map_state->size[0] - HALF_SCREEN_WIDTH);
        camera->pos[1] = camera->interp.from[1] = camera->interp.to[1] = camera->interp.pos[1]
            = SDL_clamp(map_state->player.pos[1], HALF_SCREEN_HEIGHT, map_state->size[1] - HALF_SCREEN_HEIGHT);
    } else {
        MapLabel* label = &map_state->label;
        label->y = label->interp.from = label->interp.to = label->interp.y = -102.f;

        MapCamera* camera = &map_state->camera;
        camera->pos[0] = camera->interp.from[0] = camera->interp.to[0] = camera->interp.pos[0]
            = (float)map_state->size[0] - (float)HALF_SCREEN_WIDTH;
        camera->pos[1] = camera->interp.from[1] = camera->interp.to[1] = camera->interp.pos[1] = HALF_SCREEN_HEIGHT;
    }

    play_generic_track(map_state->track, PLAY_LOOPING, offset);

    if (is_leader())
        save_world_save();
}

static void end() {
    SDL_free((void*)map_state->title);
    SDL_free((void*)map_state->track);
    destroy_surface(map_state->surface);
    destroy_tilemap(map_state->tilemap);
    FreeTinyD(map_state->points);
    FreeTinyD(map_state->path);
    FreeTinyD(map_state->player.bubbles);
    FreeTinyD(map_state->bosses);
    SDL_free(map_state);
}

static void tick() {
    if (topui() == NULL && kb_pressed(KB_PAUSE) && map_state->path != NULL) {
        create_ui(UI_PAUSE, NULL);
        if (!is_connected())
            return;
    }

    const Bool can_control = topui() == NULL;

    map_state->label.y += map_state->label.y_speed;
    map_state->label.y_speed += 0.4f;
    if (map_state->label.y > 16.f) {
        map_state->label.y -= map_state->label.y_speed;
        map_state->label.y_speed = (map_state->label.y_speed * -0.5f) - 1.f;
    }

    Bool can_move = FALSE;
    if (map_state->path != NULL) {
        MapPlayer* player = &map_state->player;

        if (map_state->current_node < TinyDLength(map_state->path)) {
            if (player->appear_speed <= 1) {
                if (can_control && (kb_pressed(KB_JUMP) || kb_pressed(KB_FIRE) || kb_pressed(KB_UI_ENTER)))
                    player->appear_speed += 5;
            } else if (player->speed < 12.5f) {
                player->speed += player->speed;
                if (player->speed > 12.5f)
                    player->speed = 12.5f;
            }

            const MapPathNode* node = &map_state->path[map_state->current_node];
            const float nx = (float)node->pos[0], ny = (float)node->pos[1];

            const float dir = SDL_atan2f(ny - player->pos[1], nx - player->pos[0]);
            player->pos[0] += SDL_cosf(dir) * player->speed;
            player->pos[1] += SDL_sinf(dir) * player->speed;

            if (SDL_sqrtf(SDL_powf(nx - player->pos[0], 2.f) + SDL_powf(ny - player->pos[1], 2.f)) < player->speed) {
                player->pos[0] = nx;
                player->pos[1] = ny;
                ++map_state->current_node;
            }

            player->frame += player->swimming ? 0.14f : 0.48f;

            const Sint32 xmax = map_state->size[0] - HALF_SCREEN_WIDTH, ymax = map_state->size[1] - HALF_SCREEN_HEIGHT;
            map_state->camera.pos[0] = SDL_clamp(player->pos[0], HALF_SCREEN_WIDTH, xmax);
            map_state->camera.pos[1] = SDL_clamp(player->pos[1], HALF_SCREEN_HEIGHT, ymax);
        } else {
            if (map_state->ambush > 0 && map_state->ambush <= 33) {
                switch (map_state->ambush++) {
                default:
                    break;

                case 1:
                case 18:
                    play_generic_sound("ambush", 0);
                    break;

                case 33: {
                    const WorldContext* wctx = worldcontext();
                    play_generic_sound(get_character_voice(wctx->players[wctx->winner].character, PV_PANIC), 0);
                    break;
                }
                }
            }

            if (map_state->enter <= 0) {
                can_move = TRUE;

                if (can_control && kb_pressed(KB_JUMP) && is_leader()) {
                    fade_generic_track(0.f, 25.f);
                    ++map_state->enter;
                }
            } else {
                ++map_state->enter;

                if (map_state->enter >= 25) {
                    play_generic_sound("ui/enter", 0);

                    const Level* level = get_level_key(map_state->level);
                    if (level == NULL) {
                        WorldContext wctx = *worldcontext();
                        ++wctx.level;
                        jump_to_world(&wctx, FALSE);
                    } else {
                        GameContext gctx = init_game_context(worldcontext(), map_state->level);
                        jump_to_game(&gctx, FALSE);
                    }
                }
            }

            player->frame += player->swimming ? 0.14f : 0.12f;
        }

        if ((player->pos[0] - 8.f) < (float)map_state->water[2] && (player->pos[0] + 8.f) > (float)map_state->water[0]
            && (player->pos[1] - 29.f) < (float)map_state->water[3]
            && (player->pos[1] + 1.f) > (float)map_state->water[1])
        {
            if (!player->swimming) {
                player->frame = 0.f;
                player->swimming = TRUE;
            }
        } else if (player->swimming) {
            player->frame = 0.f;
            player->swimming = FALSE;
        }

        if (player->swimming) {
            if (player->bubbles == NULL)
                player->bubbles = MakeTinyDPro(8, sizeof(*player->bubbles));

            MapBubble bubble = {0};
            bubble.pos[0] = bubble.interp.from[0] = bubble.interp.to[0] = bubble.interp.pos[0] = player->pos[0] - 1.f;
            bubble.pos[1] = bubble.interp.from[1] = bubble.interp.to[1] = bubble.interp.pos[1]
                = player->pos[1] - 10.f + (float)SDL_rand(8) - (float)SDL_rand(8);
            const float dir = SDL_PI_F + ((float)SDL_rand(8) * (SDL_PI_F / 16.f));
            bubble.speed[0] = SDL_cosf(dir) * 1.375f;
            bubble.speed[1] = SDL_sinf(dir) * 1.375f;

            player->bubbles = TinyDPush(player->bubbles, &bubble);
        }

        size_t i = TinyDLength(player->bubbles);
        while (i-- > 0) {
            MapBubble* bubble = &player->bubbles[i];
            if (++bubble->frame >= 11) {
                player->bubbles = TinyDErase(player->bubbles, i);
                continue;
            }

            bubble->pos[0] += bubble->speed[0];
            bubble->pos[1] += bubble->speed[1];
            bubble->speed[1] += 0.2f;
        }

        Uint8 cross = 0;
        for (size_t i = 0, n = TinyDLength(map_state->points); i < n; i++) {
            MapPoint* point = &map_state->points[i];
            if (point->cross && ++cross > worldcontext()->level)
                break;

            if (point->appear <= 0) {
                if ((player->pos[0] - 8.f) < (float)(point->pos[0] + 7)
                    && (player->pos[0] + 8.f) > (float)(point->pos[0] - 7)
                    && (player->pos[1] - 30.f) < (float)(point->pos[1] + 7)
                    && player->pos[1] > (float)(point->pos[1] - 6))
                {
                    point->appear += player->appear_speed;

                    size_t j = i;
                    while (j-- > 0) {
                        if (map_state->points[j].appear > 0)
                            break;

                        map_state->points[j].appear += player->appear_speed;
                    }
                }
            } else if (point->appear <= 20) {
                point->appear += player->appear_speed;
            }
        }
    } else {
        const WorldContext* wctx = worldcontext();
        if (wctx->num_players > 1) {
            ++map_state->score.state;

            if (map_state->score.state == 50)
                fade_generic_track(0.1f, 50.f);

            const PlayerID* gamers = map_state->score.players;
            for (PlayerID i = 0; i < wctx->num_players; i++) {
                if (map_state->score.state == (100 + ((wctx->num_players - i) * 25) + ((i == 0) * 25))) {
                    if (i == 0) {
                        play_generic_sound("score", 0);
                        play_generic_sound("score2", 0);
                    } else {
                        play_generic_sound("kick", 0);
                    }
                }
            }

            const Uint16 end = 175 + (wctx->num_players * 25);
            if (map_state->score.state == end) {
                play_generic_sound(
                    get_character_voice(wctx->players[map_state->score.players[0]].character, PV_READY), 0);
            }

            if (map_state->score.state == (end + 50))
                fade_generic_track(1.f, 150.f);
        }

        if (can_control && (kb_pressed(KB_JUMP) || kb_pressed(KB_PAUSE)))
            set_screen(SCR_MENU, NULL, 0);
    }

    if (can_move) {
        const float xmove = map_state->camera.pos[0]
                            + (can_control ? (((float)kb_down(KB_RIGHT) - (float)kb_down(KB_LEFT)) * 5.f) : 0.f),
                    ymove = map_state->camera.pos[1]
                            + (can_control ? (((float)kb_down(KB_DOWN) - (float)kb_down(KB_UP)) * 5.f) : 0.f);
        const float xmax = (float)map_state->size[0] - (float)HALF_SCREEN_WIDTH,
                    ymax = (float)map_state->size[1] - (float)HALF_SCREEN_HEIGHT;
        map_state->camera.pos[0] = SDL_clamp(xmove, HALF_SCREEN_WIDTH, xmax);
        map_state->camera.pos[1] = SDL_clamp(ymove, HALF_SCREEN_HEIGHT, ymax);
    }
}

static void pre_interp() {
    MapLabel* label = &map_state->label;
    MapPlayer* player = &map_state->player;
    MapCamera* camera = &map_state->camera;

    if (get_framerate() <= (float)get_tickrate()) {
        label->interp.from = label->interp.to = label->interp.y = label->y;

        player->interp.from[0] = player->interp.to[0] = player->interp.pos[0] = player->pos[0];
        player->interp.from[1] = player->interp.to[1] = player->interp.pos[1] = player->pos[1];
        for (size_t i = 0, n = TinyDLength(player->bubbles); i < n; i++) {
            MapBubble* bubble = &player->bubbles[i];
            bubble->interp.from[0] = bubble->interp.to[0] = bubble->interp.pos[0] = bubble->pos[0];
            bubble->interp.from[1] = bubble->interp.to[1] = bubble->interp.pos[1] = bubble->pos[1];
        }

        camera->interp.from[0] = camera->interp.to[0] = camera->interp.pos[0] = camera->pos[0];
        camera->interp.from[1] = camera->interp.to[1] = camera->interp.pos[1] = camera->pos[1];

        return;
    }

    label->interp.from = label->interp.to;
    label->interp.to = label->y;

    player->interp.from[0] = player->interp.to[0];
    player->interp.from[1] = player->interp.to[1];
    player->interp.to[0] = player->pos[0];
    player->interp.to[1] = player->pos[1];
    for (size_t i = 0, n = TinyDLength(player->bubbles); i < n; i++) {
        MapBubble* bubble = &player->bubbles[i];
        bubble->interp.from[0] = bubble->interp.to[0];
        bubble->interp.from[1] = bubble->interp.to[1];
        bubble->interp.to[0] = bubble->pos[0];
        bubble->interp.to[1] = bubble->pos[1];
    }

    camera->interp.from[0] = camera->interp.to[0];
    camera->interp.from[1] = camera->interp.to[1];
    camera->interp.to[0] = camera->pos[0];
    camera->interp.to[1] = camera->pos[1];
}

static void interp() {
    if (get_framerate() <= (float)get_tickrate())
        return;

    MapLabel* label = &map_state->label;
    MapPlayer* player = &map_state->player;
    MapCamera* camera = &map_state->camera;
    const float t = pendingticks();

    label->interp.y = glm_lerp(label->interp.from, label->interp.to, t);

    player->interp.pos[0] = glm_lerp(player->interp.from[0], player->interp.to[0], t);
    player->interp.pos[1] = glm_lerp(player->interp.from[1], player->interp.to[1], t);
    for (size_t i = 0, n = TinyDLength(player->bubbles); i < n; i++) {
        MapBubble* bubble = &player->bubbles[i];
        bubble->interp.pos[0] = glm_lerp(bubble->interp.from[0], bubble->interp.to[0], t);
        bubble->interp.pos[1] = glm_lerp(bubble->interp.from[1], bubble->interp.to[1], t);
    }

    camera->interp.pos[0] = glm_lerp(camera->interp.from[0], camera->interp.to[0], t);
    camera->interp.pos[1] = glm_lerp(camera->interp.from[1], camera->interp.to[1], t);
}

static void draw() {
    clear_color(B_F4_VALUE(0.f));
}

static void draw_ui() {
    push_surface(map_state->surface);

    batch_filter(FALSE);

    // World
    mat4 proj = GLM_MAT4_IDENTITY_INIT;
    const float cx = (float)(int)map_state->camera.interp.pos[0], cy = (float)(int)map_state->camera.interp.pos[1];
    glm_ortho(cx - HALF_SCREEN_WIDTH, cx + HALF_SCREEN_WIDTH, cy - HALF_SCREEN_HEIGHT,
        cy - (SCREEN_HEIGHT + HALF_SCREEN_HEIGHT), -16000.f, 16000.f, proj);
    set_projection_matrix(proj);
    apply_matrices();

    draw_tilemap(map_state->tilemap);

    if (map_state->path != NULL) {
        batch_reset();

        const WorldContext* wctx = worldcontext();

        const Uint32 t = (Uint32)(screenticks() * 0.5f);
        Uint8 cross = 0;
        for (size_t i = 0, n = TinyDLength(map_state->points); i < n; i++) {
            const MapPoint* point = &map_state->points[i];
            if (point->cross && ++cross > worldcontext()->level)
                break;
            if (point->appear <= 20)
                continue;

            batch_pos(B_F3(point->pos[0], point->pos[1], 10.f));
            batch_sprite(point->cross ? fmt("ui/map/cross/%u", t % 11)
                                      : (CLIENT.extra_effects ? fmt("ui/map/point/extra/%u", t % 10)
                                                              : fmt("ui/map/point/%u", t % 6)));
        }

        if (CLIENT.extra_effects) {
            for (size_t i = 0, n = TinyDLength(map_state->bosses); i < n; i++) {
                const MapBoss* boss = &map_state->bosses[i];
                if (boss->level < worldcontext()->level)
                    continue;

                batch_pos(B_F3(boss->pos[0],
                    boss->pos[1] - SDL_fabsf(SDL_sinf(screenticks() * 2.4f * (SDL_PI_F / 180.f)) * 10.f), 8.f));
                switch (boss->type) {
                default:
                    batch_sprite("ui/map/boss/bowser");
                    break;
                case MBT_BIG_BOO:
                    batch_sprite("ui/map/boss/big_boo");
                    break;
                }
            }
        }

        const MapPlayer* player = &map_state->player;
        for (size_t i = 0; i < TinyDLength(player->bubbles); i++) {
            const MapBubble* bubble = &player->bubbles[i];

            batch_pos(B_F3((int)bubble->interp.pos[0], (int)bubble->interp.pos[1], 1.f));
            const float scale = 1.f - ((float)bubble->frame / 11.f);
            batch_scale(B_F2_S(scale));
            batch_sprite("ui/map/bubble");
        }

        const float px = (float)(int)player->interp.pos[0], py = (float)(int)player->interp.pos[1];
        batch_pos(B_F3_XY(px, py));
        batch_scale(B_F2_S(0.5f));

        const WorldPlayerContext* pctx = &wctx->players[wctx->winner];
        batch_sprite(get_character_sprite(pctx->character, pctx->powerup,
            player->swimming ? ((player->frame < 6.f) ? (PF_SWIM1 + (int)player->frame)
                                                      : (PF_SWIM7 + (int)SDL_fmodf(player->frame, 2.f)))
                             : (PF_WALK1 + (int)SDL_fmodf(player->frame, 3.f))));

        batch_scale(B_F2_1);

        if (map_state->ambush > 1 && map_state->current_node >= TinyDLength(map_state->path)) {
            batch_pos(B_F3_XY(px + 24.f, py - SDL_fabsf(SDL_sinf(screenticks() * 12.f * (SDL_PI_F / 180.f)) * 10.f)));
            batch_sprite("ui/map/bro");
        }
    }

    // HUD
    glm_ortho(0.f, SCREEN_WIDTH, 0.f, -SCREEN_HEIGHT, -16000.f, 16000.f, proj);
    set_projection_matrix(proj);
    apply_matrices();

    batch_reset();

    const WorldContext* wctx = worldcontext();
    const World* world = get_world_key(wctx->world);

    if (world->has_map) {
        batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, (int)map_state->label.interp.y));
        const char* ltitle = LFMT(map_state->title);
        batch_sprite(ltitle);
        if (map_state->path == NULL) {
            const Sprite* tspr = get_sprite(ltitle);
            const float tb = (tspr == NULL) ? 0.f : (tspr->size[1] - tspr->offset[1]);
            batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, (int)map_state->label.interp.y + tb));
            const int frames = SDL_atoi(LFMT("map.completed.frames"));
            batch_sprite(LFMT("map.completed", 'i', (frames > 1) ? ((int)(screenticks() * 0.5f) % frames) : 0));
        }

        batch_pos(B_F3_SCREEN);
        batch_sprite("ui/map/logo");
    } else {
        batch_sprite("ui/backgrounds/score");

        batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, (int)map_state->label.interp.y));
        batch_sprite(LFMT("map.congrats"));
    }

    if (wctx->num_players > 1) {
        if (map_state->path == NULL) {
            const float w = (float)wctx->num_players * 32.f;
            if (map_state->score.state > 50) {
                const float y = HALF_SCREEN_HEIGHT - (w * 0.5f);
                batch_pos(B_F3_XY(0.f, y - 8.f));
                const float a = (float)(SDL_min(map_state->score.state, 75) - 50) / 25.f;
                batch_color(B_U4_ALPHA(a * 160.f));
                batch_rectangle(NULL, B_F2(SCREEN_WIDTH, w + 16.f));

                Uint8 colors[4][4] = {0};
                SDL_memcpy(colors, B_U4X4_WHITE, sizeof(colors));
                colors[0][3] = (Uint8)((float)colors[0][3] * a);
                colors[1][3] = (Uint8)((float)colors[1][3] * a);
                colors[2][3] = (Uint8)((float)colors[2][3] * a);
                colors[3][3] = (Uint8)((float)colors[3][3] * a);
                batch_colors(colors);
                batch_align(B_ALIGN(FA_CENTER, FA_BOTTOM));

                if (!world->has_map) {
                    batch_filter(TRUE);
                    batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, y - 32.f));
                    batch_string("header", 20.f, LFMT(fmt("world.%s", world->name)));
                    batch_filter(FALSE);
                }

                batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, y));
                batch_string("header", 32.f, LFMT("map.scoreboard"));
            }

            const PlayerID* gamers = map_state->score.players;
            for (PlayerID i = 0; i < wctx->num_players; i++) {
                if (map_state->score.state < (100 + ((wctx->num_players - i) * 25) + ((i == 0) * 25)))
                    continue;

                const float y = HALF_SCREEN_HEIGHT + (w * 0.5f) - ((float)((wctx->num_players - i) - 1) * 32.f) - 4.f;
                batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, y));
                if (i == 0) {
                    switch ((int)(screenticks() * 0.5f) % 4) {
                    default:
                        batch_color(B_U4_RGB(255, 192, 0));
                        break;
                    case 1:
                    case 3:
                        batch_color(B_U4_YELLOW);
                        break;
                    case 2:
                        batch_color(B_U4_WHITE);
                        break;
                    }
                } else {
                    batch_color(B_U4_WHITE);
                }

                const PlayerID pid = gamers[i];
                const char* name = get_peer_name(player_to_peer(pid));
                if (name == NULL)
                    name = LFMT("game.player", 'i', pid + 1);

                const WorldPlayerContext* wplayer = &wctx->players[pid];
                const char* str = fmt("%i. %s x%i, %u pts", i + 1, name, SDL_max(wplayer->lives, 0), wplayer->score);
                batch_string("main", 24.f, str);

                batch_pos(B_F3_XY(HALF_SCREEN_WIDTH - 24.f - (int)(string_width("main", 24.f, str) * 0.5f), y - 12.f));
                batch_color(B_U4_WHITE);
                batch_sprite(fmt(get_character_cursor(wplayer->character), 0));
            }
        } else {
            batch_filter(TRUE);

            const PlayerID* gamers = map_state->score.players;
            for (PlayerID i = 0; i < wctx->num_players; i++) {
                const float y = HALF_SCREEN_HEIGHT + ((float)i * 18.f);
                batch_pos(B_F3_XY(SCREEN_WIDTH - 16.f, y));
                batch_color((i == 0) ? B_U4(255, 255, 0, 160) : B_U4(255, 255, 255, 160));
                batch_align(B_ALIGN(FA_RIGHT, FA_MIDDLE));

                const PlayerID pid = gamers[i];
                const char* name = get_peer_name(player_to_peer(pid));
                if (name == NULL)
                    name = LFMT("game.player", 'i', pid + 1);

                const WorldPlayerContext* wplayer = &wctx->players[pid];
                const char* str = fmt("%i. %s x%i, %u pts", i + 1, name, SDL_max(wplayer->lives, 0), wplayer->score);
                batch_string("main", 16.f, str);

                batch_filter(FALSE);
                batch_pos(B_F3_XY(SCREEN_WIDTH - 28.f - string_width("main", 16.f, str), y));
                batch_scale(B_F2_S(0.5f));
                batch_color(B_U4(255, 255, 255, 160));
                batch_sprite(fmt(get_character_cursor(wplayer->character), 0));
                batch_scale(B_F2_1);
                batch_filter(TRUE);
            }

            batch_filter(FALSE);
        }
    }

    if (map_state->enter <= 0
        && ((map_state->path != NULL && map_state->current_node >= TinyDLength(map_state->path))
            || (map_state->path == NULL && map_state->score.state >= (200 + (wctx->num_players * 25))))
        && SDL_fmodf(screenticks(), 25.f) < 12.5f)
    {
        batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, SCREEN_HEIGHT - 24.f));
        batch_align(B_ALIGN(FA_CENTER, FA_BOTTOM));
        if (is_leader() || map_state->path == NULL) {
            batch_colors(B_U4X4_GREEN);
            const char* lstr = LFMT("map.press", 's', kb_label(KB_JUMP));
            batch_string("header", 32.f, lstr);
            batch_blend(BM_ADD);
            batch_colors(B_U4X4({128, 128, 128, 255}, {91, 124, 91, 255}, {78, 103, 78, 255}, {17, 45, 17, 255}));
            batch_string("header", 32.f, lstr);
            batch_blend(BM_NORMAL);
        } else {
            batch_colors(
                B_U4X4({255, 255, 255, 200}, {232, 232, 232, 200}, {232, 232, 232, 200}, {160, 160, 160, 200}));
            batch_string("header", 32.f, LFMT("map.waiting_for_leader"));
        }
    }

    batch_filter(TRUE);

    pop_surface();

    batch_reset();

    if (CLIENT.reduce_colors) {
        set_shader(SH_REDUCE);
        batch_surface(map_state->surface);
        set_shader(SH_MAIN);
    } else {
        batch_surface(map_state->surface);
    }

    batch_sprite("ui/bezel_l");
    batch_sprite("ui/bezel_r");
}

static Transition transit() {
    Transition transition = {0};
    if (map_state->path == NULL) {
        transition.type = TRANS_FADE;
        transition.duration = 101.5f;
    } else {
        fade_generic_track(0.f, 25.f);
        transition.type = TRANS_CIRCLE;
        transition.duration = 45.f;
    }

    return transition;
}

const ScreenTable TAB_MAP = {
    .start = start,
    .end = end,
    .tick = tick,
    .pre_interp = pre_interp,
    .interp = interp,
    .draw = draw,
    .draw_ui = draw_ui,
    .transit = transit,
};
