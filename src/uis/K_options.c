#include <SDL3/SDL_platform_defines.h>

#include "K_audio.h"
#include "K_cmd.h"
#include "K_config.h"
#include "K_input.h"
#include "K_interface.h"
#include "K_net.h"
#include "K_string.h"
#include "K_tick.h"
#include "K_video.h"

#include "uis/K_message.h"

enum {
    MEN_NULL,

    MEN_MAIN,
    MEN_CONTROLS,
    MEN_GAMEPLAY,
    MEN_VIDEO,
    MEN_AUDIO,
    MEN_NETWORK,
    MEN_REPLAYS,

    MEN_SIZE,
};

static Bool tickrate_disabled();
static const char *fmt_language(size_t), *fmt_name(size_t), *fmt_server(size_t), *fmt_show_user_messages(size_t),
    *fmt_resolution(size_t), *fmt_fullscreen(size_t), *fmt_vsync(size_t), *fmt_master_volume(size_t),
    *fmt_sound_volume(size_t), *fmt_music_volume(size_t), *fmt_audio_in_background(size_t), *fmt_input_delay(size_t),
    *fmt_device(size_t), *fmt_up(size_t), *fmt_left(size_t), *fmt_down(size_t), *fmt_right(size_t), *fmt_jump(size_t),
    *fmt_run(size_t), *fmt_fire(size_t), *fmt_chat(size_t), *fmt_record_replay(size_t), *fmt_framerate(size_t),
    *fmt_texture_filter(size_t), *fmt_extra_effects(size_t), *fmt_reduce_colors(size_t), *fmt_xscroll(size_t),
    *fmt_tickrate(size_t), *fmt_always_run(size_t), *fmt_record_names(size_t), *fmt_record_chat(size_t);
static void submit_name(Bool), language_cycle(Sint8), submit_server(Bool), show_user_messages_cycle(Sint8),
    resolution_cycle(Sint8), fullscreen_cycle(Sint8), master_volume_cycle(Sint8), sound_volume_cycle(Sint8),
    music_volume_cycle(Sint8), audio_in_background_cycle(Sint8), vsync_cycle(Sint8), input_delay_cycle(Sint8),
    up_option(), left_option(), down_option(), right_option(), jump_option(), run_option(), fire_option(),
    chat_option(), record_replay_option(), framerate_cycle(Sint8), texture_filter_cycle(Sint8),
    extra_effects_cycle(Sint8), reduce_colors_cycle(Sint8), xscroll_cycle(Sint8), tickrate_cycle(Sint8),
    always_run_cycle(Sint8), record_names_cycle(Sint8), record_chat_cycle(Sint8);

static Option MAIN_OPTIONS[] = {
    {.fmt = fmt_name, OPTION_PROMPT(CLIENT.name), .submit = submit_name},
    {.fmt = fmt_language, .cycle = language_cycle},
    {},
    {.name = "option.controls", .menu = MEN_CONTROLS},
    {.name = "option.gameplay", .menu = MEN_GAMEPLAY},
    {.name = "option.video", .menu = MEN_VIDEO},
    {.name = "option.audio", .menu = MEN_AUDIO},
    {.name = "option.network", .menu = MEN_NETWORK},
    {.name = "option.replays", .menu = MEN_REPLAYS},
#ifndef SDL_PLATFORM_EMSCRIPTEN
    {},
    {.name = "option.open_user_folder", .callback = open_user_folder},
#endif
};

static Option CONTROLS_OPTIONS[] = {
    {.fmt = fmt_device, .disabled = always_disabled},
    {.fmt = fmt_up, .callback = up_option},
    {.fmt = fmt_left, .callback = left_option},
    {.fmt = fmt_down, .callback = down_option},
    {.fmt = fmt_right, .callback = right_option},
    {.fmt = fmt_jump, .callback = jump_option},
    {.fmt = fmt_run, .callback = run_option},
    {.fmt = fmt_fire, .callback = fire_option},
    {},
    {.fmt = fmt_chat, .callback = chat_option},
    {.fmt = fmt_record_replay, .callback = record_replay_option},
};

static Option GAMEPLAY_OPTIONS[] = {
    {.fmt = fmt_xscroll, .cycle = xscroll_cycle},
    {.fmt = fmt_tickrate, .cycle = tickrate_cycle, .disabled = tickrate_disabled},
    {.fmt = fmt_always_run, .cycle = always_run_cycle},
};

static Option VIDEO_OPTIONS[] = {
    {.fmt = fmt_resolution, .cycle = resolution_cycle},
#ifndef SDL_PLATFORM_EMSCRIPTEN
    {.fmt = fmt_framerate, .cycle = framerate_cycle},
    {.fmt = fmt_fullscreen, .cycle = fullscreen_cycle},
    {.fmt = fmt_vsync, .cycle = vsync_cycle},
#endif
    {},
    {.fmt = fmt_texture_filter, .cycle = texture_filter_cycle},
    {.fmt = fmt_extra_effects, .cycle = extra_effects_cycle},
    {.fmt = fmt_reduce_colors, .cycle = reduce_colors_cycle},
};

