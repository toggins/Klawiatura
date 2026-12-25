#include <SDL3/SDL_platform_defines.h>

#include "K_audio.h"
#include "K_chat.h"
#include "K_cmd.h"
#include "K_discord.h"
#include "K_input.h"
#include "K_interface.h"
#include "K_net.h"
#include "K_replay.h"
#include "K_string.h"
#include "K_tick.h"
#include "K_video.h"

#include "uis/K_message.h"

#define SCREEN_CALL(type, fn, ...)                                                                                     \
    do {                                                                                                               \
        if (SCREENS[(type)] != NULL && SCREENS[(type)]->fn != NULL)                                                    \
            SCREENS[(type)]->fn(__VA_ARGS__);                                                                          \
    } while (FALSE)

#define UI_CALL_STATIC(type, fn, ...)                                                                                  \
    do {                                                                                                               \
        if (UIS[(type)] != NULL && UIS[(type)]->fn != NULL)                                                            \
            UIS[(type)]->fn(__VA_ARGS__);                                                                              \
    } while (FALSE)

#define UI_CALL(ui, fn, ...)                                                                                           \
    do {                                                                                                               \
        if (UIS[(ui)->type] != NULL && UIS[(ui)->type]->fn != NULL)                                                    \
            UIS[(ui)->type]->fn((ui), ##__VA_ARGS__);                                                                  \
    } while (FALSE)

// `extern` in K_screens.c
const ScreenTable* SCREENS[SCR_SIZE] = {NULL};

static ScreenType current_screen = SCR_NULL, to_screen = SCR_NULL;

static Transition to_transition = {0};
static float to_transition_time = 0.f;

static void* to_secret = NULL;
static size_t to_secret_size = 0;

// `extern` in K_uis.c
const UITable* UIS[UI_SIZE] = {NULL};

static UI *root_ui = NULL, *top_ui = NULL;
static Uint8 cursor_frame = 0;

static Bool boot_state = FALSE;
static const char* boot_reason = NULL;

void interface_init() {
    extern void POPULATE_SCREENS_TABLE(), POPULATE_UIS_TABLE();
    POPULATE_SCREENS_TABLE();
    POPULATE_UIS_TABLE();

    for (PlayerCharacter i = 0; i < (PlayerCharacter)CHR_SIZE; i++)
        load_sprite_num(get_character_cursor(i), 12, AKL_ALWAYS);
    load_font("main", AKL_ALWAYS);
    load_font("header", AKL_ALWAYS);
    load_font("footer", AKL_ALWAYS);
    load_sound("ui/switch", AKL_ALWAYS);
    load_sound("ui/select", AKL_ALWAYS);
    load_sound("ui/toggle", AKL_ALWAYS);
    load_sound("ui/repeat", AKL_ALWAYS);
    load_sound("ui/error", AKL_ALWAYS);

    set_screen(SCR_LOGO, NULL, 0);
}

void interface_event(SDL_Event* event) {
    SCREEN_CALL(current_screen, event, event);
}

static const char* fmt_boot() {
    return boot_reason;
}

static void cancel_boot() {
    if (current_screen == SCR_MENU) {
        boot_state = FALSE;
        SDL_free((void*)boot_reason);
        boot_reason = NULL;
    } else {
        set_screen(SCR_MENU, NULL, 0);
    }
}

static void destroy_ui(UI*);
void interface_update() {
    if (to_screen == SCR_NULL || to_transition_time < to_transition.duration)
        goto dont_change;

    if (to_screen >= SCR_EXIT) {
        SDL_Event event = {0};
        event.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&event);

        return;
    }

    destroy_ui(root_ui);

    SCREEN_CALL(current_screen, end);
    audio_wipeout();
    clear_assets();

    boot_state = FALSE;
    SDL_free((void*)boot_reason);
    boot_reason = NULL;

    current_screen = to_screen;
    to_screen = SCR_NULL;

    to_transition = (Transition){0};
    to_transition_time = 0.f;

    void* secret = to_secret;
    const size_t secret_size = to_secret_size;
    to_secret = NULL;
    to_secret_size = 0;

    SCREEN_CALL(current_screen, start, secret, secret_size);
    SDL_free(secret);

    update_discord_status();
    input_wipeout();
    from_scratch();

dont_change:
    poll_game();

    new_frame();
    if (to_transition_time < to_transition.duration) {
        to_transition_time += deltaticks();
        if (to_transition_time > to_transition.duration)
            to_transition_time = to_transition.duration;

        if (got_ticks()) {
            while (got_ticks())
                next_tick();

            SCREEN_CALL(current_screen, pre_interp);
        }
    } else if (got_ticks()) {
        for (; got_ticks(); next_tick()) {
            if (kb_pressed(KB_RECORD_REPLAY)) {
                CLIENT.record_replay = !CLIENT.record_replay;
                if (CLIENT.record_replay) {
                    chat_message(LFMT("chat.recording_on"), B_U4_GREEN);
                } else {
                    if (get_replay_state() == RPS_RECORDING)
                        end_replay();
                    chat_message(LFMT("chat.recording_off"), B_U4_RED);
                }
            }

            if (kb_pressed(KB_SHOW_HUD) && (current_screen != SCR_EDITOR || BINDS[KB_SHOW_HUD].key != SDL_SCANCODE_F1))
            {
                CLIENT.show_hud = !CLIENT.show_hud;
                if (CLIENT.show_hud)
                    chat_message(LFMT("chat.show_hud_on"), B_U4_GREEN);
                else
                    chat_message(LFMT("chat.show_hud_off"), B_U4_RED);
            }

            // Booter
            if (!boot_state && boot_reason != NULL) {
                UI* message = create_ui(UI_MESSAGE, NULL);
                if (message == NULL) {
                    cancel_boot();
                } else {
                    message->flags |= UIF_MEGABLOCK;
                    UIMessageData* userdata = message->userdata;
                    userdata->title = "message.error";
                    userdata->fmt = fmt_boot;
                    userdata->cancel = cancel_boot;

                    play_generic_sound("ui/error", PLAY_SYSTEM);
                    boot_state = TRUE;
                }

                WARN("Booted: %s", boot_reason);
            }

            // Chat
            chat_update();

            // Cursor
            if (cursor_frame > 0) {
                cursor_frame += 6;
                if (cursor_frame >= 120)
                    cursor_frame = 0;
            } else if (SDL_fmodf(uiticks(), 5.f) < 1.f && SDL_rand(20) == 10) {
                ++cursor_frame;
            }

            // UI
            UIFlags should_block = 0;
            UI* ui = root_ui;
            while (ui != NULL) {
                if (ui->flags & UIF_DESTROY) {
                    UI* killed = ui;
                    ui = killed->parent;
                    destroy_ui(killed);
                    continue;
                }

                should_block |= ui->flags & (UIF_BLOCK | UIF_MEGABLOCK);

                if (ui->child == NULL) {
                    UI_CALL(ui, tick);
                    break;
                }

                ui = ui->child;
            }

            // Screen
            if (((should_block & UIF_BLOCK) && !is_connected()) || (should_block & UIF_MEGABLOCK)) {
                pause_audio_state(TRUE);
            } else {
                pause_audio_state(FALSE);
                SCREEN_CALL(current_screen, tick);
            }

            // Transition
            if (to_screen != SCR_NULL)
                break;
        }

        SCREEN_CALL(current_screen, pre_interp);
    }

    SCREEN_CALL(current_screen, interp);
    start_drawing();
    SCREEN_CALL(current_screen, draw);
    start_drawing_ui();
    SCREEN_CALL(current_screen, draw_ui);
    if (top_ui != NULL)
        UI_CALL(top_ui, draw);

    if (to_transition_time > 0.f) {
        switch (to_transition.type) {
        default:
            break;

        case TRANS_CIRCLE: {
            batch_write_color(FALSE, FALSE, FALSE, FALSE);
            batch_test_stencil(TRUE);

            clear_stencil(0);

            batch_stencil_func(STF_ALWAYS, 1, 255);
            batch_stencil_op(STO_REPLACE, STO_REPLACE, STO_REPLACE);
            batch_pos(B_F3_HALF_SCREEN);
            batch_color(B_U4_WHITE);

            int width = 1, height = 1;
            get_resolution(&width, &height);
            batch_circle(
                NULL, (1.f - (to_transition_time / to_transition.duration))
                          * (((height > width)
                                     ? 1.f
                                     : (((float)width / (float)height) / ((float)SCREEN_WIDTH / (float)SCREEN_HEIGHT)))
                              * (SDL_sqrtf((SCREEN_WIDTH * SCREEN_WIDTH) + (SCREEN_HEIGHT * SCREEN_HEIGHT)) * 0.5f)));

            batch_write_color(TRUE, TRUE, TRUE, TRUE);

            batch_stencil_func(STF_NOT_EQUAL, 1, 255);
            batch_stencil_op(STO_KEEP, STO_KEEP, STO_KEEP);
            batch_pos(B_F3_XY(-1000.f, -1000.f));
            batch_color(B_U4_BLACK);
            batch_rectangle(NULL, B_F2_S(3000.f));
            batch_test_stencil(FALSE);
            break;
        }

        case TRANS_FADE: {
            batch_pos(B_F3_XY(-1000.f, -1000.f));
            batch_color(B_U4(0, 0, 0, (to_transition_time / to_transition.duration) * 255.f));
            batch_rectangle(NULL, B_F2_S(3000.f));
            break;
        }
        }
    }

    draw_chat();

    if (to_screen > SCR_NULL && to_screen < SCR_EXIT && to_transition_time >= to_transition.duration) {
        batch_reset();
        batch_pos(B_F3_HALF_SCREEN);
        batch_align(B_ALIGN_CENTER);
        batch_string("main", 24.f, "LOADING");
    }

    stop_drawing();
}

