#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "ui_style.h"
#include "ui_font.h"
#include "os_code/core/window_env/text_node.h"

#ifdef __cplusplus
extern "C" {
#endif

// Widget kinds. The tree is the framework.
// Free functions in ui_widgets.h stay for one-off draws.
typedef enum {
    UI_W_NONE = 0,
    UI_W_BOX,       // container, no paint of its own
    UI_W_LABEL,
    UI_W_BAR,
    UI_W_BUTTON,
    UI_W_ARC,
    UI_W_SPARK,
    UI_W_TITLE,     // name bar at top of a window
    UI_W_LIST,      // vertical list; selection is an index
    UI_W_TEXT,      // one text block, or one paragraph of a parent text node
    UI_W_SLIDER,    // a bar that tracks a drag; value is 0..maxv
    UI_W_FIELD      // one short line; the widget owns the bytes
} ui_wtype_t;

typedef struct ui_widget ui_widget_t;

struct ui_widget {
    ui_wtype_t   type;
    int16_t      x, y, w, h;     // relative to parent
    ui_style_t   style;
    ui_font_size_t font;
    const char*  text;           // not owned
    int32_t      value;          // bar/arc/list index
    int32_t      maxv;           // bar/arc max, or list count
    const int16_t* samples;      // spark only, not owned
    int16_t      sample_n;
    uint16_t     id;          /* stable id for hit compare */
    bool         focused;
    bool         visible;
    bool         dirty;          /* content changed since the last paint */
    uint8_t      align;          /* 0 left, 1 center, 2 right (paragraphs) */
    void*        owner;          /* window, set on the root */
    void (*on_damage)(void* owner, int x, int y, int w, int h);
    text_node_t* node;           /* UI_W_TEXT only; owned */
    ui_widget_t* parent;
    ui_widget_t* first_child;
    ui_widget_t* next;
};

// Create. Returns null on alloc failure. Parent may be null (root).
ui_widget_t* ui_w_create(ui_wtype_t type, ui_widget_t* parent);

// Convenience constructors. Parent may be null.
ui_widget_t* ui_w_box(ui_widget_t* parent, int w, int h);
ui_widget_t* ui_w_label(ui_widget_t* parent, const char* text);
ui_widget_t* ui_w_bar(ui_widget_t* parent, int value, int max);
ui_widget_t* ui_w_slider(ui_widget_t* parent, int value, int max);
ui_widget_t* ui_w_field(ui_widget_t* parent, const char* text);
ui_widget_t* ui_w_button(ui_widget_t* parent, const char* text);
ui_widget_t* ui_w_arc(ui_widget_t* parent, int value, int max, int r);
ui_widget_t* ui_w_title(ui_widget_t* parent, const char* name);
ui_widget_t* ui_w_list(ui_widget_t* parent, int count);
/* Text node. w/h are the page box. Paragraphs are child UI_W_TEXT widgets. */
ui_widget_t* ui_w_text(ui_widget_t* parent, int w, int h);
ui_widget_t* ui_w_paragraph(ui_widget_t* text, uint8_t align);

/* Root records who to tell when a widget changes. */
void ui_w_set_owner(ui_widget_t* root, void* owner,
                    void (*on_damage)(void* owner, int x, int y, int w, int h));
/* Marks dirty and reports a rect in root-local coordinates. Any task. */
void ui_w_invalidate(ui_widget_t* w, int x, int y, int wdt, int h);
/* Reads bound slots. now_ms is the caller's clock. */
void ui_w_poll(ui_widget_t* w, uint32_t now_ms);
/* Lays UI_W_TEXT children with the style's paragraph spacing. */
void ui_w_layout_paragraphs(ui_widget_t* text);

// Attach an already-created widget under parent.
void ui_w_add(ui_widget_t* parent, ui_widget_t* child);

// Vertical stack. Lays children out with style.pad between them.
// Sets child x/y. Does not change child w/h except to clamp to parent.
void ui_w_layout_v(ui_widget_t* box);

// Draw the tree. ox,oy is the parent's screen origin.
// Clips each widget to its parent bounds.
void ui_w_draw(ui_widget_t* w, int ox, int oy);

// List helpers. index is clamped to [0, maxv).
void ui_w_list_set(ui_widget_t* list, int index);
int  ui_w_list_get(const ui_widget_t* list);

/* local_x is pixels from the slider's left edge. Clamped to the width. */
void ui_w_slider_set_x(ui_widget_t* w, int local_x);
/* ch 8 or 127 deletes. A field holds 31 characters. Returns 1 if it took ch. */
int  ui_w_field_putc(ui_widget_t* w, int ch);
/* Clears focused on the tree, then sets it on w. w may be null (clear only). */
void ui_w_set_focus(ui_widget_t* root, ui_widget_t* w);
/* The focused field in this tree, or null. */
ui_widget_t* ui_w_focused_field(ui_widget_t* root);

// Free the tree. Safe on null.
/* Hit test. Walks the tree, returns the deepest widget under screen x,y or null. */
ui_widget_t* ui_w_hit(ui_widget_t* root, int sx, int sy);
/* The widget with this id, or null. Id 0 is never assigned. */
ui_widget_t* ui_w_find(ui_widget_t* root, uint16_t id);

void ui_w_free(ui_widget_t* w);

#ifdef __cplusplus
}
#endif
