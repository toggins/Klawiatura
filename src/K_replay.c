#include <SDL3/SDL_time.h>

#include "K_chat.h"
#include "K_cmake.h"
#include "K_cmd.h"
#include "K_log.h"
#include "K_net.h"
#include "K_replay.h"
#include "K_video.h"

typedef struct {
    PlayerID from;
    Sint64 frame;
    const char* message;
} ReplayChatMessage;

static ReplayState replay_state = RPS_NONE;

static const char* replay_names[MAX_PLAYERS] = {NULL};

static ReplayChatMessage* replay_chat = NULL;
static size_t replay_chat_offset = 0;

static SDL_IOStream* replay_game = NULL;
static Sint64 replay_game_offset = 0;

static GameInput last_input[MAX_PLAYERS] = {0};
static Uint32 last_checksum = 0;

void load_replay(const char* file) {
    end_replay();

    size_t bsize = 0;
    void* bdata = load_user_file(file, &bsize);
    if (bdata == NULL)
        return;

    Buffer buffer = buffer_from(bdata, bsize);

    char header[sizeof(REPLAY_HEADER)] = "";
    read_buffer_string(&buffer, header, sizeof(header));
    if (SDL_strncmp(header, REPLAY_HEADER, sizeof(header)) != 0) {
        WTF("Invalid header");
        SDL_free(bdata);
        return;
    }

    size_t tell = buffer_tell(buffer);
    const char* error = NULL;
    yyjson_doc* json = read_json((char*)bdata + tell, SDL_strnlen((char*)bdata + tell, bsize - tell), &error);
    if (json == NULL) {
        WTF("Failed to read JSON chunk: %s", error);
        SDL_free(bdata);
        return;
    }

    char dummy = '\0';
    read_buffer_string(&buffer, &dummy, sizeof(dummy));

    yyjson_val* root = yyjson_doc_get_root(json);
    const char* version = yyjson_get_str(yyjson_obj_get(root, "version"));
    if (version == NULL || SDL_strcmp(version, GAME_VERSION) != 0) {
        WTF("Invalid version (%s =/= " GAME_VERSION ")", version);

        SDL_free(bdata);
        yyjson_doc_free(json);

        return;
    }

    const Uint32 checksum = yyjson_get_uint(yyjson_obj_get(root, "checksum"));
    if (checksum != get_game_hash()) {
        WTF("Invalid checksum (%u =/= %u)", checksum, get_game_hash());

        SDL_free(bdata);
        yyjson_doc_free(json);

        return;
    }

    yyjson_val* jval = yyjson_obj_get(root, "names");
    size_t jnum = yyjson_arr_size(jval);
    jnum = SDL_min(jnum, SDL_arraysize(replay_names));
    for (size_t i = 0; i < jnum; i++) {
        const char* name = yyjson_get_str(yyjson_arr_get(jval, i));
        if (name != NULL && name[0] != '\0') {
            replay_names[i] = SDL_strndup(name, sizeof(CLIENT.name) - 1);
            EXPECT(replay_names[i], "Failed to allocate player %zu name", i + 1);
        }
    }

    jval = yyjson_obj_get(root, "chat");
    jnum = yyjson_arr_size(jval);
    for (size_t i = 0; i < jnum; i++) {
        yyjson_val* jchat = yyjson_arr_get(jval, i);

        const char* message = yyjson_get_str(yyjson_arr_get(jchat, 2));
        if (message == NULL || message[0] == '\0')
            continue;

        ReplayChatMessage chat = {0};
        chat.from = (PlayerID)yyjson_get_sint(yyjson_arr_get(jchat, 0));
        chat.frame = yyjson_get_sint(yyjson_arr_get(jchat, 1));
        chat.message = SDL_strndup(message, CHAT_STRING_MAX - 1);

        if (chat.message == NULL) {
            WTF("Failed to allocate chat message at frame %" SDL_PRIs64, chat.frame);
            continue;
        }

        if (replay_chat == NULL)
            replay_chat = MakeTinyDPro(1, sizeof(*replay_chat));
        replay_chat = TinyDPush(replay_chat, &chat);
    }

    yyjson_doc_free(json);

    replay_game = SDL_IOFromConstMem(bdata, bsize);
    if (replay_game == NULL) {
        WTF("Failed to stream game chunk: %s", SDL_GetError());

        SDL_free(bdata);
        end_replay();

        return;
    }

    const SDL_PropertiesID props = SDL_GetIOProperties(replay_game);
    if (props <= 0) {
        WTF("Failed to stream game chunk: %s", SDL_GetError());

        SDL_free(bdata);
        end_replay();

        return;
    }

    SDL_SetPointerProperty(props, SDL_PROP_IOSTREAM_MEMORY_FREE_FUNC_POINTER, SDL_free);
    SDL_SeekIO(replay_game, (Sint64)buffer_tell(buffer), SDL_IO_SEEK_SET);

    // TODO: Assign view player
    PlayerID view_player = NULL_PLAYER;
    SDL_ReadS8(replay_game, &view_player);

    GameContext ctx = empty_game_context();
    SDL_ReadU64LE(replay_game, &ctx.level);
    SDL_ReadU64LE(replay_game, &ctx.seed);
    SDL_ReadU16LE(replay_game, &ctx.flags);
    SDL_ReadS16LE(replay_game, &ctx.checkpoint);
    SDL_ReadS8(replay_game, &ctx.num_players);
    for (PlayerID i = 0; i < ctx.num_players; i++) {
        SDL_ReadU8(replay_game, &ctx.players[i].xscroll);
        SDL_ReadU8(replay_game, &ctx.players[i].character);
        SDL_ReadU8(replay_game, &ctx.players[i].powerup);
        SDL_ReadS32LE(replay_game, &ctx.players[i].lives);
        SDL_ReadU8(replay_game, &ctx.players[i].coins);
        SDL_ReadU32LE(replay_game, &ctx.players[i].score);
    }

    INFO("Starting replay: %s", file);

    replay_chat_offset = 0;
    replay_state = RPS_PLAYING;

    jump_to_game(&ctx, TRUE);
}