void interface_teardown() {
    destroy_ui(root_ui);
    SCREEN_CALL(current_screen, end);
    SDL_free(to_secret);
    SDL_free((void*)boot_reason);
}

ScreenType get_screen() {
    return current_screen;
}

void set_screen(ScreenType type, const void* secret, size_t secret_size) {
    ASSUME(type > SCR_NULL, "Going to invalid screen %u?", type);
    to_screen = type;

    const ScreenTable* screen
        = SCREENS[(current_screen > SCR_NULL && current_screen < SCR_SIZE) ? current_screen : SCR_NULL];
    to_transition = (screen == NULL || screen->transit == NULL) ? (Transition){0} : screen->transit();
    to_transition_time = 0.f;

    SDL_free((void*)to_secret);
    to_secret = NULL;
    to_secret_size = 0;

    if (secret != NULL && secret_size > 0) {
        to_secret = SDL_malloc(secret_size);
        EXPECT(to_secret, "Failed to allocate secret for screen %u", type);
        SDL_memcpy(to_secret, secret, secret_size);
        to_secret_size = secret_size;
    }
}

Bool screen_is_transitioning() {
    return to_screen > SCR_NULL && to_transition_time > 0.f;
}

void boot_to_menu(const char* reason) {
    if (boot_reason != NULL || boot_state || reason == NULL)
        return;

    SDL_free((void*)boot_reason);
    boot_reason = SDL_strdup(reason);
    EXPECT(boot_reason, "Failed to allocate boot reason \"%s\"", reason);
}

