#include <SDL3/SDL_time.h>

#include "K_chat.h"
#include "K_cmake.h"
#include "K_cmd.h"
#include "K_log.h"
#include "K_net.h"
#include "K_replay.h"
#include "K_video.h"

static ReplayState replay_state = RPS_NONE;

static const char* replay_names[MAX_PLAYERS] = {NULL};
static SDL_IOStream *chat_chunk = NULL, *game_chunk = NULL;
static Sint64 game_chunk_offset = 0;

static GameInput last_input[MAX_PLAYERS] = {0};
static Uint32 last_checksum = 0;

static SDL_IOStream* chunk_to_stream(SDL_IOStream* from) {
    if (from == NULL)
        return NULL;

    Sint64 tell = 0;
    SDL_ReadS64LE(from, &tell);
    if (tell <= 0)
        return NULL;

    SDL_IOStream* io = SDL_IOFromDynamicMem();
    if (io == NULL)
        return NULL;

    Uint8 byte = 0;
    while (tell-- > 0) {
        SDL_ReadU8(from, &byte);
        SDL_WriteU8(io, byte);
    }

    SDL_SeekIO(io, 0, SDL_IO_SEEK_SET);
    return io;
}

static void stream_to_chunk(SDL_IOStream* from, SDL_IOStream* to) {
    if (to == NULL)
        return;

    if (from == NULL) {
        SDL_WriteS64LE(to, 0);
        return;
    }

    Sint64 tell = SDL_TellIO(from);
    SDL_WriteS64LE(to, tell);
    if (tell <= 0)
        return;

    SDL_SeekIO(from, 0, SDL_IO_SEEK_SET);

    Uint8 byte = 0;
    while (tell-- > 0) {
        SDL_ReadU8(from, &byte);
        SDL_WriteU8(to, byte);
    }
}

void load_replay(const char* file) {
    end_replay();

    size_t bsize = 0;
    void* buffer = load_user_file(file, &bsize);
    if (buffer == NULL)
        return;

    SDL_IOStream* io = SDL_IOFromConstMem(buffer, bsize);
    if (io == NULL) {
        SDL_free(buffer);
        return;
    }

    SDL_PropertiesID props = SDL_GetIOProperties(io);
    if (props <= 0) {
        SDL_CloseIO(io);
        SDL_free(buffer);
        return;
    }

    SDL_SetPointerProperty(props, SDL_PROP_IOSTREAM_MEMORY_FREE_FUNC_POINTER, SDL_free);

    char header[sizeof(REPLAY_HEADER)] = "";
    SDL_ReadIO(io, header, sizeof(header));
    if (SDL_strncmp(header, REPLAY_HEADER, sizeof(header)) != 0) {
        SDL_CloseIO(io);
        return;
    }

    char version[sizeof(GAME_VERSION)] = "";
    SDL_ReadIO(io, version, sizeof(version));
    if (SDL_strncmp(version, GAME_VERSION, sizeof(version)) != 0) {
        SDL_CloseIO(io);
        return;
    }

    Uint64 num_mods = 0;
    SDL_ReadU64LE(io, &num_mods);
    for (Uint64 i = 0; i < num_mods;) {
        Sint8 byte = '\0';
        SDL_ReadS8(io, &byte);
        if (byte == '\0')
            ++i;
    }

    Uint32 hash = 0;
    SDL_ReadU32LE(io, &hash);
    if (hash != get_game_hash()) {
        SDL_CloseIO(io);
        return;
    }

    PlayerID num_names = 0;
    SDL_ReadS8(io, &num_names);
    for (PlayerID i = 0; i < num_names; i++) {
        char name[sizeof(CLIENT.name)] = "";
        size_t pos = 0;

        while (TRUE) {
            Sint8 byte = '\0';
            SDL_ReadS8(io, &byte);
            if (byte == '\0')
                break;

            if (pos < (sizeof(name) - 1))
                name[pos++] = byte;
        };

        if (name[0] != '\0' && i < SDL_arraysize(replay_names))
            replay_names[i] = SDL_strndup(name, sizeof(name));
    }

    chat_chunk = chunk_to_stream(io);

    game_chunk = chunk_to_stream(io);
    if (game_chunk == NULL) {
        end_replay();
        SDL_CloseIO(io);
        return;
    }

    // TODO: Assign view player
    PlayerID view_player = NULL_PLAYER;
    SDL_ReadS8(game_chunk, &view_player);

    GameContext ctx = empty_game_context();
    SDL_ReadU64LE(game_chunk, &ctx.level);
    SDL_ReadU64LE(game_chunk, &ctx.seed);
    SDL_ReadU16LE(game_chunk, &ctx.flags);
    SDL_ReadS16LE(game_chunk, &ctx.checkpoint);
    SDL_ReadS8(game_chunk, &ctx.num_players);
    for (PlayerID i = 0; i < ctx.num_players; i++) {
        SDL_ReadU8(game_chunk, &ctx.players[i].xscroll);
        SDL_ReadU8(game_chunk, &ctx.players[i].character);
        SDL_ReadU8(game_chunk, &ctx.players[i].powerup);
        SDL_ReadS32LE(game_chunk, &ctx.players[i].lives);
        SDL_ReadU8(game_chunk, &ctx.players[i].coins);
        SDL_ReadU32LE(game_chunk, &ctx.players[i].score);
    }

    SDL_CloseIO(io);

    INFO("Starting replay: %s", file);
    replay_state = RPS_PLAYING;
    jump_to_game(&ctx, TRUE);
    return;
}

