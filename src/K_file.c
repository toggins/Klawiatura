#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_platform_defines.h>

#include "K_cmake.h"
#include "K_file.h"
#include "K_levels.h"
#include "K_log.h"
#include "K_net.h"
#include "K_string.h"

typedef struct Mod {
    const char *name, *path;
} Mod;

static const char *base_path = NULL, *data_path = NULL, *user_path = NULL;

static Mod* mods = NULL;

static void clear_mods() {
    for (size_t i = 0, n = TinyDLength(mods); i < n; i++) {
        Mod* mod = &mods[i];
        SDL_free((void*)mod->name);
        SDL_free((void*)mod->path);
    }

    FreeTinyD(mods);
    mods = NULL;
}

static int qsort_callback(const void* a, const void* b) {
    return SDL_strcmp(*(char**)a, *(char**)b);
}

static void rediscover_mods_pro() {
    clear_mods();

    INFO("Discovering mods");

    int count = 0;
    char** files = SDL_GlobDirectory(data_path, "*", 0, &count);
    if (files != NULL) {
        SDL_qsort((void*)files, count, sizeof(*files), qsort_callback);
        for (int i = 0; i < count; i++) {
            const char* file = files[i];
            const char* path = fmt("%s%s/", data_path, file);

            SDL_PathInfo pinfo = {0};
            SDL_GetPathInfo(path, &pinfo);
            if (pinfo.type != SDL_PATHTYPE_DIRECTORY)
                continue;

            Mod mod = {0};

            mod.name = SDL_strdup(file);
            EXPECT(mod.name, "Failed to allocate mod \"%s\" name", file);

            mod.path = SDL_strdup(path);
            EXPECT(mod.path, "Failed to allocate mod \"%s\" path", file);

            if (mods == NULL)
                mods = MakeTinyDPro(1, sizeof(*mods));
            mods = TinyDPush(mods, &mod);

            INFO("%i. %s", i + 1, file);
        }

        SDL_free((void*)files);
    }
}

void file_init(const char* dpath) {
    base_path = SDL_GetBasePath();
    EXPECT(base_path, "Failed to get base path: %s", SDL_GetError());

    if (dpath == NULL)
        dpath = fmt("%sdata/", base_path);
    data_path = SDL_strdup((dpath[SDL_strlen(dpath) - 1] == '/') ? dpath : fmt("%s/", dpath));
    EXPECT(data_path, "Failed to allocate data path");

    user_path = SDL_GetPrefPath("toggins", GAME_NAME);
    EXPECT(user_path, "Failed to get user path: %s", SDL_GetError());

    rediscover_mods();
}

void file_teardown() {
    clear_mods();

    SDL_free((void*)data_path);
    SDL_free((void*)user_path);
}

void rediscover_mods() {
    rediscover_mods_pro();
    rediscover_levels();
    rediscover_worlds();
    recalculate_game_hash();
    update_net_game_id();
}

size_t get_num_mods() {
    return TinyDLength(mods);
}

const char* get_mod(size_t idx) {
    return (idx < 0 || idx >= get_num_mods()) ? NULL : mods[idx].name;
}

void open_data_folder() {
#ifdef SDL_PLATFORM_EMSCRIPTEN
    WARN("Not implemented for Emscripten");
#else
    SDL_OpenURL(fmt("file:///%s", data_path));
#endif
}

void open_user_folder() {
#ifdef SDL_PLATFORM_EMSCRIPTEN
    WARN("Not implemented for Emscripten");
#else
    SDL_OpenURL(fmt("file:///%s", user_path));
#endif
}

static void* load_file(const char* path, const char* pattern, size_t* size) {
    char** files = SDL_GlobDirectory(path, pattern, 0, NULL);
    if (files == NULL)
        return NULL;

    void* buffer = NULL;
    if (files[0] != NULL) {
        const char* filename = fmt("%s%s", path, files[0]);
        buffer = SDL_LoadFile(filename, size);
        if (buffer == NULL)
            WTF("Failed to load file \"%s\": %s", filename, SDL_GetError());
    }
    SDL_free((void*)files);

    return buffer;
}