void load_ui(UIType type) {
    WHATEVER(type > UI_NULL && type < UI_SIZE, "Loading invalid type %u", type);
    UI_CALL_STATIC(type, load);
}

// NOLINTBEGIN(misc-no-recursion)
static void destroy_ui(UI* ui) {
    if (ui == NULL)
        return;

    destroy_ui(ui->child);
    UI_CALL(ui, cleanup);

    if (root_ui == ui)
        root_ui = NULL;
    if (top_ui == ui)
        top_ui = ui->parent;
    if (ui->parent != NULL)
        ui->parent->child = NULL;

    SDL_free(ui->userdata);
    SDL_free(ui);
}
// NOLINTEND(misc-no-recursion)

UI* create_ui(UIType type, UI* parent) {
    if (type <= UI_NULL || type >= UI_SIZE) {
        WTF("Invalid UI type %u", type);
        return NULL;
    }

    UI* ui = SDL_calloc(1, sizeof(*ui));
    EXPECT(ui, "Failed to allocate UI %u", type);

    ui->type = type;

    if (parent == NULL) {
        if (root_ui != NULL) {
            root_ui->flags |= UIF_DESTROY;
            ui->child = root_ui;
            root_ui->parent = ui;
        }
        root_ui = top_ui = ui;
    } else {
        if (parent->child != NULL) {
            parent->child->flags |= UIF_DESTROY;
            if (top_ui == parent->child)
                top_ui = ui;
            ui->child = parent->child;
        } else if (top_ui == parent) {
            top_ui = ui;
        }
        parent->child = ui;
        ui->parent = parent;
    }

    UI_CALL(ui, create);
    return ui;
}

UI* rootui() {
    return root_ui;
}

UI* topui() {
    return top_ui;
}