void start_replay() {
    if (!CLIENT.record_replay || replay_state != RPS_NONE)
        return;

    end_replay();

    replay_game = SDL_IOFromDynamicMem();
    ASSUME(replay_game, "Failed to allocate game chunk");

    const GameContext* ctx = gamecontext();
    if (CLIENT.record_names) {
        if (is_connected()) {
            for (PlayerID i = 0; i < ctx->num_players; i++) {
                const char* name = get_peer_name(player_to_peer(i));
                replay_names[i] = SDL_strndup((name == NULL) ? fmt("P%i", i + 1) : name, sizeof(CLIENT.name) - 1);
            }
        } else {
            for (PlayerID i = 0; i < ctx->num_players; i++)
                replay_names[i] = SDL_strndup(CLIENT.name, sizeof(CLIENT.name) - 1);
        }
    } else {
        for (PlayerID i = 0; i < ctx->num_players; i++)
            replay_names[i] = SDL_strndup(fmt("P%i", i + 1), sizeof(CLIENT.name) - 1);
    }

    SDL_WriteS8(replay_game, viewplayer());

    SDL_WriteU64LE(replay_game, ctx->level);
    SDL_WriteU64LE(replay_game, ctx->seed);
    SDL_WriteU16LE(replay_game, ctx->flags);
    SDL_WriteS16LE(replay_game, ctx->checkpoint);
    SDL_WriteS8(replay_game, ctx->num_players);
    for (PlayerID i = 0; i < ctx->num_players; i++) {
        SDL_WriteU8(replay_game, ctx->players[i].xscroll);
        SDL_WriteU8(replay_game, ctx->players[i].character);
        SDL_WriteU8(replay_game, ctx->players[i].powerup);
        SDL_WriteS32LE(replay_game, ctx->players[i].lives);
        SDL_WriteU8(replay_game, ctx->players[i].coins);
        SDL_WriteU32LE(replay_game, ctx->players[i].score);
    }

    replay_game_offset = SDL_TellIO(replay_game);

    replay_state = RPS_RECORDING;
    chat_message(fmt("%s (names %s, chat %s)", LFMT("chat.recording"), CLIENT.record_names ? "ON" : "OFF",
                     CLIENT.record_chat ? "ON" : "OFF"),
        B_U4_GREEN);
}