static SDL_IOStream* stream_file(const char* path, const char* pattern, Bool write, const char* ignore_ext) {
    int count = 0;
    char** files = SDL_GlobDirectory(path, pattern, 0, &count);
    if (files == NULL)
        return NULL;

    SDL_IOStream* io = NULL;
    for (int i = 0; i < count; i++) {
        if (ignore_ext != NULL) {
            const char* ext = SDL_strrchr(files[i], '.');
            if (ext != NULL && SDL_strcmp(ext, ignore_ext) == 0)
                continue;
        }

        const char* filename = fmt("%s%s", path, files[i]);
        io = SDL_IOFromFile(filename, write ? "wb" : "rb");
        if (io == NULL)
            WTF("Failed to stream file \"%s\": %s", filename, SDL_GetError());

        break;
    }
    SDL_free((void*)files);

    return io;
}

static void* json_malloc(void* ctx, size_t size) {
    (void)ctx;

    return (size <= 0) ? NULL : SDL_malloc(size);
}

static void* json_realloc(void* ctx, void* ptr, size_t old_size, size_t size) {
    (void)ctx;
    (void)old_size;

    if (size <= 0) {
        SDL_free(ptr);
        return NULL;
    }

    return SDL_realloc(ptr, size);
}

static void json_free(void* ctx, void* ptr) {
    (void)ctx;

    SDL_free(ptr);
}

static const yyjson_alc* json_allocator = &(yyjson_alc){
    .malloc = json_malloc,
    .realloc = json_realloc,
    .free = json_free,
};

static yyjson_doc* load_json(const char* path, const char* pattern) {
    char** files = SDL_GlobDirectory(path, pattern, 0, NULL);
    if (files == NULL)
        return NULL;

    yyjson_doc* json = NULL;
    if (files[0] != NULL) {
        const char* filename = fmt("%s%s", path, files[0]);

        size_t size = 0;
        char* buffer = SDL_LoadFile(filename, &size);

        yyjson_read_err error = {0};
        json = yyjson_read_opts(buffer, size, JSON_READ_FLAGS, json_allocator, &error);
        SDL_free(buffer);

        if (json == NULL)
            WTF("Failed to load JSON from file \"%s\": %s", filename, error.msg);
    }
    SDL_free((void*)files);

    return json;
}

yyjson_doc* read_json(const char* str, size_t len, const char** err) {
    yyjson_read_err error = {0};
    yyjson_doc* json = yyjson_read_opts((char*)str, len, JSON_READ_FLAGS, json_allocator, &error);
    if (json == NULL) {
        if (err != NULL)
            *err = error.msg;
        WTF("Failed to read JSON: %s", error.msg);
    }

    return json;
}

yyjson_mut_doc* create_json() {
    return yyjson_mut_doc_new(json_allocator);
}

char* write_json(const yyjson_mut_doc* json, Bool pretty, size_t* size, const char** err) {
    yyjson_write_err error = {0};
    char* buffer = yyjson_mut_write_opts(
        json, YYJSON_WRITE_NEWLINE_AT_END | (pretty * YYJSON_WRITE_PRETTY), json_allocator, size, &error);
    if (buffer == NULL) {
        if (err != NULL)
            *err = error.msg;
        WTF("Failed to write JSON: %s", error.msg);
    }

    return buffer;
}

const char* get_base_path() {
    return base_path;
}

void* load_data_file(const char* filename, size_t* size) {
    size_t i = TinyDLength(mods);
    while (i-- > 0) {
        void* buffer = load_file(mods[i].path, filename, size);
        if (buffer != NULL)
            return buffer;
    }

    return NULL;
}

SDL_IOStream* stream_data_file(const char* filename, const char* ignore_ext) {
    size_t i = TinyDLength(mods);
    while (i-- > 0) {
        SDL_IOStream* io = stream_file(mods[i].path, filename, FALSE, ignore_ext);
        if (io != NULL)
            return io;
    }

    return NULL;
}

yyjson_doc* load_data_json(const char* filename) {
    size_t i = TinyDLength(mods);
    while (i-- > 0) {
        yyjson_doc* json = load_json(mods[i].path, filename);
        if (json != NULL)
            return json;
    }

    return NULL;
}

void iterate_data_files(const char* pattern, Bool load_files,
    void (*callback)(const char* filename, const void* buffer, size_t size, void* userdata), void* userdata) {
    int count = 0;
    for (size_t i = 0, n = TinyDLength(mods); i < n; i++) {
        const Mod* mod = &mods[i];

        char** files = SDL_GlobDirectory(mod->path, pattern, 0, &count);
        if (files == NULL)
            continue;

        for (int i = 0; i < count; i++) {
            size_t size = 0;
            const void* buffer = load_files ? SDL_LoadFile(fmt("%s%s", mod->path, files[i]), &size) : NULL;
            callback(files[i], buffer, size, userdata);
            SDL_free((void*)buffer);
        }

        SDL_free((void*)files);
    }
}