static Option AUDIO_OPTIONS[] = {
    {.fmt = fmt_master_volume, .cycle = master_volume_cycle},
    {.fmt = fmt_sound_volume, .cycle = sound_volume_cycle},
    {.fmt = fmt_music_volume, .cycle = music_volume_cycle},
    {},
    {.fmt = fmt_audio_in_background, .cycle = audio_in_background_cycle},
};

static Option NETWORK_OPTIONS[] = {
    {.fmt = fmt_input_delay, .cycle = input_delay_cycle},
    {.fmt = fmt_show_user_messages, .cycle = show_user_messages_cycle},
    {},
    {.fmt = fmt_server, OPTION_PROMPT(CLIENT.server), .submit = submit_server},
};

static Option REPLAYS_OPTIONS[] = {
    {.fmt = fmt_record_names, .cycle = record_names_cycle},
    {.fmt = fmt_record_chat,  .cycle = record_chat_cycle },
};

static Menu MENUS[MEN_SIZE] = {
    [MEN_MAIN] = {.name = "option.options",  MENU_OPTIONS(MAIN_OPTIONS)    },
    [MEN_CONTROLS] = {.name = "option.controls", MENU_OPTIONS(CONTROLS_OPTIONS)},
    [MEN_GAMEPLAY] = {.name = "option.gameplay", MENU_OPTIONS(GAMEPLAY_OPTIONS)},
    [MEN_VIDEO] = {.name = "option.video",    MENU_OPTIONS(VIDEO_OPTIONS)   },
    [MEN_AUDIO] = {.name = "option.audio",    MENU_OPTIONS(AUDIO_OPTIONS)   },
    [MEN_NETWORK] = {.name = "option.network",  MENU_OPTIONS(NETWORK_OPTIONS) },
    [MEN_REPLAYS] = {.name = "option.replays",  MENU_OPTIONS(REPLAYS_OPTIONS) },
};

static Catalog CATALOG = {.current = MEN_MAIN, CATALOG_MENUS(MENUS)};

// =======
// OPTIONS
// =======

static const char* fmt_name(size_t idx) {
    (void)idx;

    return fmt("%s: %s%s", LFMT("option.name"), CLIENT.name, caret(typing_what() == CLIENT.name));
}

static void submit_name(Bool confirmed) {
    (void)confirmed;

    if (CLIENT.name[0] == '\0')
        SDL_strlcpy(CLIENT.name, DEFAULT_NAME, sizeof(CLIENT.name));
    update_peer_data();
}

static const char* fmt_language(size_t idx) {
    (void)idx;

    return fmt("%s: %s (%s)", LFMT("option.language"), LFMT(fmt("language.%s", CLIENT.language)), CLIENT.language);
}

static void language_cycle(Sint8 cycle) {
    const char* lstr = (cycle > 0) ? next_language_from(CLIENT.language)
                                   : ((cycle < 0) ? last_language_from(CLIENT.language) : NULL);
    SDL_strlcpy(CLIENT.language, (lstr == NULL) ? DEFAULT_LANGUAGE : lstr, sizeof(CLIENT.language));
    apply_language(CLIENT.language);
}

static const char* fmt_xscroll(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.xscroll"), LFMT(CLIENT.xscroll ? "value.on" : "value.off"));
}

static void saw_xscroll_notice() {
    CLIENT.seen_xscroll_notice = TRUE;
}

static void xscroll_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.xscroll = !CLIENT.xscroll;
    update_peer_data();

    if (CLIENT.seen_xscroll_notice || get_screen() != SCR_GAME)
        return;

    UI* message = create_ui(UI_MESSAGE, topui());
    if (message == NULL)
        return;
    UIMessageData* userdata = message->userdata;
    userdata->title = "message.notice";
    userdata->text = "message.xscroll_notice";
    userdata->cancel = saw_xscroll_notice;
}

static Bool tickrate_disabled() {
    return is_connected() && is_client();
}

static const char* fmt_tickrate(size_t idx) {
    (void)idx;

    return fmt("%s: %gx", LFMT("option.tickrate"), (float)get_tickrate() / (float)DEFAULT_TICKRATE);
}

static void tickrate_cycle(Sint8 cycle) {
    (void)cycle;

    set_tickrate((get_tickrate() == DEFAULT_TICKRATE) ? MAX_TICKRATE : DEFAULT_TICKRATE);
    update_lobby_data();
}

static const char* fmt_always_run(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.always_run"), LFMT(CLIENT.always_run ? "value.yes" : "value.no"));
}