void end_replay() {
    switch (replay_state) {
    default:
        INFO("Freeing replay chunks");
        break;

    case RPS_PLAYING:
        INFO("Replay stopped");
        break;

    case RPS_RECORDING: {
        SDL_IOStream* io = SDL_IOFromDynamicMem();
        if (io == NULL) {
            chat_message(LFMT("chat.replay_save_failed"), B_U4_RED);
            break;
        }

        SDL_WriteIO(io, REPLAY_HEADER, sizeof(REPLAY_HEADER));

        yyjson_mut_doc* json = create_json();
        if (json == NULL) {
            SDL_CloseIO(io);
            chat_message(LFMT("chat.replay_save_failed"), B_U4_RED);
            break;
        }

        yyjson_mut_val* root = yyjson_mut_obj(json);
        yyjson_mut_doc_set_root(json, root);

        yyjson_mut_obj_add_strcpy(json, root, "version", GAME_VERSION);
        yyjson_mut_obj_add_uint(json, root, "checksum", get_game_hash());

        yyjson_mut_val* jval = yyjson_mut_obj_add_arr(json, root, "mods");
        for (size_t i = 0, n = get_num_mods(); i < n; i++)
            yyjson_mut_arr_add_strcpy(json, jval, get_mod(i));

        jval = yyjson_mut_obj_add_arr(json, root, "names");
        for (PlayerID i = 0, n = gamecontext()->num_players; i < n; i++)
            yyjson_mut_arr_add_strcpy(json, jval, (replay_names[i] == NULL) ? "" : replay_names[i]);

        jval = yyjson_mut_obj_add_arr(json, root, "chat");
        for (size_t i = 0, n = TinyDLength(replay_chat); i < n; i++) {
            yyjson_mut_val* jchat = yyjson_mut_arr_add_arr(json, jval);
            yyjson_mut_arr_add_sint(json, jchat, replay_chat[i].from);
            yyjson_mut_arr_add_sint(json, jchat, replay_chat[i].frame);
            yyjson_mut_arr_add_strcpy(json, jchat, replay_chat[i].message);
        }

        size_t jsize = 0;
        const char* jstr = write_json(json, FALSE, &jsize, NULL);
        yyjson_mut_doc_free(json);
        if (jstr == NULL) {
            SDL_CloseIO(io);

            chat_message(LFMT("chat.replay_save_failed"), B_U4_RED);
            break;
        }

        SDL_WriteIO(io, jstr, jsize);
        SDL_WriteS8(io, '\0');
        SDL_free((void*)jstr);

        Sint64 tell = SDL_TellIO(replay_game);
        SDL_SeekIO(replay_game, 0, SDL_IO_SEEK_SET);
        Uint8 byte = 0;
        while (tell-- > 0) {
            SDL_ReadU8(replay_game, &byte);
            SDL_WriteU8(io, byte);
        }

        if (!save_user_folder("replays")) {
            SDL_CloseIO(io);

            chat_message(LFMT("chat.replay_save_failed"), B_U4_RED);
            break;
        }

        SDL_Time time = 0;
        SDL_GetCurrentTime(&time);
        SDL_DateTime dt = {0};
        SDL_TimeToDateTime(time, &dt, TRUE);

        const char* filename
            = fmt("%i-%i-%i %i.%02i.%02i.rpl", dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);

        if (save_user_stream(fmt("replays/%s", filename), io, SDL_TellIO(io)))
            chat_message(LFMT("chat.replay_saved", 's', filename), B_U4_GREEN);
        else
            chat_message(LFMT("chat.replay_save_failed"), B_U4_RED);

        SDL_CloseIO(io);
        break;
    }
    }

    for (size_t i = 0; i < SDL_arraysize(replay_names); i++) {
        if (replay_names[i] != NULL)
            SDL_free((void*)replay_names[i]);
        replay_names[i] = NULL;
    }

    for (size_t i = 0, n = TinyDLength(replay_chat); i < n; i++)
        SDL_free((void*)replay_chat[i].message);
    FreeTinyD(replay_chat);
    replay_chat = NULL;

    SDL_CloseIO(replay_game);
    replay_game = NULL;

    replay_state = RPS_NONE;

    SDL_zeroa(last_input);
    last_checksum = 0;
}

const GameInput* read_replay() {
    if (replay_chat_offset < TinyDLength(replay_chat)) {
        while (TRUE) {
            const ReplayChatMessage* chat = &replay_chat[replay_chat_offset];
            if (gamestate()->time < chat->frame)
                break;

            if (CLIENT.show_user_messages && chat->from >= 0 && chat->from < gamecontext()->num_players)
                chat_message(fmt("%s: %s", get_player_name(chat->from), chat->message), B_U4_RGB(200, 200, 255));
            ++replay_chat_offset;
        }
    }

    if (SDL_TellIO(replay_game) >= SDL_GetIOSize(replay_game))
        return NULL;

    for (PlayerID i = 0, n = gamecontext()->num_players; i < n; i++)
        SDL_ReadU8(replay_game, &last_input[i]);
    SDL_ReadU32LE(replay_game, &last_checksum);

    return last_input;
}

void write_replay(Sint64 frame, const GameInput* inputs, Uint32 checksum) {
    if (frame < 0)
        return;

    const PlayerID num_players = gamecontext()->num_players;

    SDL_SeekIO(replay_game,
        replay_game_offset + (frame * ((num_players * (Sint64)sizeof(GameInput)) + (Sint64)sizeof(Uint32))),
        SDL_IO_SEEK_SET);

    for (PlayerID i = 0; i < num_players; i++)
        SDL_WriteU8(replay_game, inputs[i]);
    SDL_WriteU32LE(replay_game, checksum);
}

void write_replay_chat(PlayerID pid, const char* str, size_t len) {
    if (pid < 0 || pid >= gamecontext()->num_players || str == NULL || len <= 0)
        return;

    if (replay_chat == NULL)
        replay_chat = MakeTinyDPro(1, sizeof(*replay_chat));

    ReplayChatMessage chat = {0};
    chat.from = pid;
    chat.frame = (Sint64)gamestate()->time;
    chat.message = SDL_strndup(str, len);

    if (chat.message != NULL)
        replay_chat = TinyDPush(replay_chat, &chat);
}

ReplayState get_replay_state() {
    return replay_state;
}

const char* get_replay_player_name(PlayerID i) {
    return (i < 0 || i >= SDL_arraysize(replay_names)) ? NULL : replay_names[i];
}

Uint32 get_replay_checksum() {
    return last_checksum;
}