void* load_user_file(const char* filename, size_t* size) {
    return load_file(user_path, filename, size);
}

SDL_IOStream* stream_user_file(const char* filename) {
    return stream_file(user_path, filename, FALSE, NULL);
}

yyjson_doc* load_user_json(const char* filename) {
    return load_json(user_path, filename);
}

void iterate_user_files(const char* pattern, Bool load_files,
    void (*callback)(const char* filename, const void* buffer, size_t size, void* userdata), void* userdata) {
    int count = 0;
    char** files = SDL_GlobDirectory(user_path, pattern, 0, &count);
    if (files == NULL)
        return;

    for (int i = 0; i < count; i++) {
        size_t size = 0;
        const void* buffer = load_files ? SDL_LoadFile(fmt("%s%s", user_path, files[i]), &size) : NULL;
        callback(files[i], buffer, size, userdata);
        SDL_free((void*)buffer);
    }

    SDL_free((void*)files);
}

Bool save_user_file(const char* filename, void* buffer, size_t size) {
    if (!SDL_SaveFile(fmt("%s%s", user_path, filename), buffer, size)) {
        WTF("Failed to save user file \"%s\": %s", filename, SDL_GetError());
        return FALSE;
    }

    return TRUE;
}

Bool save_user_stream(const char* filename, SDL_IOStream* io, size_t size) {
    void* buffer = SDL_calloc(1, size);
    if (buffer == NULL) {
        WTF("Failed to allocate memory for user file \"%s\"", filename);
        return FALSE;
    }

    const Sint64 tell = SDL_TellIO(io);
    SDL_SeekIO(io, 0, SDL_IO_SEEK_SET);
    SDL_ReadIO(io, buffer, size);
    SDL_SeekIO(io, tell, SDL_IO_SEEK_SET);

    const Bool success = save_user_file(filename, buffer, size);
    SDL_free(buffer);
    return success;
}

Bool save_user_folder(const char* foldername) {
    if (!SDL_CreateDirectory(fmt("%s%s", user_path, foldername))) {
        WTF("Failed to save user folder \"%s\": %s", foldername, SDL_GetError());
        return FALSE;
    }

    return TRUE;
}

// NOLINTBEGIN(misc-no-recursion)
const char* file_basename(const char* path) {
    const char* s = SDL_strrchr(path, '/');
    if (!s)
        s = SDL_strrchr(path, '\\');
    return s ? file_basename(s + 1) : path;
}
// NOLINTEND(misc-no-recursion)

const char* filename_no_ext(const char* path) {
    static char buf[256] = {0};
    SDL_strlcpy(buf, path, sizeof(buf));

    char* s = SDL_strrchr(buf, '.');
    if (s)
        *s = '\0';

    return buf;
}

/// Calculates the "game" hash for mod parity.
/// The hash is only affected by mods that contain worlds and levels, so resource packs are client-side.
///
/// Each world and level will have their own hash that is tested on load to prevent further desyncs.
void CALCULATE_GAME_HASH(Uint32* ptr) {
    Uint32 mid = 1;
    int count = 0;
    for (size_t i = 0, n = TinyDLength(mods); i < n; i++) {
        const Mod* mod = &mods[i];
        Uint32 subhash = 0;

        char** files = SDL_GlobDirectory(mod->path, "worlds/*", 0, &count);
        if (files != NULL) {
            if (count > 0) {
                for (int j = 0; j < count; j++) {
                    size_t len = 0;
                    Uint8* data = SDL_LoadFile(fmt("%s%s", mod->path, files[j]), &len);
                    for (size_t k = 0; k < len; k++)
                        subhash += data[k];
                    SDL_free(data);
                }

                *ptr += subhash * mid;
            }

            SDL_free((void*)files);
        }

        files = SDL_GlobDirectory(mod->path, "levels/*", 0, &count);
        if (files != NULL) {
            if (count > 0) {
                for (int j = 0; j < count; j++) {
                    size_t len = 0;
                    Uint8* data = SDL_LoadFile(fmt("%s%s", mod->path, files[j]), &len);
                    for (size_t k = 0; k < len; k++)
                        subhash += data[k];
                    SDL_free(data);
                }

                *ptr += subhash * mid;
            }

            SDL_free((void*)files);
        }

        if (subhash > 0)
            ++mid;
    }

    INFO("Game hash is %u", *ptr);
}
