#pragma once

#include <SDL3/SDL_events.h>

#include "K_log.h"

#define OPTION_PROMPT(text) .prompt = (text), .prompt_size = sizeof(text)
#define MENU_OPTIONS(opts) .options = (opts), .num_options = SDL_arraysize(opts)
#define CATALOG_MENUS(mens) .menus = (mens), .num_menus = SDL_arraysize(mens)

#define UI_ALLOC_DATA(ui, udtype)                                                                                      \
    do {                                                                                                               \
        (ui)->userdata = SDL_calloc(1, sizeof(udtype));                                                                \
        EXPECT((ui)->userdata, "Failed to allocate " #udtype);                                                         \
    } while (FALSE)

typedef Uint8 ScreenType;
enum {
    SCR_NULL,

    SCR_LOGO,
    SCR_MENU,
    SCR_MAP,
    SCR_GAME,
    SCR_EDITOR,

    SCR_EXIT,
    SCR_SIZE = SCR_EXIT,
};

typedef Uint8 TransitionType;
enum {
    TRANS_NONE,
    TRANS_CIRCLE,
    TRANS_FADE,
    TRANS_SIZE,
};

typedef struct {
    TransitionType type;
    float duration;
} Transition;

typedef struct {
    void (*start)(const void*, size_t);
    void (*event)(const SDL_Event*);
    void (*tick)();
    void (*pre_interp)(), (*interp)();
    void (*draw)(), (*draw_ui)();
    void (*end)();
    Transition (*transit)();
} ScreenTable;

typedef Uint8 UIType;
enum {
    UI_NULL,

    UI_MESSAGE,
    UI_PAUSE,
    UI_OPTIONS,
    UI_KICK,
    UI_SAVE,
    UI_CONTINUE,

    UI_SIZE,
};

typedef Uint8 UIFlags;
#define UIF_DESTROY (UIFlags)(1U << 0)
#define UIF_BLOCK (UIFlags)(1U << 1)
#define UIF_MEGABLOCK (UIFlags)(1U << 2)

typedef struct UI {
    UIType type;
    UIFlags flags;

    struct UI *parent, *child;
    void* userdata;
} UI;

typedef struct {
    void (*load)();
    void (*create)(UI*);
    void (*tick)(UI*);
    void (*draw)(const UI*);
    void (*cleanup)(UI*);
} UITable;

typedef Uint8 MenuType;

typedef struct {
    const char *name, *(*fmt)(size_t);
    Bool (*disabled)();

    MenuType menu;
    void (*callback)(), (*cycle)(Sint8);

    char* prompt;
    size_t prompt_size;
    void (*submit)(Bool);
} Option;

typedef struct {
    Bool ghost;
    MenuType from;

    size_t width, option;

    const char *name, *(*fmt)();

    Option* options;
    size_t num_options;

    void (*enter)(MenuType), (*leave)(MenuType);
    void (*tick)();
    Bool (*draw)();
} Menu;

typedef struct {
    MenuType current;

    Menu* menus;
    size_t num_menus;
} Catalog;

void interface_init(), interface_event(SDL_Event*), interface_update(), interface_teardown();

ScreenType get_screen();
void set_screen(ScreenType, const void*, size_t);
Bool screen_is_transitioning();

void boot_to_menu(const char*);

void load_ui(UIType);
UI* create_ui(UIType, UI*);
UI *rootui(), *topui();

Bool set_menu(Catalog*, MenuType), previous_menu(Catalog*);
void tick_options(Catalog*, Option*, size_t, size_t*, size_t);
Bool tick_catalog(Catalog*, UI*);
void draw_options(const Option*, size_t, size_t, float), draw_catalog(const Catalog*);

Bool always_disabled();
