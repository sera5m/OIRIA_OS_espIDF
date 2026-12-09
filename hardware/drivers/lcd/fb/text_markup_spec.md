# Text markup v2 (spec)

December 08, 2026, 21:10 CST

Status: block codec, theme fields, `UI_W_TEXT`, one damage rect, and the OML parser (`fb_oml`, `desktop/oml.sh`) are in the tree. Section 0.1 is the decision list. `TagType`, `Window::tokenize`, `Tstate`, `style.markup` and `FB_TXT_*` are gone (0.1 #8). A window string is plain text, or a block from `SetOml`. Not done: the shaper resume cursor as the page cut.

Goal: one way to put rich text on a window: a binary block that carries content and formatting in separate, length-prefixed segments, an HTML-like syntax to write it, parts of it that can be swapped at run time (slots) with only the changed region redrawn, and no per-frame string building or parsing.

Changes in this revision: the decisions in section 0.1 are what the code follows. The file is still the spec; the code is the implementation note in `fb_notes.md`.

Why: four problems found in the current code (section 1), and the step-2 renderer (shape / layout / raster, icon sets, subpixel) is a good base that is not used to its full extent yet.

## 0. Decisions in one table

| Topic | Recommendation | Alternative |
|---|---|---|
| Block format | Strict subset of CBOR (RFC 8949), definite lengths only | Own TLV with the CBOR head byte, not valid CBOR |
| Content vs commands | Text lives only in text segments; commands are separate segments. Nothing inside a text string is ever interpreted | (none: this is the point) |
| Run-time values | Push slots, plus bound slots (pointer, type, format, period) (0.1 #5) | Rebuild the block every tick |
| Where nodes live | Text node = a widget in MWenv's widget tree (`ui_widget_t`), with a window-level shortcut for "one block per window" | One block per window; or a Canvas shape |
| Styles | Named shared styles (ids resolved against the window theme at paint time) plus inline overrides for one-offs | Inline values only |
| Colors | RGB565, host order, `uint16_t` in the blob; names and `#rrggbb` converted at compile time | 24-bit in the blob |
| Authoring | `.oml` files, HTML-like; one C++ parser on host and device (0.1 #6) | A second Python compiler |
| Dirty region | Node reports its rect; window passes one damage rect to the compositor | Whole window (today) |
| Old markup | Remove `<\|..\|>` and `FB_TXT_*` with no converter (approved, 0.1) | Keep a converter |


## 0.1 Owner decisions (2026-12-08 evening)

These close section 12. Later sections that still say "question N" mean the row here.

| # | Decision |
|---|---|
| 1 | The name is OML, extension `.oml`, symbols `fb_oml_*`. |
| 2 | Named text colors are real theme fields on `ui_style_t`, not derived from `fg`/`bg`. The user (and the companion) sets them. Keep the existing roles (`bg`, `fg`, `accent`, `border`, `highlight`) and add `dim`, `ok`, `warn`, `error`, plus a second accent and a panel/background tint (`accent2`, `bg2`) so a theme can recolor text and see-through panels without raw RGB565 in blocks. `ui_style_role_t` grows with the struct. |
| 3 | Bold and italic are ignored. The flags may be stored and must not change pixels. Do not fake bold by double-drawing. Underline and strike still draw. |
| 4 | A text node has paragraph children, the way `<p>` works. Each paragraph has its own alignment. Spacing is a style field, not a magic number: default 0 px above and half a line height below. Themes can change it. |
| 5 | Two slot kinds. **Push:** `text_node_set_slot` for event values (a notification count). **Bound:** the slot holds a pointer, a type, a format string, and a period in ms that must be at or below the frame period. The compositor reads it when the period is due, compares with the last value, and dirties only on change. Reads are aligned 32-bit ints and floats only; anything wider uses a getter or a sequence counter so a torn write is not drawn. Time periods phase to the RTC second boundary, not to whenever the node was created. A `'\n'` in a value is one blank cell and does not break the line, unless the slot is marked multiline. The pointer must outlive the node; destroy unbinds it. |
| 6 | One parser, C++, built for the host and for the device. `std::variant` is allowed. No second Python grammar. |
| 7 | Long text is in scope as a scroll box of fixed-width pages. Only the page that can appear on screen is shaped and kept. E3 (resume cursor, caller-owned lines) is how a page is loaded. |
| 8 | Remove the old markup. No converter. Apps in `_deprecated/` are notes, not callers that must keep working. Delete `Window::tokenize`, `TagType`, `Tstate`, `style.markup`, and `FB_TXT_*` in the same step as the switch (section 11 step 6). Step 0 (default `markup` to false) still lands first so plain strings cannot carry ESC commands while the block path is built. |
| 9 | Toolbar and boot screens stay on plain `fb_draw_text` and do not get blocks yet. Mark the call sites `TODO: unfuck this`. |
| 10 | Yes: one damage rect on `WenvComposeLayer`. A clock tick must not repaint the window. |
| 11 | Text is a widget (`UI_W_TEXT`). Do not redo the widget tree. It already has position, size, style, parent, and children. Add a dirty bit, a link from the widget to its window, and a skip when the widget is outside the clip. `Window::SetBlock` is the one-widget shortcut. No flexbox. |

Bound slots are `text_node_bind` (the sketch below). A period that is a multiple of 1000 ms lines up with the caller's clock. Phasing that to the RTC second is still a TODO in `text_node.h`.

```c
typedef enum { FB_SLOT_U32, FB_SLOT_I32, FB_SLOT_F32 } fb_slot_scalar_t;

typedef struct {
    const void* ptr;          /* aligned; live at least as long as the node */
    fb_slot_scalar_t type;
    const char* fmt;          /* e.g. "%02u"; plain, no markup */
    uint32_t period_ms;       /* 0 = every frame; time slots phase to the RTC */
    uint32_t last_bits;       /* last value, for the compare */
    uint32_t next_ms;
} fb_slot_bind_t;
```


## 1. What is wrong now (from the code)

1. **Commands and content share one string.** `Window::tokenize` (`MWenv.cpp`) reads `<|` anywhere in `content` as the start of a tag. A page title or file name containing `<|color=0xF800|>` changes the colors of everything after it. The apps each work around it differently and lossily: `html_to_mwenv.cpp` `append_plain` turns `<|` into `< ` (the page text changes), `File_Viewer_App::append_safe` turns every `<` into `{lt}` and `>` into `{gt}`, and the watch app does nothing because its text is its own. Both workarounds now live in `os_code/applications/_deprecated/`.
2. **Two markup systems.** MWenv has `<|n|> <|size=|> <|color=|> <|hl=|> <|pos=|> <|b|> <|i|> <|u|> <|s|>`. The step-2 renderer (`fb_text.h`) has `FB_TXT_COLOR` / `FB_TXT_RESET` as ESC sequences. They share nothing. `fb_text_style_t.markup` defaults to **true**, and only `MWenv::paint_text` sets it false. Every other caller (Canvas text shapes, `ui_label`, the toolbar, boot screens) reads ESC sequences from its text. A file name or SSID with ESC `c` and four hex digits in it changes the ink color. This is the same class of bug as item 1, and the default came from step 2. A one-line fix is possible before any of this spec (section 11, step 0).
3. **Rebuilt and reparsed.** The watch app (`MS_watchapp.cpp`) `snprintf`s a 70-odd byte markup string on every redraw, `SetText` copies it, `tokenize` allocates a `Vector<TextChunk>`, and `paint_text` calls `fb_text_width` on every run and then draws it, so each run is walked twice. `Window::dirty` is whole-window: the compositor repaints the window rect. (`tokenize` is cached while `content` is unchanged; the cost is that apps change it every tick.)
4. **Wrong color width.** The tag parser takes any number, as hex with `0x` or as decimal, and returns a `uint16_t`. `MS_watchapp.cpp` writes `<|color=0x00FF00|>`, meaning RGB888 green. The parser reads that as 0xFF00, which is RGB565 yellow (R 31, G 56, B 0). A value over 0xFFFF (`0xFF0000`, red in RGB888) returns the default, white, with no message.
5. Also found:
   - `<|b|> <|i|> <|u|> <|s|>` set `Tstate` flags that nothing reads. They parse and do nothing.
   - `paint_text` has its own wrap and line walk (a third one, next to `fb_text_layout` and the shaper). It does not use `fb_text_layout`, so it gets neither alignment nor icons nor the single pass.
   - There is no layout cache. `fb_text_layout_t` can be kept and redrawn (documented in `fb_text.h`), but nothing keeps one, and there is no key to tell when it is stale. This spec adds one.
   - `<|pos=x,y|>` is parsed but no code in the tree writes it.
   - `espressif/cbor` is in `idf_component.yml`, but no code includes it. The only CBOR reading code is the pretty-printer in `discord_rpc.cpp` (not reusable). `msvg` also stores CBOR.

## 2. What is reused, and what has to change

Reused as is:
- Blitmap fonts, icon sets (`blitmap_icon_set_t`, PUA codepoints), vfonts, subpixel (`screen_get_subpixel_order`, 0 and 180 degrees only), the raster pass, the clip region, dirty marking.
- The shaper's item stream (glyph, space, icon, newline, color, skip) and the single-pass greedy wrap in `fb_text_layout.c`.
- `ui_style_t` and `ui_style_role_t` for named colors, `ui_widget_t` for the element tree, `WenvCompositor` for damage, `mwenv_dom` for the UART link.

Changes needed in the text engine (all inside `hardware/drivers/lcd/fb/`, no new subsystem):

| # | Change | Why |
|---|---|---|
| E1 | The shaper gets a second source: a block (segment cursor) next to the string. It emits the same items. A slot is expanded by reading its value bytes, then going back to the block. | One shaper, one layout, one raster for both |
| E2 | Size, font and background become per-item (a style item), not per-layout. Line ascent is the max over items of font baseline x size; widths are stored scaled. | `<|size=|>` can change size inside a line today (`paint_text` tracks `line_max_size` for it); the step-2 style has one size per call |
| E3 | `fb_text_layout_t` takes caller-owned line storage (`lines`, `cap`) and a resume cursor (segment position, text offset, style stack, pen state at a line start). | A node sizes its lines to its box (a clock has 2, not 24); relayout can start at a line; long blocks (browser) can be laid out one window of lines at a time |
| E4 | Underline and strike lines drawn by the raster pass (one fill per run). | The tags exist; today they do nothing |
| E5 | `FB_TXT_*` escapes and `style.markup` removed. | One markup system |

Bold and italic have no faces. Per 0.1 #3 the flags are stored and ignored. Do not fake bold.

## 3. The block format

### 3.1 A strict subset of CBOR

A block is valid CBOR (RFC 8949). Any CBOR tool can dump it (`cbor.me`, `cbor2`, `python -m cbor2.tool`). The decoder accepts only this subset:

| CBOR | Use | Rule |
|---|---|---|
| major 0 unsigned int | op codes, ids, colors, sizes, codepoints | additional info 0..25 only (up to 65535); shortest form only |
| major 1 negative int | reserved; not used by v1 | decoder rejects until an op needs it |
| major 3 text string | the text of a text segment | definite length, up to 65535 bytes; UTF-8 |
| major 4 array | the block, and every non-text segment | definite count; the block holds arrays and text strings; a segment array holds unsigned ints only |
| everything else | maps, byte strings, tags, floats, simple values, indefinite lengths, 32/64-bit lengths | rejected |

Exception: the self-describe tag 55799 (`D9 D9 F7`) may start a block stored in a file. The file loader strips it; in memory a block never has it.

Shortest-form integers mean one value has one encoding, so two blobs with the same content are byte-equal. The host tests compare the C and the tool output bytewise, and a cache key can be a plain hash.

Why CBOR and not an own header: the head byte `major(3 bits) | info(5 bits)` is already a "type and length" header, 1 byte for lengths under 24, 2 bytes under 256, 3 bytes under 65536. A text segment is exactly "length-prefixed bytes". Staying valid CBOR costs nothing and gives free tooling and a path to `msvg`-style files.

### 3.2 Layout

```
block   = array(1 + N) [ version, segment * N ]
version = uint (1)
segment = text-string                      ; text
        | array(1 + k) [ op, uint * k ]    ; everything else
```

Every segment's end is known from its head: a text segment ends `length` bytes after its head; an array segment ends after `1 + k` heads, each of known size. There is no terminator to search for and no escaping: text bytes are never looked at by the block decoder, so any byte value is content.

Limits (named constants in `structs_fb_block.h`, proposed values):

| Constant | Value | Meaning |
|---|---|---|
| `FB_BLOCK_VERSION` | 1 | |
| `FB_BLOCK_MAX_BYTES` | 16384 | bytes in one block |
| `FB_BLOCK_MAX_SEGMENTS` | 2048 | segments in one block |
| `FB_BLOCK_MAX_SLOTS` | 32 | slot ids 0..31 |
| `FB_BLOCK_MAX_STYLE_DEPTH` | 4 | nested pushes |
| `FB_BLOCK_MAX_ARGS` | 4 | `k` of a segment |

### 3.3 Segments

Ops live in `enums_fb_block.h` (more than 5, so its own header). Colors are RGB565 host order.

| Op | Name | Args | Effect |
|---|---|---|---|
| (text) | TEXT | none; a CBOR text string | Draws the bytes with the current style. `'\n'` in it ends the line (as in plain strings). ESC, `<`, PUA codepoints and every other byte are ordinary text; PUA bytes draw the font's glyph or fallback, never an icon |
| 1 | PUSH | `style_id` | Pushes a style level. Id 0 copies the current level; any other id applies that named style over it |
| 2 | POP | none | Pops one level. A POP at depth 0 is invalid |
| 3 | COLOR | `rgb565` | Ink of the current level |
| 4 | BG | `rgb565` | Background box color of the current level (highlight) |
| 5 | SIZE | `n` (1..16) | Pixel multiplier of the current level |
| 6 | FONT | `font_id` | Font of the current level, resolved through the node's font table |
| 7 | FLAGS | `bits` | Underline 1, strike 2, bold 4, italic 8 |
| 8 | ICON | `cp` (0xE000..0xF8FF) | An image from the node's icon set at the baseline, in the current color. A codepoint not in the set draws nothing and is logged once |
| 9 | BREAK | none | Line break |
| 10 | SLOT | `id`, `cap` [, `flags`] | A placeholder for up to `cap` bytes of plain text, see section 7. Flag 1: the value may contain `'\n'` |
| 128..255 | (reserved) | any | Ignorable extensions, see versioning |

All of COLOR, BG, SIZE, FONT and FLAGS change the current level, so a push before them scopes them. At the end of the block, every level still open closes (the builder writes the POPs; the validator requires them to balance).

Not carried: absolute position (`<|pos=x,y|>`: nothing writes it; placement is the node's, section 6). Alignment is not one field for the whole node: each paragraph is a child (0.1 #4) with its own align and the style's paragraph spacing.

### 3.4 Versioning

- The version is the first element of the block. A decoder rejects a version above its own.
- Ops 1..127 are required: a decoder that does not know one rejects the block (it needs a newer decoder). Ops 128..255 are ignorable: an older decoder skips the segment, using its length (the head says how many args follow). New ignorable ops (for example a link target, a tooltip) therefore do not need a version bump.
- Args may be added to the end of an existing op in a later version only as optional trailing args; older decoders ignore extra args up to `FB_BLOCK_MAX_ARGS`.
- A version bump is for a change that an old decoder would draw wrongly rather than skip.

### 3.5 Validation

`fb_block_validate(blob, len, &info)` runs once when a block is bound to a node or built (and on every blob that came from outside the firmware image). One pass, O(len), no allocation. It fails with `ESP_ERR_INVALID_ARG` (bad shape) or `ESP_ERR_INVALID_VERSION`.

Rules:
1. `len` in 1..`FB_BLOCK_MAX_BYTES`.
2. Every head is read with `remaining >= head size`; every length is checked as `length <= end - pos` (subtraction form, so a huge length cannot wrap the pointer). Nothing is read past `blob + len`.
3. The top level is an array whose count matches the segments found, and the last segment ends exactly at `len`: no trailing bytes.
4. Only the types in 3.1; integers in shortest form; additional info above 25 rejected.
5. Op arity (min and max args) and ranges: color <= 0xFFFF; size 1..16; icon cp in the PUA range; slot id < `FB_BLOCK_MAX_SLOTS`, cap 1..255, no id used twice; style id, font id < 256.
6. Style depth never below 0 and never above `FB_BLOCK_MAX_STYLE_DEPTH`; zero at the end.
7. Text bytes are not checked (any bytes are drawn; bad UTF-8 draws U+FFFD, as `blitmap` already does). Builders emit valid UTF-8 (bad bytes replaced at build time), so a block from this firmware is also valid CBOR.

Output `fb_block_info_t`: segment count, text bytes, slot table (id, cap, flags), max depth, whether it uses icons. The node keeps it.

The decoder used by the shaper (`fb_block_next(cursor, &seg)`) checks the same bounds on every step, so a block that skipped validation (a bug) cannot read outside the buffer; it ends the stream. Every call consumes at least one byte, so it terminates.

Not validated, by design: that a style id exists in a window's table (an unknown id applies nothing and is logged once per node) and that an icon exists in the node's set.

### 3.6 Example

OML source:

```
<text id="clock" align="center">
  <span class="accent" size="4"><slot id="time" cap="8"/></span><br/>
  <span class="dim">L/R=modes</span> <icon name="bolt"/> &lt;back&gt;
</text>
```

with styles `accent` = 1 and `dim` = 2, and the icon `bolt` = U+E000. Block, 46 bytes (hex made with a small encoder, decoded back to check):

```
8c                      array(12)
 01                     version 1
 82 01 01               [PUSH, accent]
 82 05 04               [SIZE, 4]
 83 0a 00 08            [SLOT, id 0, cap 8]
 81 02                  [POP]
 81 09                  [BREAK]
 82 01 02               [PUSH, dim]
 69 4c 2f 52 3d 6d 6f 64 65 73   text "L/R=modes"
 81 02                  [POP]
 61 20                  text " "
 82 08 19 e0 00         [ICON, 0xE000]
 67 20 3c 62 61 63 6b 3e   text " <back>"
```

`<back>` is plain text in the blob: no escape, and the `<` in it cannot start anything. In the old markup the same screen is one string that the app builds with `snprintf` on every redraw (see `draw_main` in the watch app), with the clock digits, the colors and the text all in it.

## 4. Styles

Two ways to say "accent text":

**Named shared styles** (a LVGL `lv_style_t` or a CSS class): the block says `PUSH 1`. A table, owned by the window and filled from its `ui_style_t` theme, says what 1 means: ink, background, size, font, flags.
**Inline values**: the block says `PUSH 0, COLOR 0x07E0`.

Recommendation: both, with named styles as the normal way.
- A theme change (`ui_style_dark()` to another style, the companion app's palette) recolors all text without re-encoding any block: the table changes, `style_gen` goes up, layouts are rebuilt once (section 7.5).
- A style reference is 3 bytes; the same look inline is 3 + 5 + 3 bytes.
- Inline stays for data-driven colors that no theme names (a web page's colors, the file viewer's per-type colors).
- Resolution is a stack, innermost wins, no selectors and no specificity rules. That is the whole cascade.

Roles. `ui_style_role_t` has BG, FG, ACCENT, BORDER, HIGHLIGHT. A text style needs a few more names (dim, ok, warn, error). Adding roles means adding fields to `ui_style_t` (0.1 #2: real fields, including accent2 and bg2). Named style ids 0..15 are proposed as: 0 default (FG), then one per role, then the new roles; 16..255 are window-defined.

Layering: the fb layer must not know `ui_style_t` (a driver may not include upward). It sees a plain table: `fb_text_style_def_t { color, bg, size, font, flags, set_mask }` and `fb_text_style_table_t { const fb_text_style_def_t* defs; uint16_t n; uint32_t gen; }`. The window builds it from its theme.

## 5. Colors

- In the blob, always `uint16_t` RGB565 in host order (the contract of `fb_draw.h`). No 24-bit value exists to be misread; the decoder rejects any value above 0xFFFF.
- Authoring accepts a name (`red`), `#rgb`, `#rrggbb`, or `rgb565(0xF800)`. A bare `0x...` is an error. `#00ff00` becomes 0x07E0; the legacy `0x00FF00` bug cannot be written.
- `#rrggbb` to 565: `((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)` (truncation, the usual macro). The same function is `FB_RGB565(r, g, b)` for C code and in the tool.
- Named colors are one table in one header (black, white, red, green, blue, yellow, cyan, magenta, orange, gray, and so on). Names that depend on the theme (`accent`, `dim`) are styles, not colors.
- The panel byte order is not the block's concern: the raster pass already converts with `lcd_color()` per draw.

## 6. Where nodes live relative to MWenv elements

MWenv's element tree today is: `Window` with its text (`content`), an optional `Canvas` (shape list), and an optional `ui_widget_t` tree (`root`, painted after the text; `UI_W_BOX/LABEL/BAR/BUTTON/TITLE/LIST...` with `x, y, w, h, style, id, parent, first_child, next`).

| Option | What | For | Against |
|---|---|---|---|
| A | One block per window: `Window::content` becomes a block with spans and slots inside | Smallest change; replaces `tokenize` and `paint_text` in place | One rect for the whole text, so a slot change still has to be tracked inside it; several labeled areas need several windows |
| B | Text nodes as widgets: a new widget kind (`UI_W_TEXT`) with a block, slots, a retained layout; positioned by `ui_w_layout_v` like any child | Per-node rect, id, hit test and parent exist already; style comes from the widget's `ui_style_t`; damage can be per node; text sits beside bars and buttons in one tree | The tree has no invalidate path (no dirty bit, no link from a widget to its window), and `ui_w_draw` repaints everything; needs `ui_w_invalidate(node)` and an owner link |
| C | Canvas shape kind `TEXT_BLOCK` referencing a block | Shapes already have bounds and are already serialized in `mwenv_dom` | The canvas is an immediate list with no layout, no hit test, no ids; text would be the only retained thing in it |

Decision (0.1 #11): B, and the widget tree stays. A is the `SetBlock` shortcut on top of it. `Window::SetBlock(blob)` makes (or replaces) one `UI_W_TEXT` node that fills the content area, so a window with one text area behaves as it does now. Windows with several areas build the tree. Option C is left for later if the UART link wants it. B puts the node in the structure that already has the rect, the id, the style and the parent. The invalidate path it needs is small and is needed anyway.

Requirements for B:
- `ui_w_invalidate(node, rect_or_whole)`: walks to the root, converts to window-local coordinates, calls the sink that the owning window registered on the root (`Window::damage`). Any task may call it; it does no layout.
- A `TextNode*` in the widget (a union with the fields a text widget does not use).
- `ui_w_draw` culls children against the framebuffer clip box (`fb_clip_get`), so an unchanged node outside the damage costs a rect test.

The window's old `content` string path is removed with the tokenizer (0.1 #8).

## 7. Live updates

### 7.1 Slots

A slot is a place in a block for a plain-text value that is not part of the block: `[SLOT, id, cap]`. The value is set by id, not by editing the block, so the block stays constant (it can sit in flash).

```c
/* proposed */
esp_err_t text_node_set_slot(TextNode* n, uint8_t id, const char* utf8, size_t len);
esp_err_t text_node_set_slot_u32(TextNode* n, uint8_t id, uint32_t v, uint8_t min_digits);   /* no snprintf */
```

- The value is bytes, shaped as text in the style that is current at the slot's place in the block. It is passed to the same text path as a TEXT segment: no commands, no ESC, no icons. A value of `<|color=0xF800|>` draws those characters. Slot values cannot inject anything because nothing reads them as anything but glyphs.
- A value longer than `cap` is cut at a UTF-8 boundary and the call returns `ESP_ERR_INVALID_SIZE` (the cut value is still stored). A bad id returns `ESP_ERR_NOT_FOUND`. Storage is `cap` bytes per slot, taken when the node is bound; no allocation per update.
- `'\n'` in a value is a control character (one cell, nothing drawn) unless the slot has the multiline flag.
- An unset slot is empty.
- **Bound slots (0.1 #5)** are the normal way to show a live number. The block still has `[SLOT, id, cap]`. The node also stores `fb_slot_bind_t` for that id. On `begin_frame`, if `now >= next_ms`, read the scalar (or call the getter), format into the cap-sized buffer, `memcmp` against the live bytes, and only then take the 7.4 path. A 20 ms period on a value that has not moved is one compare. `set_slot` still wins for the rest of the frame if both happen: the push is an event, the bind is the poll.


### 7.2 Update path (no reparse)

1. Any task: `text_node_set_slot` copies the bytes into the slot's pending buffer inside a short critical section, sets a bit in the node's `pending_mask`, calls `ui_w_invalidate(node)`. That sets the node flag and `window->dirty`. It does not lay out and does not wait for a paint (the existing `text_mtx` is held for a whole text pass, so using it here would block the app for that long). Several sets between frames cost a copy each; the last value wins.
2. Compositor, `Window::begin_frame`: for each node with `pending_mask`, latch the pending bytes into the live slots, compare with the old bytes (`memcmp`; equal means nothing happens, no damage), update the layout (7.4), and add the damage rect to the window's pending damage.
3. Compositor: the layer reports `redraw` plus the damage rect; the compositor limits the layer to those cells (7.3).
4. `Window::paint` runs under the clip. It paints the body, then the nodes whose rect meets the clip box. A node draws only the lines that meet the clip (the line index is known from the layout), from its retained layout.

No `snprintf`, no tokenizer, no `std::string`, no `SetText`. The blob is never parsed again after validation; it is walked by the shaper (and only the lines that meet the damage).

### 7.3 Dirty rect to the compositor

What exists: `WenvComposeLayer { rect, opaque, halted, redraw }`: a redrawing layer damages its whole rect. `invalidate_background_rect` damages the background and so redraws everything under it. `fb_clip_set` already limits a paint to a mask.

Proposed, small: `WenvComposeLayer` gets `WenvRect damage` (empty = the whole rect). The compositor ORs the cells of `damage` (inside the layer's visible cells) instead of the cells of `rect`. Every layer drawn in those cells is repainted as it is today, so overlap and transparency stay correct. `Window` keeps one pending rect (the union of node damage this frame, window coordinates), converted to screen coordinates with the window's rotation (`wenv_rotate`), and clears it in `end_frame`.

Notes:
- One rect per window per frame is enough for the first version. The union of two far-apart nodes is larger than needed; the clip bounds the pixels, not the CPU. If this shows up, keep up to 4 rects.
- The rect is rounded out to the 8 px cells horizontally (`WENV_CELL_PX`) by the compositor; rows are exact.
- This touches `wenv_compose.cpp`, the code reworked on 2026-12-08. Approved (0.1 #10).

### 7.4 Relayout with the layout cache

Each node keeps one retained layout and its key.

Key: `{ box_w, box_h, angle, glyph mode, subpixel order, style_gen, blob generation }`. `blob generation` goes up on `set_blob`. `style_gen` goes up when the node's style table changes. Comparing the key is a few word compares per frame. If it matches, the cached layout is used as it is. Rotation or a resize (box and angle), a theme change, or a change of the panel's stripe order each make it miss and cost one relayout of that node.

Per slot, the layout records where the slot landed: `{ line, x, width, ascent, style snapshot }`, about 16 bytes.

What a slot change costs (new value `v`):

| Case | Detection | Action | Work | Damage |
|---|---|---|---|---|
| Same bytes | `memcmp` | none | O(len) | none |
| Same width and ascent (clock digits in a fixed font; most numbers) | shape `v` alone with the recorded style: width and ascent equal the recorded ones | draw the slot | O(len v) | the slot box |
| Width changed, left aligned, no wrap change | new line width <= box width, so the break decision is the same | update the line width and the later slots' x; redraw from the slot to the end of the line | O(len v + rest of the line) | slot start to the old or new line end, whichever is longer |
| Width changed, center or right | line x moves | redraw the line | O(line bytes) | the line box |
| Wrap or line height changed | line no longer fits, or ascent differs | relayout from this line to the end (from a cursor, E3), or the whole node in a first version | O(bytes from the line) | node rect (old and new) |
| Node height changed | | the parent relays out its children (`ui_w_layout_v`); siblings below move | O(children) | from the node's top to the bottom of the parent |

Principle: the damage rect is always the union of the old and the new extents of what changed, so removed pixels are repainted by the body paint under the clip.

Greedy wrap only looks forward, so lines above the changed one never change. That is why the relayout can start at a line.

### 7.5 Theme and style changes

`style_gen++` on a style table change. Every node compares its key on its next `begin_frame` and relays out once. A theme change that only recolors can skip relayout (colors do not change metrics): the node records whether a style table change touched only colors, and then only repaints. A first version relays out always.

### 7.6 Threads

- Setters: any task, a copy and two flags, no waiting.
- Layout, latching, painting: compositor task only, as today.
- Blob replacement (`set_blob`): takes the window lock (same as `SetText` today) because it frees the old layout.
- The UART DOM link can carry a block as a window op and slot changes as small delta ops (`MWDOM_OP_SLOT`: node id, slot id, bytes). A clock tick is then about 12 bytes on the wire instead of the full window text. Not part of the first version; the op ids and `MWDOM_MAX_TEXT_BYTES` (2048) vs `FB_BLOCK_MAX_BYTES` (16384) have to be settled then.

## 8. Authoring: OML

File extension `.oml` (0.1 #1). HTML-like because text is mostly text, with a few inline elements.

### 8.1 Grammar

```
document  = { ws | block }
block     = "<text" { attr } ">" inline "</text>"
inline    = { chardata | entity | span | br | icon | slot }
span      = ( "<span" | "<b" | "<i" | "<u" | "<s" ) { attr } ">" inline closing-tag
br        = "<br/>"
icon      = "<icon" attr "/>"                     ; name="..."
slot      = "<slot" { attr } "/>"                 ; id="..." cap="N" [multiline]
          | "<bind" { attr } "/>"                 ; id, cap, type, fmt, period_ms, [multiline]
attr      = name [ "=" ( '"' text '"' | "'" text "'" | bareword ) ]
entity    = "&lt;" | "&gt;" | "&amp;" | "&quot;" | "&#" digits ";" | "&#x" hexdigits ";"
chardata  = any UTF-8 except "<" and "&"
```

Attributes:
- `<text>`: `id` (becomes a C symbol), `align` (`left` `center` `right`), `wrap` (`word` `char` `none`), `class` (base style).
- `<span>`: `class` (named style), `color`, `bg`, `size`, `font`. `<b> <i> <u> <s>` are spans with flag 4, 8, 1, 2.
- `<slot>`: `id` (becomes a C symbol), `cap` (bytes), `multiline`.
- `<icon>`: `name`, resolved to a codepoint from the icon header.

Rules:
- Whitespace collapses as in HTML (runs, including newlines, become one space; leading and trailing space in a block is dropped). `<br/>` is the only line break; `<pre>` keeps whitespace (a block attribute `pre`, no separate tag).
- Entities exist only for authoring, because `<` and `&` are syntax in the source. They are decoded at compile time; the blob has the characters.
- An unknown tag, attribute, name or a bad value is an error with line and column. No guessing.
- Nesting depth <= `FB_OML_MAX_DEPTH` (8); the parser is iterative with an explicit stack, no recursion, O(n).
- A bare inline fragment (no `<text>`) is accepted by the run-time parser for dynamic content.

### 8.2 Three ways in, one decoder

1. **Compile time.** `desktop/oml.sh` (host tool, in `desktop/` like `blitmap.sh`) reads `.oml` and writes `oml_NAME.c/.h`: one `const uint8_t` array per `<text>`, with `OML_NAME_ID_SLOT_TIME`-style slot ids as `#define`s and a `.cbor` file for inspection. Style, icon, font and color names resolve through headers (the style ids from one X-macro list, the icon names from `bmis_*.h`).
2. **Run time.** `fb_oml_parse(src, len, env, out_buf, cap, &out_len)`: same grammar, writes through the builder into a caller buffer. For content that only exists at run time (a browser page, a file listing, a notification). Bounded: fixed depth, no allocation beyond the output buffer, returns `ESP_ERR_NO_MEM` or `ESP_ERR_INVALID_ARG` and no partial block.
3. **C builder** (optional): `fb_bb_text / push / pop / color / size / font / flags / icon / break / slot / finish`. For code that builds blocks directly (an HTML converter, a file viewer). `fb_bb_text` does the UTF-8 cleaning and splits at the 65535 limit; `fb_bb_finish` closes open pushes, writes the array head (moving the body by up to 2 bytes so the head is in shortest form), and runs the validator.

All three produce blocks, and all blocks go through `fb_block_validate` and the one decoder. Recommendation: path 1 is the C parser of path 2 built for the host (`cc` from the wrapper script), so there is one grammar implementation. A Python compiler would be a second implementation to keep identical; the host tests would have to compare them. (0.1 #6: one C++ parser, `std::variant` allowed, no Python grammar.)

### 8.3 Equivalent C

```c
uint8_t buf[96];
fb_block_builder_t b;
fb_bb_init(&b, buf, sizeof buf);
fb_bb_push(&b, TXT_STYLE_ACCENT);
fb_bb_size(&b, 4);
fb_bb_slot(&b, CLOCK_SLOT_TIME, 8, 0);
fb_bb_pop(&b);
fb_bb_break(&b);
/* ... */
size_t n;
fb_bb_finish(&b, &n);        /* validates; buf[0..n) is the block above */
```

Using it:

```c
text_node_set_blob(node, oml_clock_main, sizeof oml_clock_main);   /* validates, once */
text_node_set_slot_u32(node, OML_CLOCK_SLOT_TIME, ...);            /* every tick */
```

### 8.4 Where the code goes

Layering follows `fb_notes.md`: drivers may not include upward.

| Part | Where |
|---|---|
| Format, validator, decoder, builder, OML parser | `hardware/drivers/lcd/fb/` (`enums_fb_block.h`, `structs_fb_block.h`, `fb_block.c/.h`, `fb_oml.c/.h`): pure data, no `ui_*` |
| Shaper / layout / raster changes (E1..E4) | the existing `fb_text_*.c` |
| `TextNode`, slots, layout cache, damage | `os_code/core/window_env/` (`text_node.hpp/.cpp`), with `ui_w_invalidate` in `ui/` |
| Host tool wrapper | `desktop/oml.sh` |

## 9. Cost

Per frame, `n` = bytes of one node's block, `m` = bytes of the lines that meet the damage.

| Situation | Today | Proposed |
|---|---|---|
| Nothing changed | The window is not dirty, the frame is skipped | Same; no node is touched |
| A clock digit changes (same width) | `snprintf` O(n), `SetText` copy O(n), `tokenize` O(n) plus a vector allocation, then a whole-window repaint: every run measured and drawn, O(n) twice | Copy O(len v) in the setter. In the frame: shape the value O(len v); draw the line that holds it, O(m) shaping, pixel writes only inside the damage cells |
| A value changes width | same as above | O(len v + rest of the line); center/right O(line); wrap change O(n) once |
| Window resized / rotated / theme changed | full repaint, full re-tokenize on content change | one relayout per node, O(n), when the key misses; then cached |
| Many `set_slot` calls between two frames | each one rebuilds the string | each one a copy of at most `cap` bytes; one relayout |

No O(n²) per frame: the block decoder is a single forward walk, the greedy wrap is the existing single pass (it remembers the last break, so a wrap does not re-measure), style depth is bounded by 4, slot lookup is an index, validation and parsing are single-pass and run once per bind or per new content, and the damage union is O(1) per node. The retained layout removes the repeated layout cost completely for unchanged nodes.

Memory per node, estimated from field sizes (not measured):
- Block: in flash or PSRAM, shared. The example above is 46 bytes.
- Node state: key (about 32 bytes), `fb_block_info_t` with the slot table (about 8 bytes per slot + 16), slot positions (16 per slot), slot values (`cap` per slot, twice for the pending copy).
- Retained lines: 20 bytes per line (`fb_text_line_t`), allocated for the lines the box can show (E3). A 2-line clock is about 40 bytes; the fixed 24-line array (about 540 bytes) is the cap for a long block.
- A watch face of 3 nodes with 4 short slots is on the order of 1 KB. A browser page is one node with a large block and a windowed layout (24 lines at a time, resumed from a cursor when scrolling).

## 10. References, in a few lines each

The LVGL points are from its documentation (9.1 to 9.5, read today). The Pango and HTML points are from general knowledge and were not rechecked.

- **LVGL 9 `lv_spangroup`** (docs, 9.1 to 9.5): a span group holds spans, each with its own text and its own `lv_style_t` (color, font, decor); text is plain, with no markup in it. Changing a span means calling the refresh function (`lv_spangroup_refr_mode`, `lv_spangroup_refresh` in 9.5), which invalidates the widget and recomputes the size of the whole group. Styles (`lv_style_t`) are shared by reference and added to objects, with local overrides. So: same separation of text and style that this spec uses, but invalidation is per widget, and there is no slot concept (you change a span's text). The spec's named styles resemble `lv_style_t`; its slots and partial damage go further than the spangroup.
- **Pango** (`PangoLayout`, `PangoAttrList`): text is a plain UTF-8 string and attributes are byte ranges over it (`start_index`, `end_index`); `pango_parse_markup` turns `<span foreground=...>` markup into a plain string plus an attribute list. That is the same split as here (authoring syntax compiled to content plus formatting, nothing parsed at layout time), with ranges instead of push/pop segments. Segments were chosen because a blob can be walked in one forward pass without range lookups and an edit to a slot does not shift ranges.
- **HTML DOM / CSS line boxes**: text nodes hold character data and never reparse it (`textContent` is plain; `innerHTML` parses and is the injection route), element and text nodes form a tree, and a change invalidates layout from the nearest affected block down and repaints the changed area. Slots are text nodes whose data is swapped; the layout cache and "relayout from this line" are the same idea at line-box level. The spec leaves out the CSS cascade (selectors, specificity), inheritance beyond the push stack, and floats.

## 11. Verification plan and order of work

Tests (host, same style as the other host tests: ASan/UBSan, build line in the file header; every mutation named):
- Golden vectors: each op's hex, and the example in 3.6.
- Validator: every rule in 3.5 with one passing and one failing blob; off-by-one lengths at every boundary; shortest-form and indefinite-length rejection.
- Fuzz: random bytes and random bit/byte mutations of valid blocks, on a heap buffer of exactly `len` bytes, with ASan: no read outside, always terminates, validate and decoder agree.
- Rendering: a block renders the same pixels as the same content through the string path (the regression anchor, since the engine is shared); mixed sizes and fonts in one line; underline and strike.
- Retained layout: after random slot updates, the incremental layout equals a fresh layout; the damage rect covers every pixel that differs between the frame before and a full repaint.
- Injection: slot values and text with `<|`, ESC sequences, PUA codepoints, `&lt;` and NUL render literally.
- OML: the parser against the golden hex; the same source through the builder gives the same bytes; error cases with line and column.
- Compositor: random node damage inside random window stacks equals the painter's algorithm (as in `test_compose_host.cpp`).

Order (each step buildable and tested on its own):
0. **Approved, do first:** set `fb_text_style_t.markup` default to false (and `FB_TEXT_STYLE_DEFAULT`), so external text can no longer carry ESC commands.
1. Block format: structs, enums, validator, decoder, builder, host test with fuzz.
2. Engine: E1..E4 (block source, per-item size/font, external lines and cursor, underline/strike), host test against the string path.
3. `TextNode`, layout cache, slots, `ui_w_invalidate`.
4. Compositor damage rect.
5. OML parser, host tool, `.oml` for the existing screens.
6. MWenv switches to blocks; the tokenizer, `TagType`, `Tstate`, `FB_TXT_*` and `style.markup` are removed. Approved (0.1 #8). No converter.
7. `mwenv_dom` block and slot ops.

## 12. Questions

Closed. See section 0.1. Do not reopen these without a new note:

1. OML / `.oml`.
2. Real theme fields, including extra accents and background tints.
3. Bold and italic draw nothing.
4. Paragraph children, spacing from the style.
5. Bound slots (pointer, type, format, period) plus push `set_slot`. Newlines in values do not wrap unless `multiline`.
6. One C++ parser on host and device.
7. Scroll box of fixed-width pages; only the visible page is loaded.
8. Delete the old markup. No converter.
9. Toolbar and boot stay plain, with `TODO: unfuck this`.
10. Per-layer damage rect: yes.
11. `UI_W_TEXT` on the existing widget tree. No redo.