Bool set_menu(Catalog* catalog, MenuType to) {
    if (to <= 0 || to >= catalog->num_menus)
        return FALSE;

    Menu *menus = catalog->menus, *menu_from = &menus[catalog->current], *menu_to = &menus[to];
    if (menu_from->leave != NULL)
        menu_from->leave(to);
    if (menu_from->from != to && catalog->current != to)
        menu_to->from = menu_from->ghost ? menu_from->from : catalog->current;
    if (menu_to->enter != NULL)
        menu_to->enter(catalog->current);
    catalog->current = to;

    // Try finding first valid option
    size_t i = menu_to->option, j = menu_to->num_options;
    while (j > 0) {
        const Option* option = &menu_to->options[i];
        if ((option->name != NULL || option->fmt != NULL) && (option->disabled == NULL || !option->disabled()))
            break;

        i = (i + 1) % menu_to->num_options;
        --j;
    }
    menu_to->option = i;

    return TRUE;
}

Bool previous_menu(Catalog* catalog) {
    return set_menu(catalog, catalog->menus[catalog->current].from);
}

void tick_options(Catalog* catalog, Option* options, size_t num_options, size_t* curopt, size_t width) {
    const size_t oldopt = *curopt;

#define CHECKOPT                                                                                                       \
    const Option* option = &options[*curopt];                                                                          \
    if ((option->name == NULL && option->fmt == NULL) || (option->disabled != NULL && option->disabled())) {           \
        ++i;                                                                                                           \
        continue;                                                                                                      \
    }

    Sint32 x_change_repeat = 0,
           y_change_repeat = (Sint32)((Sint32)kb_repeated(KB_UI_DOWN) - (Sint32)kb_repeated(KB_UI_UP)),
           change = (Sint32)((Sint32)kb_pressed(KB_UI_DOWN) - (Sint32)kb_pressed(KB_UI_UP) + y_change_repeat);
    if (width > 1) {
        change *= (Sint32)width;
        x_change_repeat = (Sint32)((Sint32)kb_repeated(KB_UI_RIGHT) - (Sint32)kb_repeated(KB_UI_LEFT));
        change += (Sint32)((Sint32)kb_pressed(KB_UI_RIGHT) - (Sint32)kb_pressed(KB_UI_LEFT) + x_change_repeat);
    }

    Uint8 i = 0;
    while (change < 0 && i < num_options) {
        if (*curopt <= 0)
            *curopt = num_options - 1;
        else
            --*curopt;
        CHECKOPT;
        ++change;
    }
    while (change > 0 && i < num_options) {
        if (*curopt >= (num_options - 1))
            *curopt = 0;
        else
            ++*curopt;
        CHECKOPT;
        --change;
    }

#undef CHECKOPT

    if (oldopt != *curopt)
        play_generic_sound((x_change_repeat == 0 && y_change_repeat == 0) ? "ui/switch" : "ui/repeat", 0);

    if (width <= 1) {
        const Sint8 cycle_repeat = (Sint8)((Sint8)kb_repeated(KB_UI_RIGHT) - (Sint8)kb_repeated(KB_UI_LEFT)),
                    cycle = (Sint8)((Sint8)kb_pressed(KB_UI_RIGHT) - (Sint8)kb_pressed(KB_UI_LEFT) + cycle_repeat);
        if (cycle != 0) {
            const Option* option = &options[*curopt];
            if ((option->disabled == NULL || !option->disabled()) && option->cycle != NULL) {
                option->cycle(cycle);
                play_generic_sound((cycle_repeat == 0) ? "ui/toggle" : "ui/repeat", 0);
            }
        }
    }

    if (kb_pressed(KB_UI_ENTER)) {
        const Option* option = &options[*curopt];
        if (option->disabled == NULL || !option->disabled()) {
            set_menu(catalog, option->menu);

            if (option->callback != NULL)
                option->callback();
            else if (option->cycle != NULL)
                option->cycle(1);

            if (option->prompt != NULL)
                start_typing(option->prompt, option->prompt_size, option->submit);

            play_generic_sound("ui/select", 0);
        }
    }
}

Bool tick_catalog(Catalog* catalog, UI* ui) {
    if (top_ui != ui)
        return TRUE;

    Menu* menus = catalog->menus;

    MenuType last_menu = catalog->current;
    if (menus[catalog->current].tick != NULL)
        menus[catalog->current].tick();
    if (last_menu != catalog->current)
        return TRUE;

    Menu* menu = &catalog->menus[catalog->current];
    Option* options = menu->options;
    tick_options(catalog, options, menu->num_options, &menu->option, menu->width);

    if (kb_pressed(KB_UI_BACK)) {
        if (set_menu(catalog, menu->from)) {
            play_generic_sound("ui/select", 0);
        } else if (ui != NULL) {
            play_generic_sound("ui/select", 0);
            return FALSE;
        }
    }

    return TRUE;
}