static void always_run_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.always_run = !CLIENT.always_run;
}

static const char* fmt_server(size_t idx) {
    (void)idx;

    return (typing_what() == CLIENT.server) ? fmt("%s:\n%s%s", LFMT("option.server"), CLIENT.server, caret(TRUE))
                                            : LFMT("option.change_server");
}

static void submit_server(Bool confirmed) {
    (void)confirmed;

    set_hostname(CLIENT.server);
}

static const char* fmt_show_user_messages(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.show_user_messages"), LFMT(CLIENT.show_user_messages ? "value.yes" : "value.no"));
}

static void show_user_messages_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.show_user_messages = !CLIENT.show_user_messages;
}

static const char* fmt_device(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.device"), input_device());
}

#define KEYBIND_OPTION(name, kb)                                                                                       \
    static const char* fmt_##name(size_t idx) {                                                                        \
        (void)idx;                                                                                                     \
                                                                                                                       \
        return fmt("%s: %s", LFMT("bind." #name), (scanning_what() == (kb)) ? LFMT("value.scanning") : kb_label(kb));  \
    }                                                                                                                  \
                                                                                                                       \
    static void name##_option() {                                                                                      \
        start_scanning(kb);                                                                                            \
    }

KEYBIND_OPTION(up, KB_UP);
KEYBIND_OPTION(left, KB_LEFT);
KEYBIND_OPTION(down, KB_DOWN);
KEYBIND_OPTION(right, KB_RIGHT);
KEYBIND_OPTION(jump, KB_JUMP);
KEYBIND_OPTION(run, KB_RUN);
KEYBIND_OPTION(fire, KB_FIRE);
KEYBIND_OPTION(chat, KB_CHAT);
KEYBIND_OPTION(record_replay, KB_RECORD_REPLAY);

#undef KEYBIND_OPTION

static const char* fmt_resolution(size_t idx) {
    (void)idx;

    int width = 0, height = 0;
    get_resolution(&width, &height);
    return fmt("%s: %ix%i", LFMT("option.resolution"), width, height);
}

static void resolution_cycle(Sint8 cycle) {
    int width = 0, height = 0;
    get_resolution(&width, &height);

    const float sx = (float)width / (float)SCREEN_WIDTH;
    const float sy = (float)height / (float)SCREEN_HEIGHT;
    const float scale = SDL_max(sx, sy);

    if (cycle > 0) {
        if (scale < 1.25f)
            set_resolution(SCREEN_WIDTH + HALF_SCREEN_WIDTH, SCREEN_HEIGHT + HALF_SCREEN_HEIGHT, TRUE);
        else if (scale >= 1.25f && scale < 1.75f)
            set_resolution(SCREEN_WIDTH * 2, SCREEN_HEIGHT * 2, TRUE);
        else if (scale >= 1.75f)
            set_resolution(SCREEN_WIDTH, SCREEN_HEIGHT, TRUE);
    } else if (cycle < 0) {
        if (scale < 1.25f)
            set_resolution(SCREEN_WIDTH * 2, SCREEN_HEIGHT * 2, TRUE);
        else if (scale >= 1.25f && scale < 1.75f)
            set_resolution(SCREEN_WIDTH, SCREEN_HEIGHT, TRUE);
        else if (scale >= 1.75f)
            set_resolution(SCREEN_WIDTH + HALF_SCREEN_WIDTH, SCREEN_HEIGHT + HALF_SCREEN_HEIGHT, TRUE);
    }
}

static const char* fmt_fullscreen(size_t idx) {
    (void)idx;
    return fmt("%s: %s", LFMT("option.fullscreen"), LFMT(get_fullscreen() ? "value.on" : "value.off"));
}

static void fullscreen_cycle(Sint8 cycle) {
    (void)cycle;

    set_fullscreen(!get_fullscreen());
}

static const char* fmt_vsync(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.vsync"), LFMT(get_vsync() ? "value.on" : "value.off"));
}

static void vsync_cycle(Sint8 cycle) {
    (void)cycle;

    set_vsync(!get_vsync());
}

static const char* fmt_master_volume(size_t idx) {
    (void)idx;

    return fmt("%s: %u%%", LFMT("option.master_volume"), (Uint8)(get_volume() * 100.f));
}

static void master_volume_cycle(Sint8 cycle) {
    Sint32 percent = (Sint32)(get_volume() * 100.f) + (5 * cycle);
    if (percent > 100)
        percent = 0;
    else if (percent < 0)
        percent = 100;

    set_volume((float)percent / 100.f);
}

static const char* fmt_sound_volume(size_t idx) {
    (void)idx;

    return fmt("%s: %u%%", LFMT("option.sound_volume"), (Uint8)(get_sound_volume() * 100.f));
}