void start_replay() {
    if (!CLIENT.record_replay || replay_state != RPS_NONE)
        return;

    end_replay();

    chat_chunk = SDL_IOFromDynamicMem();
    game_chunk = SDL_IOFromDynamicMem();
    if (chat_chunk == NULL || game_chunk == NULL) {
        SDL_CloseIO(chat_chunk);
        chat_chunk = NULL;
        SDL_CloseIO(game_chunk);
        game_chunk = NULL;

        WTF("Failed to allocate replay chunks");
        return;
    }

    const GameContext* ctx = gamecontext();
    if (CLIENT.record_names) {
        if (is_connected()) {
            for (PlayerID i = 0; i < ctx->num_players; i++) {
                const char* name = get_peer_name(player_to_peer(i));
                replay_names[i] = SDL_strdup((name == NULL) ? fmt("P%i", i + 1) : name);
            }
        } else {
            for (PlayerID i = 0; i < ctx->num_players; i++)
                replay_names[i] = SDL_strndup(CLIENT.name, sizeof(CLIENT.name));
        }
    } else {
        for (PlayerID i = 0; i < ctx->num_players; i++)
            replay_names[i] = SDL_strdup(fmt("P%i", i + 1));
    }

    SDL_WriteS8(game_chunk, viewplayer());

    SDL_WriteU64LE(game_chunk, ctx->level);
    SDL_WriteU64LE(game_chunk, ctx->seed);
    SDL_WriteU16LE(game_chunk, ctx->flags);
    SDL_WriteS16LE(game_chunk, ctx->checkpoint);
    SDL_WriteS8(game_chunk, ctx->num_players);
    for (PlayerID i = 0; i < ctx->num_players; i++) {
        SDL_WriteU8(game_chunk, ctx->players[i].xscroll);
        SDL_WriteU8(game_chunk, ctx->players[i].character);
        SDL_WriteU8(game_chunk, ctx->players[i].powerup);
        SDL_WriteS32LE(game_chunk, ctx->players[i].lives);
        SDL_WriteU8(game_chunk, ctx->players[i].coins);
        SDL_WriteU32LE(game_chunk, ctx->players[i].score);
    }

    game_chunk_offset = SDL_TellIO(game_chunk);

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
        SDL_WriteIO(io, GAME_VERSION, sizeof(GAME_VERSION));

        // TODO: Write used mods
        SDL_WriteU64LE(io, 0);

        SDL_WriteU32LE(io, get_game_hash());

        const PlayerID num_players = gamecontext()->num_players;
        SDL_WriteS8(io, num_players);
        for (PlayerID i = 0; i < num_players; i++) {
            if (replay_names[i] != NULL)
                SDL_WriteIO(io, replay_names[i], SDL_strlen(replay_names[i]));
            SDL_WriteS8(io, '\0');
        }

        stream_to_chunk(chat_chunk, io);
        stream_to_chunk(game_chunk, io);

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

    SDL_CloseIO(chat_chunk);
    chat_chunk = NULL;
    SDL_CloseIO(game_chunk);
    game_chunk = NULL;

    replay_state = RPS_NONE;

    SDL_zeroa(last_input);
    last_checksum = 0;
}

const GameInput* read_replay() {
    if (!CLIENT.show_user_messages || chat_chunk == NULL || SDL_TellIO(chat_chunk) >= SDL_GetIOSize(chat_chunk))
        goto skip_chat;

    Sint64 chat_frame = 0;
    while (SDL_ReadS64LE(chat_chunk, &chat_frame)) {
        if (gamestate()->time < chat_frame) {
            SDL_SeekIO(chat_chunk, -(Sint64)sizeof(Sint64), SDL_IO_SEEK_CUR);
            break;
        }

        PlayerID pid = NULL_PLAYER;
        SDL_ReadS8(chat_chunk, &pid);

        char message[CHAT_STRING_MAX] = "";
        size_t pos = 0;
        while (TRUE) {
            Sint8 byte = '\0';
            SDL_ReadS8(chat_chunk, &byte);
            if (pos < (sizeof(message) - 1))
                message[pos++] = byte;

            if (byte == '\0')
                break;
        }

        if (pid >= 0 && pid < gamecontext()->num_players && message[0] != '\0')
            chat_message(fmt("%s: %.*s", get_player_name(pid), sizeof(message), message), B_U4_RGB(200, 200, 255));
    }

skip_chat:
    if (SDL_TellIO(game_chunk) >= SDL_GetIOSize(game_chunk))
        return NULL;

    for (PlayerID i = 0, n = gamecontext()->num_players; i < n; i++)
        SDL_ReadU8(game_chunk, &last_input[i]);
    SDL_ReadU32LE(game_chunk, &last_checksum);

    return last_input;
}

void write_replay(Sint64 frame, const GameInput* inputs, Uint32 checksum) {
    if (frame < 0)
        return;

    const PlayerID num_players = gamecontext()->num_players;

    SDL_SeekIO(game_chunk,
        game_chunk_offset + (frame * ((num_players * (Sint64)sizeof(GameInput)) + (Sint64)sizeof(Uint32))),
        SDL_IO_SEEK_SET);

    for (PlayerID i = 0; i < num_players; i++)
        SDL_WriteU8(game_chunk, inputs[i]);
    SDL_WriteU32LE(game_chunk, checksum);
}

void write_replay_chat(PlayerID pid, const char* str, size_t len) {
    if (pid < 0 || pid >= gamecontext()->num_players || str == NULL || len <= 0)
        return;

    SDL_WriteS64LE(chat_chunk, (Sint64)gamestate()->time);
    SDL_WriteS8(chat_chunk, pid);
    SDL_WriteIO(chat_chunk, str, SDL_strnlen(str, len));
    SDL_WriteS8(chat_chunk, '\0');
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