void draw_options(const Option* options, size_t num_options, size_t curopt, float y) {
    static const float OPTION_WRAP = SCREEN_WIDTH - 64.f;

    batch_reset();
    batch_align(B_ALIGN(FA_CENTER, FA_TOP));

    float oy = y;
    for (size_t i = 0; i < num_options; i++) {
        const Option* option = &options[i];
        if (option->name == NULL && option->fmt == NULL) {
            oy += 32.f;
            continue;
        }

        const char* ostr = (option->fmt == NULL) ? LFMT(option->name) : option->fmt(i);
        const Bool disabled = option->disabled != NULL && option->disabled();

        batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, oy));
        batch_colors(disabled ? B_U4X4_GRAY : ((i == curopt) ? B_U4X4_PINK : B_U4X4_WHITE));
        batch_string_wrap("header", 32.f, ostr, OPTION_WRAP);

        const float oh = string_height_wrap("header", 32.f, ostr, OPTION_WRAP);
        if (i == curopt && !disabled) {
            batch_pos(B_F3_XY(
                HALF_SCREEN_WIDTH - (float)((int)(string_width_wrap("header", 32.f, ostr, OPTION_WRAP) * 0.5f)) - 16.f,
                oy + (oh * 0.5f)));
            batch_color(B_U4_WHITE);
            batch_sprite(fmt(get_character_cursor(CLIENT.character), cursor_frame / 10));
        }

        oy += oh;
    }
}

void draw_catalog(const Catalog* catalog) {
    const Menu* menu = &catalog->menus[catalog->current];
    if (menu->draw != NULL && !menu->draw())
        return;

    if (menu->name != NULL || menu->fmt != NULL) {
        const char* mstr = (menu->fmt == NULL) ? LFMT(menu->name) : menu->fmt();

        batch_reset();
        batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, 16.f));
        batch_colors(B_U4X4_YELLOW);
        batch_align(B_ALIGN(FA_CENTER, FA_TOP));
        batch_string("header", 32.f, mstr);
    }

    const Option* options = menu->options;
    draw_options(options, menu->num_options, menu->option, 56.f);

    if (menu->from > 0 || topui() != NULL) {
        batch_reset();
        batch_pos(B_F3_XY(HALF_SCREEN_WIDTH, SCREEN_HEIGHT - 16.f));
        batch_color(B_U4_WHITE);
        batch_align(B_ALIGN(FA_CENTER, FA_BOTTOM));

        const Option* option = &options[menu->option];
        const char *cycles = "", *selects = "", *backs = "";

        if (scanning_what() != NULL_KEYBIND) {
            backs = fmt("[%s] %s", kb_label(KB_UI_BACK), LFMT("menu.cancel"));
        } else if (typing_what() != NULL && !typing_in_chat()) {
            selects = fmt("[%s] %s", kb_label(KB_UI_ENTER), LFMT("menu.submit"));
            backs = fmt("[%s] %s", kb_label(KB_UI_BACK), LFMT("menu.cancel"));
        } else {
            if (option->cycle != NULL)
                cycles = fmt("[%s/%s] %s", kb_label(KB_UI_LEFT), kb_label(KB_UI_RIGHT), LFMT("menu.cycle"));

            if ((option->callback != NULL || option->cycle != NULL) || option->menu > 0 || option->prompt != NULL) {
                selects = fmt("[%s] %s", kb_label(KB_UI_ENTER),
                    LFMT((option->prompt != NULL)                              ? "menu.input"
                         : (option->callback == NULL && option->cycle != NULL) ? "menu.cycle"
                                                                               : "menu.select"));
            }

            backs = fmt("[%s] %s", kb_label(KB_UI_BACK), LFMT((menu->from > 0) ? "menu.back" : "menu.close"));
        }

        batch_string_wrap("footer", 16.f,
            fmt("%s%s%s%s%s", cycles, (cycles[0] != '\0' && (selects[0] != '\0' || backs[0] != '\0')) ? "   " : "",
                selects, ((selects[0] != '\0' || cycles[0] != '\0') && backs[0] != '\0') ? "   " : "", backs),
            SCREEN_WIDTH - 32.f);
    }
}

Bool always_disabled() {
    return TRUE;
}