static void sound_volume_cycle(Sint8 cycle) {
    Sint32 percent = (Sint32)(get_sound_volume() * 100.f) + (5 * cycle);
    if (percent > 100)
        percent = 0;
    else if (percent < 0)
        percent = 100;

    set_sound_volume((float)percent / 100.f);
}

static const char* fmt_music_volume(size_t idx) {
    (void)idx;

    return fmt("%s: %u%%", LFMT("option.music_volume"), (Uint8)(get_music_volume() * 100.f));
}

static void music_volume_cycle(Sint8 cycle) {
    Sint32 percent = (Sint32)(get_music_volume() * 100.f) + (5 * cycle);
    if (percent > 100)
        percent = 0;
    else if (percent < 0)
        percent = 100;

    set_music_volume((float)percent / 100.f);
}

static const char* fmt_audio_in_background(size_t idx) {
    (void)idx;

    return fmt(
        "%s: %s", LFMT("option.audio_in_background"), LFMT(CLIENT.audio_in_background ? "value.on" : "value.off"));
}

static void audio_in_background_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.audio_in_background = !CLIENT.audio_in_background;
}

static const char* fmt_input_delay(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.input_delay"),
        LFMT((CLIENT.input_delay == 1) ? "value.frame" : "value.frames", 'u', CLIENT.input_delay));
}

static void input_delay_cycle(Sint8 cycle) {
    if (cycle > 0) {
        CLIENT.input_delay = (CLIENT.input_delay + 1) % (MAX_INPUT_DELAY + 1);
    } else if (cycle < 0) {
        if (CLIENT.input_delay <= 0)
            CLIENT.input_delay = MAX_INPUT_DELAY;
        else
            --CLIENT.input_delay;
    }
}

static const char* fmt_framerate(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.framerate"),
        (get_target_framerate() <= 0.f) ? fmt("%s (%s)", LFMT("value.auto"), LFMT("value.fps", 'f', get_framerate()))
                                        : LFMT("value.fps", 'f', get_target_framerate()));
}

static void framerate_cycle(Sint8 cycle) {
    static const float ranges[] = {0.f, 50.f, 60.f, 75.f, 120.f, 144.f, 165.f, 180.f, 240.f, 360.f, 480.f};
    const size_t len = SDL_arraysize(ranges);

    const float fps = get_target_framerate();
    if (cycle >= 0) {
        for (int i = 0; i < len; i++) {
            if (fps < (ranges[i] - 0.01f)) {
                set_target_framerate(ranges[i]);
                return;
            }
        }
        set_target_framerate(ranges[0]);
    } else {
        for (int i = (int)len - 2; i >= 0; i--) {
            if (fps > (ranges[i] + 0.01f)) {
                set_target_framerate(ranges[i]);
                return;
            }
        }
        set_target_framerate(ranges[len - 1]);
    }
}

static const char* fmt_texture_filter(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.texture_filter"), LFMT(CLIENT.texture_filter ? "value.linear" : "value.nearest"));
}

static void texture_filter_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.texture_filter = !CLIENT.texture_filter;
}

static const char* fmt_extra_effects(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.extra_effects"), LFMT(CLIENT.extra_effects ? "value.on" : "value.off"));
}

static void extra_effects_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.extra_effects = !CLIENT.extra_effects;
}

static const char* fmt_reduce_colors(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.reduce_colors"), LFMT(CLIENT.reduce_colors ? "value.yes" : "value.no"));
}

static void reduce_colors_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.reduce_colors = !CLIENT.reduce_colors;
}

static const char* fmt_record_names(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.record_names"), LFMT(CLIENT.record_names ? "value.yes" : "value.no"));
}

static void record_names_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.record_names = !CLIENT.record_names;
}

static const char* fmt_record_chat(size_t idx) {
    (void)idx;

    return fmt("%s: %s", LFMT("option.record_chat"), LFMT(CLIENT.record_chat ? "value.yes" : "value.no"));
}

static void record_chat_cycle(Sint8 cycle) {
    (void)cycle;

    CLIENT.record_chat = !CLIENT.record_chat;
}

// ==
// UI
// ==

static void create(UI* ui) {
    ui->flags |= UIF_BLOCK;
}

static void tick(UI* ui) {
    if (!tick_catalog(&CATALOG, ui))
        ui->flags |= UIF_DESTROY;
}

static void draw(const UI* ui) {
    (void)ui;

    if (get_screen() != SCR_MENU) {
        batch_reset();
        batch_pos(B_F3_XY(-1000.f, -1000.f));
        batch_color(B_U4(0, 0, 0, 128));
        batch_rectangle(NULL, B_F2_S(3000.f));
    }

    draw_catalog(&CATALOG);
}

static void cleanup(UI* ui) {
    (void)ui;

    save_config();
}

const UITable TAB_OPTIONS = {
    .create = create,
    .tick = tick,
    .draw = draw,
    .cleanup = cleanup,
};
