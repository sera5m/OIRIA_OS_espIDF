#include "MWenv.hpp"
#include "wenv_rotate.hpp"
#include "os_code/core/rShell/rshell_appmanager.hpp"

#include <math.h>
#include <string.h>
#include <algorithm>
#include <string_view>

#include "esp_task_wdt.h"
#include "hardware/wiring/wiring.h"
#include "os_code/core/window_env/icons/adafruit_icons.h"   // epd_bmp_wifi_full, epd_bmp_bat_full (toolbar icons)
#include "os_code/core/window_env/icons/icon_draw.h"         // icon_draw_1bit (Toolbar::DrawToolBar)
#include "hardware/drivers/lcd/fb/fb_oml.h"
#include "hardware/drivers/lcd/fb/fb_block.h"

static const char *TAG = "MWenv";

TaskHandle_t core2TaskHandle = NULL;

 volatile bool g_display_dirty=0;           // set by WindowManager
 volatile uint32_t g_last_display_time=0;

toolbarconfig g_defaultToolbarConfig = {
    .tb_overlay = false,
    .tb_update_hz = 2,
    .tb_rot = 1,
    .showToolbar = true,
    .disableTouch = false,
    .expandsDownOnTap = false,
    .ref_iconptrs = {nullptr},
    .icons_shown = static_cast<toolbar_items_t>(0),
    .color = 0x2104
};


std::shared_ptr<Canvas> Window::AddCanvas(const CanvasCfg& cfg) {
    // Create canvas with this window as parent
    CanvasCfg canvasCfg = cfg;
    canvasCfg.parentWindow = this;
    
    m_canvas = Canvas::Create(canvasCfg);
    if (m_canvas) {
        dirty = true;
        ESP_LOGI(TAG, "Canvas added to window");
    }
    return m_canvas;
}

void Window::RemoveCanvas() {
    m_canvas.reset();
    dirty = true;
}

void Window::DrawCanvas() {
    if (m_canvas) {
        m_canvas->Draw();
    }
}
////=================================

Window::~Window() {
    ESP_LOGI(TAG, "Window '%s' destructor called", Currentcfg.name);

    // === Critical: Clean up heavy resources first ===
    ClearText();                    // clears content + cachedChunks + isTokenized

    // Reset tokenized state explicitly
    isTokenized = false;
    if (last_content.capacity() > 0) last_content.clear();  // if you added last_content

    // Widget tree
    if (root) { ui_w_free(root); root = nullptr; }

    // Canvas
    if (m_canvas) {
        m_canvas->ClearShapes();
        RemoveCanvas();  // or just let shared_ptr die
    }

    // Background tile (PSRAM)
    if (bgTile) {
        bgTile.reset();  // explicit, though shared_ptr would handle it
    }

    // Mark as dead so WindowManager can prune it safely
    visibility_.store(WIN_VIS_HIDDEN, std::memory_order_release);
    dirty = false;
if (text_mtx) { vSemaphoreDelete(text_mtx); text_mtx = nullptr; }

    ESP_LOGI(TAG, "Window '%s' fully cleaned up", Currentcfg.name);
    
}

/* Bakes the tile for the current pattern, colors, rotation and framebuffer
   byte order, only when one of them changed. */
void Window::setupBackgroundTile() {
    (void)prepare_bg_tile();
}

esp_err_t Window::prepare_bg_tile() {
    const uint16_t tile_px = win_draw_cfg_default.bg_tile_px;
    if (!bgTile) {
        bgTile = std::make_shared<PsramBackgroundTile>(tile_px, tile_px);
    }
    if (!bgTile || !bgTile->allocated) return ESP_ERR_NO_MEM;

    const uint8_t rot = wi_sizing.rotation & 3;
    // Only regenerate if something actually changed
    // (rotation and byte order count too: a tile baked for another rotation
    //  or for the other panel byte order shows the wrong pixels)
    if (bgTileValid &&
        bgTile->pbt_cfg.fill_type == win_backgroundpattern &&
        bgTile->primaryColor == bgPrimaryColor &&
        bgTile->secondaryColor == bgSecondaryColor &&
        bgTileRotation == rot &&
        bgTileSwapped == lcd_byteswap) {
        return ESP_OK;
    }

    bgTileValid = false;
    bgTile->pbt_cfg.fill_type = win_backgroundpattern;
    bgTile->generate_pattern(win_backgroundpattern, bgPrimaryColor, bgSecondaryColor);
    // generate_pattern works in host order; blit_tile_clipped() copies raw
    // words into the framebuffer, so convert once here (fb_draw.h contract).
    lcd_swap_buffer(bgTile->pseudoframebuffer,
                    (size_t)bgTile->pbt_cfg.tileSize_x * bgTile->pbt_cfg.tileSize_y);
    const esp_err_t err = rotate_bg_tile(rot);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "'%s': tile rotation failed (%s), solid fill instead",
                 Currentcfg.name, esp_err_to_name(err));
        return err;
    }

    // Update last-known values
    lastBackgroundPattern = win_backgroundpattern;
    lastPrimaryColor      = bgPrimaryColor;
    lastSecondaryColor    = bgSecondaryColor;
    bgTileRotation        = rot;
    bgTileSwapped         = lcd_byteswap;
    bgTileValid           = true;

    ESP_LOGI(TAG, "Background tile regenerated: pattern %d, primary=0x%04X, secondary=0x%04X, rot=%d",
             (int)win_backgroundpattern, bgPrimaryColor, bgSecondaryColor, (int)rot);
    return ESP_OK;
}

/* Rotate the baked tile in place the same way the window rotates: tile pixel
   (tx, ty) goes to wenv_rot_point(tx, ty, TW, TH, rot). Sets bgTileW/H to the
   rotated size (swapped at 90/270). */
esp_err_t Window::rotate_bg_tile(int rot) {
    const int TW = bgTile->pbt_cfg.tileSize_x;
    const int TH = bgTile->pbt_cfg.tileSize_y;
    int rw = TW, rh = TH;
    if ((rot & 3) != 0) {
        const size_t bytes = (size_t)TW * TH * sizeof(uint16_t);
        uint16_t* tmp = (uint16_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!tmp) tmp = (uint16_t*)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!tmp) return ESP_ERR_NO_MEM;
        const esp_err_t err = wenv_rotate_tile(bgTile->pseudoframebuffer, TW, TH, rot, tmp, &rw, &rh);
        heap_caps_free(tmp);
        if (err != ESP_OK) return err;
    }
    bgTileW = (uint16_t)rw;
    bgTileH = (uint16_t)rh;
    return ESP_OK;
}


void Window::calculateLogicalDimensions()
{
    const int rot   = wi_sizing.rotation & 3;
    const int rawW  = wi_sizing.Width;
    const int rawH  = wi_sizing.Height;

    // Same logic as in WinDraw()
    logicalW = (rot % 2 == 0) ? rawW : rawH;
    logicalH = (rot % 2 == 0) ? rawH : rawW;
}



Window::Window(const WindowCfg& cfg, const std::string& initialContent)
    : content(stdpsram::String(initialContent.begin(), initialContent.end())),
      Initialcfg(cfg),
      Currentcfg(cfg),
      w_font_info(ui_font(UI_FONT_8))   // fallback face
{
    text_mtx = xSemaphoreCreateMutex();
    // Make sure name is null-terminated
    Currentcfg.name[sizeof(Currentcfg.name) - 1] = '\0';


	bool enable_refresh_override=0;
		
    // Sync sizing & colors
    wi_sizing.Xpos     = Currentcfg.Posx;
    wi_sizing.Ypos     = Currentcfg.Posy;
    wi_sizing.Width    = Currentcfg.win_width;
    wi_sizing.Height   = Currentcfg.win_height;
    wi_sizing.rotation = Currentcfg.win_rotation;

    // Style is the source of truth for colors. Cfg values seed it.
    style = ui_style_dark();
    if (Currentcfg.BgColor)       style.bg     = Currentcfg.BgColor;
    if (Currentcfg.BorderColor)   style.border = Currentcfg.BorderColor;
    if (Currentcfg.WinTextColor)  style.fg     = Currentcfg.WinTextColor;

    win_internal_color_background = style.bg;
    win_internal_color_border     = style.border;
    win_internal_color_text       = style.fg;
    win_internal_textsize_mult    = Currentcfg.TextSizeMult;

    UpdateTickRate          = Currentcfg.UpdateRate;
    win_internal_optionsBitmask = Currentcfg.optionsbitmask;

    // Background pattern and colors
    win_backgroundpattern   = cfg.backgroundType;
    bgPrimaryColor          = win_internal_color_background;
    bgSecondaryColor        = Currentcfg.Bg_secondaryColor;
    //fontdata w_font_info=ft_AVR_classic_6x8; //we'll just set this here as a default... 
    // Create small fixed-size tile (32×32 is perfect for repeating patterns)
    bgTile = std::make_shared<PsramBackgroundTile>(win_draw_cfg_default.bg_tile_px,
                                                   win_draw_cfg_default.bg_tile_px);

   
    calculateLogicalDimensions();
}



void Window::set_position(uint16_t x, uint16_t y, bool interpolate) {
    // Geometry is window manager state: change it under its lock, so a frame
    // or a hit test never sees half of a move.
    WindowManager& wm = WindowManager::getInstance();
    WindowManager::Lock guard(wm);
    if (wi_sizing.Xpos == x && wi_sizing.Ypos == y) return;
    wm.invalidate_vis_cache();
    const WenvRect old_rect = screen_rect();
    
    wi_sizing.Xpos = x;
    wi_sizing.Ypos = y;
    
    // TODO: Add interpolation here if interpolate == true
    // (animate movement over several frames)
    
    dirty = true;
    content_damage_set_ = false;   /* a move repaints the whole window */
    ESP_LOGI(TAG, "Window moved to (%d, %d)", x, y);
    //gotta clear the screen now, it's ass and leaves shit left on the screen all fucking over
    // Only the exposed part (old rect minus new rect) gets the background
    // again; the compositor then redraws every window that overlaps it.
    // A bare fb_clear(0x0000) here wiped the background and left the other
    // windows blank.
    if (is_shown()) wm.invalidate_exposed(old_rect, screen_rect());
}

/* A layer change reorders the stack: every window that overlaps this one may
   now be above or below it, so its whole rect is damage (the compositor
   repaints each layer there, visible parts only). Marking only this window
   dirty left a lowered window's pixels on top of the windows now above it. */
static void damage_restack(Window& w) {
    if (!w.is_shown()) return;
    const WenvRect r = w.screen_rect();
    WindowManager::getInstance().invalidate_background_rect(r.x, r.y, r.w, r.h);
}

void Window::set_layer(uint8_t layer) {
    if (layer == OS_LAYER) {
        ESP_LOGW(TAG, "layer 255 is reserved for the OS; use claim_os_layer()");
        return;
    }
    WindowManager::Lock guard(WindowManager::getInstance());
    if (Initialcfg.Layer != layer) damage_restack(*this);
    Initialcfg.Layer = layer;
    dirty = true;
    ESP_LOGI(TAG, "Window layer changed to %d", layer);
}

void Window::claim_os_layer() {
    WindowManager::Lock guard(WindowManager::getInstance());
    if (Initialcfg.Layer != OS_LAYER) damage_restack(*this);
    Initialcfg.Layer = OS_LAYER;
    dirty = true;
    ESP_LOGI(TAG, "OS layer claimed");
}

void Window::set_size(uint16_t width, uint16_t height) {
    WindowManager& wm = WindowManager::getInstance();
    WindowManager::Lock guard(wm);
    if (wi_sizing.Width == width && wi_sizing.Height == height) return;
    wm.invalidate_vis_cache();
    const WenvRect old_rect = screen_rect();
    
    wi_sizing.Width = width;
    wi_sizing.Height = height;
    
    calculateLogicalDimensions();
    dirty = true;
    // A shrink exposes background; a grow exposes nothing (old minus new is empty).
    if (is_shown()) wm.invalidate_exposed(old_rect, screen_rect());
    ESP_LOGI(TAG, "Window resized to %dx%d", width, height);
}







void Window::LocalToScreen(int lx, int ly, int& sx, int& sy)
{
    int rx, ry;
    wenv_rot_point(lx, ly, wi_sizing.Width, wi_sizing.Height, wi_sizing.rotation, rx, ry);
    sx = currentPhysX + rx;
    sy = currentPhysY + ry;
}

void Window::get_physical_bounds(int& out_x, int& out_y, int& out_w, int& out_h) {
    const int rot = wi_sizing.rotation & 3;
    const int rawW = wi_sizing.Width;
    const int rawH = wi_sizing.Height;
    
    // Rotated dimensions
    out_w = (rot % 2 == 0) ? rawW : rawH;
    out_h = (rot % 2 == 0) ? rawH : rawW;
    
    // Rotated position offset
    int offsetX, offsetY;
    wenv_rot_point(0, 0, rawW, rawH, rot, offsetX, offsetY);
    out_x = wi_sizing.Xpos - offsetX;
    out_y = wi_sizing.Ypos - offsetY;
    
    // Clamp to screen (same as WinDraw)
    out_x = std::max(0, std::min(out_x, v_env.clamped_screen_dim_w - out_w));
    out_y = std::max(0, std::min(out_y, v_env.clamped_screen_dim_h - out_h));
}
WenvRect Window::screen_rect() {
    int x = 0, y = 0, w = 0, h = 0;
    get_physical_bounds(x, y, w, h);
    return WenvRect{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
}
// Helper function (add to MWenv.cpp or a utils header)
[[maybe_unused]] static int16_t parse_int(const stdpsram::String& str, int base) {
    int16_t result = 0;
    bool negative = false;
    size_t i = 0;

    if (str.empty()) return 0;

    if (str[0] == '-') {
        negative = true;
        ++i;
    }

    while (i < str.size()) {
        char c = str[i++];
        int digit;
        if (c >= '0' && c <= '9')      digit = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (base == 16 && c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else break;

        result = result * base + digit;
    }

    return negative ? -result : result;
}

// Then in tokenize():
/*
//christ i have nothing but contempt for this part of code. how the fuck are these stupid fucking words and gybberish i'm typing making up a text tokenizer 
//how the fuck does linux do this shit
int val = parse_int(inside.substr(5));  // for size=
int16_t x = parse_int(inside.substr(4, comma - 4));
int16_t y = parse_int(inside.substr(comma + 1));
*/
// Helper: parse integer from stdpsram::String substring (no exceptions, fallback to default)


// Anonymous namespace = visible only in this .cpp file


// ====================== FAST UI8 TO 2 CHARS ======================
inline void ui8Tostr(uint8_t v, std::string& out, size_t pos = std::string::npos) {
    static const char digits[] = "0123456789";
    uint8_t tens = (static_cast<uint16_t>(v) * 205U) >> 11;
    uint8_t ones = v - tens * 10U;

    if (pos == std::string::npos) {
        out.push_back(digits[tens]);
        out.push_back(digits[ones]);
    } else {
        if (pos + 2 > out.size()) out.resize(pos + 2);
        out[pos] = digits[tens];
        out[pos + 1] = digits[ones];
    }
}



// ====================== FASTER PARSERS ======================

int safe_parse_int(std::string_view str, int default_val) {
    if (str.empty()) return default_val;

    int sign = 1;
    size_t i = 0;

    if (str[0] == '-') { sign = -1; ++i; }
    else if (str[0] == '+') { ++i; }

    int result = 0;
    bool digits_found = false;

    while (i < str.size()) {
        char c = str[i];
        if (c < '0' || c > '9') break;
        result = result * 10 + (c - '0');
        digits_found = true;
        ++i;
    }

    return digits_found ? result * sign : default_val;
}

uint16_t safe_parse_color(std::string_view str, uint16_t default_val) {
    if (str.empty()) return default_val;

    size_t start = 0;
    int base = 10;

    if (str.size() >= 2 && str[0] == '0' && (str[1] == 'x' || str[1] == 'X')) {
        base = 16;
        start = 2;
    }

    uint32_t result = 0;
    bool digits_found = false;

    for (size_t i = start; i < str.size(); ++i) {
        char c = str[i];
        int digit = -1;

        if (c >= '0' && c <= '9')      digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;

        if (digit == -1) break;

        result = result * base + digit;
        digits_found = true;

        if (result > 0xFFFF) return default_val;
    }

    return digits_found ? static_cast<uint16_t>(result) : default_val;
}

// ====================== IMPROVED TOKENIZER ======================

stdpsram::Vector<TextChunk> Window::tokenize(const stdpsram::String& input)
{
    /* <|...|> is not a command. One plain run, so a file name cannot recolor
       the rest of the window (spec 0.1 #8). The bytes are drawn as written. */
    stdpsram::Vector<TextChunk> chunks;
    if (input.empty()) return chunks;
    PlainTextRef ref{0, static_cast<uint32_t>(input.length())};
    chunks.emplace_back(ref);
    return chunks;
}

stdpsram::Vector<TextChunk> Window::tokenize(const std::string& input)
{
    return tokenize(stdpsram::String(input.begin(), input.end()));
}


// ──────────────────────────────────────────────
// WinDraw() – logical origin fixed at (Posx, Posy) for ALL rotations
// ──────────────────────────────────────────────


//todo: draw a rect for the -[]x thing windows have at the top, plus their name in the middle
//i guess i can do this via using a miniturized version of the blit function, using three bitmaps with seperate colrors i think

//differ to generate tile if it is not valid, then if it is valid, draw on screen
//is it normal? 
//looks like it's valid, tile that motherfucker into the right positions in psram
//get the size of this window, and it's rotation, then tile by puking it into the sram.
// we'll need to cut it off, because they're 32*32 tiles, which are 2d, but the arrays are 1d
//so we'll just get the buffer width(relative because the coord space) and see the "width/height remaining" so if we hit the end, we say "oh, skip (32-remaining) pixels in our pseudoframebuffer tile"
//then we return to the NEXT line and do it again
//i should add a check to make sure we don't regen the pattern every time we draw, i'lljust check if it's changed. eg LastDraw=!pattern_this_draw
//it does not exist, presumably because it didn't exist when this window started existing
//create a new one and bind it to our psram reference
//create the background tile and set our object pointer to it
//whatever the fresh hell it may be
//okay now try again to push it
    
void Window::HaltDrawing() {
    drawing_halted = true;
    dirty = false;
    ESP_LOGW(TAG, "Window '%s' drawing halted", Currentcfg.name);
}

void Window::ResumeDrawing() {
    drawing_halted = false;
    dirty = true;
}

void Window::set_visibility(WindowVisibility v) {
    if (v >= WIN_VIS_COUNT) {
        ESP_LOGE(TAG, "set_visibility: invalid state %d for window '%s'", (int)v, Currentcfg.name);
        return;
    }
    WindowManager& wm = WindowManager::getInstance();
    WindowManager::Lock guard(wm);
    if (visibility_.exchange(v, std::memory_order_acq_rel) == v) return;
    wm.invalidate_vis_cache();
    dirty = true;   // repaints when it is shown again; a hidden window is skipped by UpdateAll
}

void Window::hide() {
    WindowManager::Lock guard(WindowManager::getInstance());   // state test + change as one step
    switch (get_visibility()) {
        case WIN_VIS_SHOWN:
        case WIN_VIS_SUSPENDED_BY_FULLSCREEN:
            /* From SUSPENDED the state becomes HIDDEN, so the fullscreen
               restore does not bring the window back. */
            set_visibility(WIN_VIS_HIDDEN);
            {
                // Clear the pixels it left: background over its rect, then
                // the windows under it redraw.
                const WenvRect r = screen_rect();
                WindowManager::getInstance().invalidate_background_rect(r.x, r.y, r.w, r.h);
            }
            break;
        case WIN_VIS_HIDDEN:
            break;
        default:
            ESP_LOGE(TAG, "hide: unknown visibility state on window '%s'", Currentcfg.name);
            break;
    }
}

void Window::show() {
    WindowManager::Lock guard(WindowManager::getInstance());   // state test + change as one step
    switch (get_visibility()) {
        case WIN_VIS_HIDDEN:
            set_visibility(WIN_VIS_SHOWN);
            break;
        case WIN_VIS_SUSPENDED_BY_FULLSCREEN:
            /* Fullscreen ends by itself and shows the window then. */
            ESP_LOGD(TAG, "show: window '%s' is suspended by fullscreen; it returns when fullscreen ends",
                     Currentcfg.name);
            break;
        case WIN_VIS_SHOWN:
            break;
        default:
            ESP_LOGE(TAG, "show: unknown visibility state on window '%s'", Currentcfg.name);
            break;
    }
}

// Text bounds fix for prior recurring issue
//
// Problem:
//   Layout assumes ink is [cursor .. cursor+width] x [cursor .. cursor+height]
//   in *logical* +X/+Y.  fb_draw_text with angle grows ink along (ax,ay)/(ux,uy).
//   At size>=2 that box sticks out of the window (often "above" after rot=1).
//
// Fix:
//   1. Know the screen-space AABB of a run for each angle
//   2. Shift (sx,sy) so the full AABB stays inside the window physical rect
//   3. Keep logical clamp so soft-wrap / line advance still work
// =============================================================================

// ---------------------------------------------------------------------------
// Helper: screen AABB of a text run for a given fb_draw_text angle
//   origin (ox,oy) = the (x,y) you pass to fb_draw_text
//   run_w  = fb_text_width(...) * size   (advance direction extent; was strlen * glyph_w * size)
//   run_h  = line height * size           (glyph-row direction extent)
// ---------------------------------------------------------------------------
static inline void text_run_aabb(
    uint8_t angle, int ox, int oy, int run_w, int run_h,
    int& out_x0, int& out_y0, int& out_x1, int& out_y1)
{
    switch (angle & 0x1F) {
        case 4:  // 90°  advance +Y, glyph rows -X
            out_x0 = ox - run_h;
            out_y0 = oy;
            out_x1 = ox;
            out_y1 = oy + run_w;
            break;
        case 8:  // 180° advance -X, glyph rows -Y
            out_x0 = ox - run_w;
            out_y0 = oy - run_h;
            out_x1 = ox;
            out_y1 = oy;
            break;
        case 12: // 270° advance -Y, glyph rows +X
            out_x0 = ox;
            out_y0 = oy - run_w;
            out_x1 = ox + run_h;
            out_y1 = oy;
            break;
        default: // 0°   advance +X, glyph rows +Y
            out_x0 = ox;
            out_y0 = oy;
            out_x1 = ox + run_w;
            out_y1 = oy + run_h;
            break;
    }
}

// Shift origin so the run AABB sits inside [winX, winX+winW) x [winY, winY+winH)
static inline void fit_text_origin_in_window(
    uint8_t angle, int& ox, int& oy,
    int run_w, int run_h,
    int winX, int winY, int winW, int winH)
{
    int x0, y0, x1, y1;
    text_run_aabb(angle, ox, oy, run_w, run_h, x0, y0, x1, y1);

    if (x0 < winX)           ox += (winX - x0);
    if (y0 < winY)           oy += (winY - y0);
    if (x1 > winX + winW)    ox -= (x1 - (winX + winW));
    if (y1 > winY + winH)    oy -= (y1 - (winY + winH));
}

bool Window::is_opaque() const {
    return !(win_internal_optionsBitmask & WIN_OPT_TRANSPARENCY) &&
           win_backgroundpattern != BgFillType::Transparent;
}

/* Once per frame, before any painting. Geometry first, so everything drawn
   this frame (text, canvas, widgets) uses this frame's position. */
WenvComposeLayer Window::begin_frame(bool force) {
    //  ensure any position changes actually fuckin propogate
    // (per window now: the statics were shared by every window, so with two
    //  windows this logged a "position change" on every call)
    const bool moved = (last_logged_x_ != wi_sizing.Xpos || last_logged_y_ != wi_sizing.Ypos);
    if (moved) {
        ESP_LOGI(TAG, "Window '%s' position changed from (%d,%d) to (%d,%d)",
                 Currentcfg.name, last_logged_x_, last_logged_y_, wi_sizing.Xpos, wi_sizing.Ypos);
        last_logged_x_ = wi_sizing.Xpos;
        last_logged_y_ = wi_sizing.Ypos;
        content_damage_set_ = false;
    }

    calculateLogicalDimensions();
    frame_.rot  = wi_sizing.rotation & 3;
    frame_.rawW = wi_sizing.Width;
    frame_.rawH = wi_sizing.Height;
    get_physical_bounds(frame_.x, frame_.y, frame_.w, frame_.h);
    currentPhysX = (uint16_t)frame_.x;
    currentPhysY = (uint16_t)frame_.y;

    const bool halted = drawing_halted.load(std::memory_order_acquire);
    //changed, highlighted window will NOT allow early ret
    frame_.redraw = !halted && (force || dirty || window_highlighted || enable_refresh_override);

    if (!halted) {
        frame_.tile_ok = (win_backgroundpattern != BgFillType::Solid &&
                          win_backgroundpattern != BgFillType::Transparent &&
                          prepare_bg_tile() == ESP_OK);
        if (window_highlighted) {
            // Only update the border color every 10 frames
            if (++blink_frames_ >= win_draw_cfg_default.highlight_blink_frames) {
                // Every 10th frame, toggle the blink state
                TenthTick = !TenthTick;
                blink_frames_ = 0;
            }
        }
    }

    if (root)
        ui_w_poll(root, (uint32_t)(esp_timer_get_time() / 1000));

    WenvComposeLayer layer;
    layer.rect   = WenvRect{(int16_t)frame_.x, (int16_t)frame_.y, (int16_t)frame_.w, (int16_t)frame_.h};
    layer.opaque = is_opaque();
    layer.halted = halted;
    layer.redraw = frame_.redraw;
    /* Empty damage means the whole rect. A slot tick sets just its box. */
    if (frame_.redraw && content_damage_set_ && !moved && !force &&
        !window_highlighted && !content_dirty && !enable_refresh_override.load()) {
        layer.damage = WenvRect{
            (int16_t)(frame_.x + content_damage_.x),
            (int16_t)(frame_.y + content_damage_.y),
            content_damage_.w,
            content_damage_.h};
    }
    content_damage_set_ = false;
    return layer;
}

void Window::end_frame() {
    if (!frame_.redraw) return;
    dirty = false;
    lastUpdateTime = esp_timer_get_time();
}

/* Window body. Opaque bodies write every pixel of the rect (the compositor
   relies on that). */
void Window::paint_body() {
    const int physX = frame_.x, physY = frame_.y, physW = frame_.w, physH = frame_.h;

    if (win_backgroundpattern == BgFillType::Transparent) {
        // Nothing under the content: what is below shows through. (The tile
        // was blitted here before, but generate_pattern() never fills it for
        // Transparent, so that copied uninitialized PSRAM.)
        return;
    }
    if (win_backgroundpattern == BgFillType::Solid || !frame_.tile_ok) {
        // Solid, or the fallback when the tile could not be made.
        fb_rect(true, 1, physX, physY, physW, physH,
                win_internal_color_background, win_internal_color_border);
        return;
    }

    // Tiled body. The tile was rotated with the window when it was baked
    // (prepare_bg_tile), and the grid is placed so that the tile cell holding
    // local (0, 0) lands where the rotation puts it. Every screen pixel then
    // shows the same tile pixel as the rotated local tiling would, and the
    // grid covers the whole physical rect for every rotation.
    // (It rotated only each tile's top-left corner and copied the tile
    //  unrotated, so at 90/270 the corners landed outside the rect and those
    //  tiles were clipped away.)
    const int TW = bgTileW, TH = bgTileH;
    int sx0 = physX, sy0 = physY;
    wenv_tile_grid_start(physX, physY, frame_.rawW, frame_.rawH, frame_.rot,
                         bgTile->pbt_cfg.tileSize_x, bgTile->pbt_cfg.tileSize_y, &sx0, &sy0);
    for (int sy = sy0; sy < physY + physH; sy += TH) {
        for (int sx = sx0; sx < physX + physW; sx += TW) {
            blit_tile_clipped(sx, sy, physX, physY, physW, physH,
                              framebuffer, bgTile->pseudoframebuffer, TW, TH);
        }
    }
}

void Window::paint_text() {
    if (use_block_) return;   /* the widget tree draws the block */
    const int physX = frame_.x, physY = frame_.y;
    const int rot = frame_.rot, rawW = frame_.rawW, rawH = frame_.rawH;

    // text_mtx is held for the whole text pass: the chunks point into
    // `content`, and SetText/AppendText on another task would reallocate it
    // under the reads.
    if (text_mtx) xSemaphoreTake(text_mtx, portMAX_DELAY);
    if (content_dirty || !isTokenized) {
        cachedChunks.clear();
        {
            auto fresh = tokenize(content);
            cachedChunks.swap(fresh);
        }
        isTokenized   = true;
        content_dirty = false;
    }

    Tstate.color = win_internal_color_text;
    Tstate.size  = Currentcfg.TextSizeMult;
    if (Tstate.size < 1) Tstate.size = 1;
    Tstate.underline = Tstate.strikethrough = Tstate.bold = Tstate.italic = false;
    Tstate.highlight_bg = 0;

    const int text_rot_flag = (rot & 3) * 4;   // 0,4,8,12
    // Line height from the font (6x8 -> 8). Widths are measured per run with
    // fb_text_width, so variable-width fonts wrap where their glyphs end.
    const int glyph_h = fb_font_line_h(w_font_info);
    const int line_gap = win_draw_cfg_default.text_line_gap;

    // Physical window rect (already rotation-aware via get_physical_bounds /
    // the physX/physY + logicalW/H you compute at the top of WinDraw)
    // (this frame's rect from begin_frame(); currentPhysX/Y used to be the
    //  previous frame's position here, so a moved window drew its text
    //  fitted to the old rect for one frame)
    const int winX = physX;
    const int winY = physY;
    const int winW = (rot % 2 == 0) ? rawW : rawH;
    const int winH = (rot % 2 == 0) ? rawH : rawW;

    // Logical padding – at least 2, and never smaller than half a glyph at
    // current size so the first line cannot start with ink outside the box.
    const int pad = win_draw_cfg_default.text_pad;
    const int max_local_x = rawW - pad;
    const int max_local_y = rawH - pad;

    int curLX = pad;
    int curLY = pad;
    int line_max_size = Tstate.size;

    for (const auto& chunk : cachedChunks) {
        switch (chunk.kind) {

        case TagType::PlainText: {
            const PlainTextRef* ref = std::get_if<PlainTextRef>(&chunk.content);
            if (!ref || ref->length == 0) break;
            if ((size_t)ref->offset + ref->length > content.size()) break;

            if (Tstate.size > line_max_size)
                line_max_size = Tstate.size;

            const int run_px = fb_text_width(w_font_info, (uint8_t)text_rot_flag,
                                             content.c_str() + ref->offset, ref->length)
                               * Tstate.size;                            // advance dir
            const int run_py = glyph_h * Tstate.size;                    // glyph-row dir

            // Soft-wrap in logical space
            if (curLX > pad && curLX + run_px > max_local_x) {
                curLX = pad;
                curLY += glyph_h * line_max_size + line_gap;
                line_max_size = Tstate.size;
            }

            // Past bottom of logical window – stop
            if (curLY + run_py > max_local_y && curLY > pad)
                break;

            int drawLX = (curLX < pad) ? pad : curLX;
            int drawLY = (curLY < pad) ? pad : curLY;

            int rx, ry;
            wenv_rot_point(drawLX, drawLY, rawW, rawH, rot, rx, ry);
            int sx = physX + rx;
            int sy = physY + ry;

            // *** KEY FIX: pull origin so full ink stays inside window ***
            fit_text_origin_in_window(
                (uint8_t)text_rot_flag, sx, sy,
                run_px, run_py,
                winX, winY, winW, winH
            );

            // The run is drawn straight from `content` (bytes and length),
            // so no per-run copy into a std::string any more. markup is off:
            // window text has its own tags (tokenize), and an ESC byte in
            // it is drawn as a control character, as before.
            fb_text_style_t st = fb_text_style(w_font_info, Tstate.color);
            st.angle = (uint8_t)text_rot_flag;
            st.size = (uint8_t)Tstate.size;
            st.draw_bg = (Tstate.highlight_bg != 0);
            st.bg_color = Tstate.highlight_bg ? Tstate.highlight_bg : win_internal_color_background;
            st.markup = false;
            fb_draw_text_n(sx, sy, content.c_str() + ref->offset, ref->length, &st);

            curLX += run_px;
            if (curLX > max_local_x) {
                curLX = pad;
                curLY += glyph_h * line_max_size + line_gap;
                line_max_size = Tstate.size;
            }
            break;
        }

        case TagType::LineBreak:
            curLX = pad;
            curLY += glyph_h * line_max_size + line_gap;
            line_max_size = Tstate.size;
            break;

        case TagType::PosChange:
            if (auto* p = std::get_if<PosTag>(&chunk.content)) {
                curLX = std::max(pad, std::min((int)p->x, max_local_x));
                curLY = std::max(pad, std::min((int)p->y, max_local_y));
                line_max_size = Tstate.size;
            }
            break;

        case TagType::SizeChange:
            if (auto* p = std::get_if<SizeTag>(&chunk.content)) {
                int s = p->value;
                if (s >= 1 && s <= win_draw_cfg_default.text_size_max) {
                    Tstate.size = s;
                    if (s > line_max_size) line_max_size = s;
                }
            }
            break;

        case TagType::ColorChange:
            if (auto* p = std::get_if<ColorTag>(&chunk.content))
                Tstate.color = p->value;
            break;

        case TagType::HighlightChange:
            if (auto* p = std::get_if<HighlighterTag>(&chunk.content))
                Tstate.highlight_bg = p->enabled ? p->color : 0;
            break;

        case TagType::UnderlineToggle:     Tstate.underline = true;  break;
        case TagType::UnderlineOff:        Tstate.underline = false; break;
        case TagType::StrikethroughToggle: Tstate.strikethrough = true;  break;
        case TagType::StrikethroughOff:    Tstate.strikethrough = false; break;
        case TagType::BoldToggle:          Tstate.bold = true;  break;
        case TagType::BoldOff:             Tstate.bold = false; break;
        case TagType::ItalicToggle:        Tstate.italic = true;  break;
        case TagType::ItalicOff:           Tstate.italic = false; break;
        case TagType::None:                break;
        default:
            ESP_LOGE(TAG, "paint_text: '%s' has an unknown chunk kind %d, skipped",
                     Currentcfg.name, (int)chunk.kind);
            break;
        }
    }

    if (text_mtx) xSemaphoreGive(text_mtx);
}

/* Draws the whole window. The compositor has set the framebuffer clip to
   the pixels that need it, so every fb_* call below is cut to that. */
void Window::paint() {
    const int physX = frame_.x, physY = frame_.y, physW = frame_.w, physH = frame_.h;
    const WinDrawCfg& dc = win_draw_cfg_default;

    // === 1. BACKGROUND ===
    paint_body();

    // === 2. TOP BAR (if enabled) ===
    if (win_internal_optionsBitmask & WIN_OPT_SHOW_TOP_BAR_MENU ||
        Currentcfg.ShowNameAtTopOfWindow) {
        fb_rect(true, 1, physX, physY, physW, dc.top_bar_height,
                win_internal_color_border, win_internal_color_border);
        // (args were shifted: x went into `angle`, y into x, width into y)
        // One line in the bar: no box, so a long name does not wrap into
        // the body (physW - margin was passed as a wrap width, never used).
        fb_text_style_t st = fb_text_style(w_font_info, 0xFFFF);
        st.draw_bg = true;
        st.bg_color = 0x0000;
        fb_draw_text(physX + dc.top_bar_text_dx, physY + dc.top_bar_text_dy,
                     Currentcfg.name, &st);
    }

    // === 3. NORMAL OUTER BORDER (only if not borderless) ===
    if (!Currentcfg.borderless) {
        fb_rect(false, 1, physX, physY, physW, physH, 0x0000, win_internal_color_border);
    }

    // === 4. TEXT & CONTENT ===
    paint_text();

    // === 4b. CANVAS / AnimWorld (after bg+text so game layer is visible) ===
    // Must run here: if apps draw the canvas first and then we fill the
    // window background on the next WinDraw, the sprites get wiped.
    DrawCanvas();

    // Widget tree. Drawn after text and canvas so it sits on top.
    // ox/oy is the window's physical origin.
    if (root) {
        ui_w_draw(root, currentPhysX, currentPhysY);
    }

    // === 5. HIGHLIGHT DASHED BORDER (ONLY if window is highlighted) ===
    if (window_highlighted) {
        // Use TenthTick for blinking (now updates 10x slower)
        // (the tick itself is in begin_frame(), once per frame per window;
        //  it was a static shared by all windows)
        const uint16_t border_color = (TenthTick & 1) ? 0x0000 : 0xFFFF;
        fb_rect_border(false, dc.highlight_thickness, physX, physY, physW, physH,
                       Currentcfg.BorderColor,
                       border_color,
                       dc.highlight_dash_px);  // segment_len (dash length)
     //   ESP_LOGI(TAG, "highlighted this window! TenthTick=%d frame=%d", TenthTick, frame_counter);
    } else {
        // no highlight today
    }
    // NO TenthTick toggle here anymore — it's handled above every 10 frames
   // ESP_LOGI(TAG, "highlight=%d TenthTick=%d dirty=%d",  window_highlighted, TenthTick, dirty);
}

//guess who found out she needed to do this a lot after making the window system and working on other drivers
//i swear to god bruh
void Window::SetText(const stdpsram::String& newText)
{
    if (text_mtx) xSemaphoreTake(text_mtx, portMAX_DELAY);
    content = newText;
    isTokenized   = false;
    content_dirty = true;
    dirty         = true;
    if (text_mtx) xSemaphoreGive(text_mtx);
}

void Window::SetText(const char* newText)
{
    if (text_mtx) xSemaphoreTake(text_mtx, portMAX_DELAY);
    if (!newText) {
        content.clear();
        cachedChunks.clear();
    } else {
        content = stdpsram::String(newText);
    }
    isTokenized   = false;
    content_dirty = true;
    dirty         = true;
    if (text_mtx) xSemaphoreGive(text_mtx);
}

void Window::ClearText()
{
    if (text_mtx) xSemaphoreTake(text_mtx, portMAX_DELAY);
    cachedChunks.clear();
    content.clear();
    last_content.clear();
    isTokenized   = false;
    content_dirty = true;
    dirty         = true;
    if (text_mtx) xSemaphoreGive(text_mtx);
}

// These four took no lock while the compositor read `content`; they hold
// text_mtx now, like the other setters.
void Window::SetText(std::string_view text) {
    if (text_mtx) xSemaphoreTake(text_mtx, portMAX_DELAY);
    content = stdpsram::String(text.data(), text.size());
    isTokenized = false;
    content_dirty = true;
    dirty = true;
    if (text_mtx) xSemaphoreGive(text_mtx);
}

void Window::SetText(const std::string& newText) {
    if (text_mtx) xSemaphoreTake(text_mtx, portMAX_DELAY);
    content = stdpsram::String(newText.begin(), newText.end());
    isTokenized = false;
    content_dirty = true;
    dirty = true;
    if (text_mtx) xSemaphoreGive(text_mtx);
}



void Window::AppendText(const stdpsram::String& moreText) {
    if (text_mtx) xSemaphoreTake(text_mtx, portMAX_DELAY);
    content.append(moreText);
    isTokenized = false;
    content_dirty = true;
    dirty = true;
    if (text_mtx) xSemaphoreGive(text_mtx);
}

void Window::AppendText(const std::string& moreText) {
    if (text_mtx) xSemaphoreTake(text_mtx, portMAX_DELAY);
    content.append(stdpsram::String(moreText.begin(), moreText.end()));
    isTokenized = false;
    content_dirty = true;
    dirty = true;
    if (text_mtx) xSemaphoreGive(text_mtx);
}
/*
void Window::ClearText() {
    // Destroy chunks first while allocator is still healthy, then strings
    cachedChunks.clear();
    cachedChunks.shrink_to_fit();   // release PSRAM capacity held by the vector
    content.clear();
    last_content.clear();
    isTokenized = false;
    content_dirty = true;
    dirty = true;
}*/

//remember, dumbass,
/*
SetText()
    ↓
content changes
    ↓
isTokenized = false
    ↓
WinDraw()
    ↓
tokenize(content)   (only once)
    ↓
cachedChunks
    ↓
render cached chunks every frame
*/


// WindowManager constructor - initialize members
WindowManager::WindowManager() 
    : m_toolbarConfig(g_defaultToolbarConfig)
    , tb_dirty(true)
    , last_toolbar_update(0)
{
    // Static storage: the lock exists as soon as the singleton does, before
    // any task can reach it.
    lock_ = xSemaphoreCreateRecursiveMutexStatic(&lock_buf_);
    // The coverage maps; UpdateAll retries if this fails now.
    if (compositor_.init() != ESP_OK) {
        ESP_LOGE(TAG, "compositor maps not allocated yet; retried each frame");
    }
}

void WindowManager::lock() const {
    xSemaphoreTakeRecursive(lock_, portMAX_DELAY);
}

void WindowManager::unlock() const {
    xSemaphoreGiveRecursive(lock_);
}

WindowManager::~WindowManager() {

}

// Add after your existing WindowManager functions in MWenv.cpp

bool WindowManager::registerWindow(std::shared_ptr<Window> window) {
    Lock guard(*this);
    if (!window) {
        ESP_LOGE(TAG, "registerWindow: window is null!");
        return false;
    }
    
    if (is_registered(window)) {
        ESP_LOGW(TAG, "registerWindow: window '%s' is already registered", window->Currentcfg.name);
        return false;
    }

    // Layer 0 is the background surface. No window may sit at or below it.
    // OS_LAYER is not checked here: Window::set_layer() refuses it, and the
    // OS windows (toolbar, keyboard) take it through claim_os_layer().
    if (window->Initialcfg.Layer <= BACKGROUND_LAYER) {
        ESP_LOGW(TAG, "registerWindow: '%s' asked for reserved layer %d, using %d",
                 window->Currentcfg.name, (int)window->Initialcfg.Layer, (int)APP_LAYER_MIN);
        window->Initialcfg.Layer = APP_LAYER_MIN;
    }

    // Bounds check - adjust window position if it overlaps toolbar
    if (m_toolbarConfig.showToolbar) {
        uint16_t offset = GetToolbarOffset();
        
        switch(m_toolbarConfig.tb_rot) {
            case 0: // Top
                if (window->wi_sizing.Ypos < offset) {
                    ESP_LOGW(TAG, "Window overlapped top toolbar, moving from Y=%d to %d", 
                             window->wi_sizing.Ypos, offset);
                    window->wi_sizing.Ypos = offset;
                    window->dirty = true;
                }
                // Also clamp height
                if (window->wi_sizing.Ypos + window->wi_sizing.Height > v_env.clamped_screen_dim_h) {
                    window->wi_sizing.Height = v_env.clamped_screen_dim_h - window->wi_sizing.Ypos;
                }
                break;
                
            case 1: // Left
                if (window->wi_sizing.Xpos < offset) {
                    ESP_LOGW(TAG, "Window overlapped left toolbar, moving from X=%d to %d", 
                             window->wi_sizing.Xpos, offset);
                    window->wi_sizing.Xpos = offset;
                    window->dirty = true;
                }
                break;
                
            case 2: // Bottom
                if (window->wi_sizing.Ypos + window->wi_sizing.Height > v_env.clamped_screen_dim_h - offset) {
                    int new_y = v_env.clamped_screen_dim_h - offset - window->wi_sizing.Height;
                    if (new_y < 0) new_y = 0;
                    ESP_LOGW(TAG, "Window overlapped bottom toolbar, moving from Y=%d to %d", 
                             window->wi_sizing.Ypos, new_y);
                    window->wi_sizing.Ypos = new_y;
                    window->dirty = true;
                }
                break;
                
            case 3: // Right
                if (window->wi_sizing.Xpos + window->wi_sizing.Width > v_env.clamped_screen_dim_w - offset) {
                    int new_x = v_env.clamped_screen_dim_w - offset - window->wi_sizing.Width;
                    if (new_x < 0) new_x = 0;
                    ESP_LOGW(TAG, "Window overlapped right toolbar, moving from X=%d to %d", 
                             window->wi_sizing.Xpos, new_x);
                    window->wi_sizing.Xpos = new_x;
                    window->dirty = true;
                }
                break;

            default:
                ESP_LOGE(TAG, "registerWindow: invalid toolbar rotation %d, '%s' not moved",
                         (int)m_toolbarConfig.tb_rot, window->Currentcfg.name);
                break;
        }
    }
    
    windows.push_back(window);
    // A window that arrives while another one is fullscreen waits like the others.
    if (fs_state.fullscreen_win && window != fs_state.fullscreen_win && window->is_shown()) {
        window->set_visibility(WIN_VIS_SUSPENDED_BY_FULLSCREEN);
    }
    rebuild_vis_cache();
   // ESP_LOGI(TAG, "Window registered at pos(%d,%d) size(%dx%d), total: %d", window->wi_sizing.Xpos, window->wi_sizing.Ypos, window->wi_sizing.Width, window->wi_sizing.Height,(int)windows.size());
    return true;
}

bool WindowManager::unregisterWindow(std::shared_ptr<Window> window) {
    Lock guard(*this);
    if (!window) {
        ESP_LOGE(TAG, "unregisterWindow: window is null!");
        return false;
    }
    
    // Find the window in the vector
    auto it = std::find(windows.begin(), windows.end(), window);
    if (it == windows.end()) {
        ESP_LOGW(TAG, "unregisterWindow: window '%s' not found in registry", 
                 window->Currentcfg.name);
        return false;
    }

    // The fullscreen window is going away: end fullscreen first, so the
    // windows it suspended come back. restore re-sorts `windows`, so the
    // iterator is searched again below.
    if (fs_state.fullscreen_win == window) {
        ESP_LOGW(TAG, "unregisterWindow: '%s' is the fullscreen window, ending fullscreen",
                 window->Currentcfg.name);
        restore_from_fullscreen(window);   // also repaints the whole screen
    }
    // Read before the erase: a window that was on screen leaves its rect exposed.
    const bool was_drawn = is_drawable(window);
    const WenvRect old_rect = window->screen_rect();
    
    // Remove from vector. This is the only place a live window leaves the list.
    windows.erase(std::find(windows.begin(), windows.end(), window));
    rebuild_vis_cache();
    
    ESP_LOGI(TAG, "Window '%s' unregistered, remaining windows: %d", 
             window->Currentcfg.name, (int)windows.size());
    
    // Background over the rect it covered, then the windows under it redraw.
    if (was_drawn) invalidate_background_rect(old_rect.x, old_rect.y, old_rect.w, old_rect.h);
    
    return true;
}

bool WindowManager::PruneDeadWindows() {
    Lock guard(*this);
    size_t before = windows.size();
    // Null entries only. Hidden and suspended windows stay registered.
    windows.erase(std::remove_if(windows.begin(), windows.end(),
        [](const auto& w) {
            return !w;
        }), windows.end());
    
    size_t after = windows.size();
    if (before != after) {
        ESP_LOGI(TAG, "Pruned %d dead windows", (int)(before - after));
    }
    return before != after;
}

void WindowManager::ClampWinToArea(s_bounds_16u bounds, std::shared_ptr<Window> target) {
    Lock guard(*this);
    if (!target) return;
    const WenvRect old_rect = target->screen_rect();

    // Simple clamping
    if (target->wi_sizing.Xpos < bounds.x) target->wi_sizing.Xpos = bounds.x;
    if (target->wi_sizing.Ypos < bounds.y) target->wi_sizing.Ypos = bounds.y;
    if (target->wi_sizing.Xpos + target->wi_sizing.Width > bounds.x + bounds.w) {
        target->wi_sizing.Width = (bounds.x + bounds.w) - target->wi_sizing.Xpos;
    }
    if (target->wi_sizing.Ypos + target->wi_sizing.Height > bounds.y + bounds.h) {
        target->wi_sizing.Height = (bounds.y + bounds.h) - target->wi_sizing.Ypos;
    }

    target->dirty = true;
    if (is_drawable(target)) {
        target->calculateLogicalDimensions();
        invalidate_vis_cache();
        invalidate_exposed(old_rect, target->screen_rect());
    }
}


void WindowManager::ClampToArea(s_bounds_16u bounds, std::shared_ptr<Window> window, bool is_universal) {
    Lock guard(*this);
    if (is_universal) {
        for (auto& win : windows) {
            if (!win) continue;
            ClampWinToArea(bounds, win);
        }
    }else{
        //just this one
        ClampWinToArea(bounds, window); 
//you were in the middle of fixing the clamp to area bug to avoid oscilation and repositioning of the window

    }
}



// Add these helper functions at the top (after includes)
static void draw_toolbar_background(int x, int y, int width, int height, uint16_t color) {
    fb_rect(true, 1, x, y, width, height, color, color);
}

static void draw_toolbar_text(int x, int y, const char* text, uint16_t text_color) {
    if (!text || !text[0]) return;
    fb_text_style_t st = fb_text_style(ui_font(UI_FONT_8), text_color);
    st.draw_bg = true;
    st.bg_color = 0x0000;
    fb_draw_text(x, y, text, &st);
}

// NEW: Implementation in WindowManager class
uint16_t WindowManager::GetAvailableWidth() {
    Lock guard(*this);
    if (!m_toolbarConfig.showToolbar) return v_env.clamped_screen_dim_w;
    
    // For left/right toolbars, subtract width
    if (m_toolbarConfig.tb_rot == 1 || m_toolbarConfig.tb_rot == 3) {
        return v_env.clamped_screen_dim_w - 32;  // toolbar takes 32px on sides
    }
    return v_env.clamped_screen_dim_w;
}

uint16_t WindowManager::GetAvailableHeight() {
    Lock guard(*this);
    if (!m_toolbarConfig.showToolbar) return v_env.clamped_screen_dim_h;
    
    // For top/bottom toolbars, subtract height
    if (m_toolbarConfig.tb_rot == 0 || m_toolbarConfig.tb_rot == 2) {
        return v_env.clamped_screen_dim_h - 24;  // toolbar takes 24px on top/bottom
    }
    return v_env.clamped_screen_dim_h;
}

uint16_t WindowManager::GetToolbarOffset() {
    Lock guard(*this);
    if (!m_toolbarConfig.showToolbar) return 0;
    
    switch(m_toolbarConfig.tb_rot) {
        case 0: return 24;  // top: windows start 24px down
        case 1: return 32;  // left: windows start 32px right
        case 2: return 0;   // bottom: windows start at top
        case 3: return 0;   // right: windows start at left
        default: return 0;
    }
}


void WindowManager::SetToolbarActive(bool on) {
    Lock guard(*this);
    m_toolbarConfig.showToolbar = on;
    if (on && !toolbar_win_) {
        WindowCfg cfg{};
        cfg.win_width = v_env.screen_dim_w;
        cfg.win_height = 28;
        toolbar_win_ = std::make_shared<Toolbar>(cfg);
        toolbar_win_->claim_os_layer();
        registerWindow(toolbar_win_);
        static s_bmp_t ico_wifi{16,16,(uint16_t*)epd_bmp_wifi_full};
        static s_bmp_t ico_bat{16,16,(uint16_t*)epd_bmp_bat_full};
        addToolbarIco(ico_wifi);
        addToolbarIco(ico_bat);
    }
    // Hidden, not unregistered: the toolbar window stays in `windows`.
    // Hiding it exposes its rect, so the background is repainted there.
    if (!on && toolbar_win_ && toolbar_win_->is_shown()) {
        const WenvRect r = toolbar_win_->screen_rect();
        invalidate_background_rect(r.x, r.y, r.w, r.h);
    }
    if (toolbar_win_) toolbar_win_->set_visibility(on ? WIN_VIS_SHOWN : WIN_VIS_HIDDEN);
    tb_dirty = true;
    windows_repositioned = false;  // Need to reposition windows again
    for (auto& win : windows) {
        if (win) win->dirty = true;
    }
}

void WindowManager::setToolbarRot(uint8_t new_rot) {
    Lock guard(*this);
    if (new_rot > 3) new_rot = 0;
    m_toolbarConfig.tb_rot = new_rot;
    tb_dirty = true;
    windows_repositioned = false;  // Need to reposition windows again
}

void WindowManager::addToolbarIco(s_bmp_t& icon) {
    Lock guard(*this);
    // Find first empty slot
    for (int i = 0; i < 16; i++) {
        if (!m_toolbarConfig.ref_iconptrs[i]) {
            m_toolbarConfig.ref_iconptrs[i] = &icon;
            m_toolbarConfig.icons_shown = (toolbar_items_t)(m_toolbarConfig.icons_shown | (1 << i));
            tb_dirty = true;
            break;
        }
    }
}

void WindowManager::SetToolbarText(const char* text) {
    Lock guard(*this);
    if (text) {
        toolbar_text = text;
    } else {
        toolbar_text.clear();
    }
    tb_dirty = true;
}



void WindowManager::DrawToolBar() {
    /* TODO: unfuck this — toolbar stays on plain text, not a text block. */
    Lock guard(*this);
    if (!m_toolbarConfig.showToolbar || !toolbar_win_) return;
    toolbar_win_->dirty = true;
    return;
    if (!m_toolbarConfig.showToolbar) return;
    
    static uint16_t last_color = 0xFFFF;
    static bool last_visibility = false;
    static uint8_t last_rotation = 0xFF;
    
    // Only redraw if something changed
    if (!tb_dirty && 
        last_color == m_toolbarConfig.color && 
        last_visibility == m_toolbarConfig.showToolbar &&
        last_rotation == m_toolbarConfig.tb_rot) {
        return;  // Skip redraw if nothing changed
    }
    
    last_color = m_toolbarConfig.color;
    last_visibility = m_toolbarConfig.showToolbar;
    last_rotation = m_toolbarConfig.tb_rot;
    
    int bar_width = v_env.clamped_screen_dim_w;
    int bar_height = v_env.clamped_screen_dim_h;
    int bar_x = 0;
    int bar_y = 0;
    int bar_thickness = 28;
    
    switch(m_toolbarConfig.tb_rot) {
        case 0:  // top
            bar_x = 0;
            bar_y = 0;
            bar_width = v_env.clamped_screen_dim_w;
            bar_height = bar_thickness;
            break;
        case 1:  // left
            bar_x = 0;
            bar_y = 0;
            bar_width = bar_thickness;
            bar_height = v_env.clamped_screen_dim_h;
            break;
        case 2:  // bottom
            bar_x = 0;
            bar_y = v_env.clamped_screen_dim_h - bar_thickness;
            bar_width = v_env.clamped_screen_dim_w;
            bar_height = bar_thickness;
            break;
        case 3:  // right
            bar_x = v_env.clamped_screen_dim_w - bar_thickness;
            bar_y = 0;
            bar_width = bar_thickness;
            bar_height = v_env.clamped_screen_dim_h;
            break;
        default:
            return;
    }
    
    // Bounds check
    if (bar_x < 0) bar_x = 0;
    if (bar_y < 0) bar_y = 0;
    if (bar_x + bar_width > v_env.clamped_screen_dim_w) 
        bar_width = v_env.clamped_screen_dim_w - bar_x;
    if (bar_y + bar_height > v_env.clamped_screen_dim_h) 
        bar_height = v_env.clamped_screen_dim_h - bar_y;
    
   
    fb_rect(1,2,bar_x, bar_y, bar_width, bar_height, m_toolbarConfig.color,0xFFFF);
    
    // Draw time/date text (top/bottom only)
    if ((m_toolbarConfig.tb_rot == 0 || m_toolbarConfig.tb_rot == 2) && !toolbar_text.empty()) {
        int text_x = bar_x + (bar_width / 2) - (strlen(toolbar_text.c_str()) * 3);
        int text_y = bar_y + 6;
        
        // ✅ OPTIMIZATION 2: Clip text if too long
        if (text_x < bar_x) text_x = bar_x + 2;
        if (text_x + strlen(toolbar_text.c_str()) * 6 > bar_x + bar_width) {
            // Text too long, truncate or skip
            static char truncated[32];
            strncpy(truncated, toolbar_text.c_str(), sizeof(truncated) - 4);
            strcat(truncated, "...");
            fb_text_style_t st = fb_text_style(ui_font(UI_FONT_8), 0xFFFF);
            st.draw_bg = true;
            fb_draw_text(text_x, text_y, truncated, &st);
        } else {
            fb_text_style_t st = fb_text_style(ui_font(UI_FONT_8), 0xFFFF);
            st.draw_bg = true;
            fb_draw_text(text_x, text_y, toolbar_text.c_str(), &st);
        }
    }
    
    // Draw icons
    int icon_x = bar_x + 4;
    int icon_y = bar_y + 4;
    
    for (int i = 0; i < 16; i++) {
        if (m_toolbarConfig.ref_iconptrs[i] && (m_toolbarConfig.icons_shown & (1 << i))) {
            if (m_toolbarConfig.tb_rot == 0 || m_toolbarConfig.tb_rot == 2) {
                if (icon_x + 16 <= bar_x + bar_width - 4) {
                    fb_draw_bitmap(icon_x, icon_y, 16, 16, m_toolbarConfig.ref_iconptrs[i]->data);
                    icon_x += 20;
                }
            } else {
                if (icon_y + 16 <= bar_y + bar_height - 4) {
                    fb_draw_bitmap(icon_x, icon_y, 16, 16, m_toolbarConfig.ref_iconptrs[i]->data);
                    icon_y += 20;
                }
            }
        }
    }
    
    tb_dirty = false;
}



void WindowManager::RepositionAllWindows() {
    Lock guard(*this);
    if (!m_toolbarConfig.showToolbar) return;
    if (fs_state.fullscreen_win) return;
    if (windows_repositioned) return;  // Only reposition once
    
    uint16_t offset = GetToolbarOffset();
    bool moved = false;
    
    for (auto& win : windows) {
        if (!win) continue;
        
        int physX, physY, physW, physH;
        win->get_physical_bounds(physX, physY, physW, physH);
        const uint16_t old_xpos = win->wi_sizing.Xpos;
        const uint16_t old_ypos = win->wi_sizing.Ypos;
        
        switch (m_toolbarConfig.tb_rot) {
            case 0: { // top toolbar
                if (physY < offset) {
                    int delta = offset - physY;
                    // Check if moving would exceed the bottom of screen
                    int newY = win->wi_sizing.Ypos + delta;
                    int maxY = v_env.clamped_screen_dim_h - physH;
                    if (newY > maxY) {
                        newY = maxY;
                    }
                    win->wi_sizing.Ypos = newY;
                    win->dirty = true;
                    moved = true;  // ← SET moved TO TRUE!
                    ESP_LOGI(TAG, "Window '%s' moved down by %d (physical Y %d → %d)", 
                             win->Currentcfg.name, delta, physY, physY + delta);
                }
                break;
            }
                
            case 1: { // left toolbar
                if (physX < offset) {
                    int delta = offset - physX;
                    // Check if moving would exceed the right edge of screen
                    int newX = win->wi_sizing.Xpos + delta;
                    int maxX = v_env.clamped_screen_dim_w - physW;
                    if (newX > maxX) {
                        newX = maxX;
                    }
                    win->wi_sizing.Xpos = newX;
                    win->dirty = true;
                    moved = true;  // ← SET moved TO TRUE!
                    ESP_LOGI(TAG, "Window '%s' moved right by %d (physical X %d → %d)", 
                             win->Currentcfg.name, delta, physX, physX + delta);
                }
                break;
            }
                
            case 2: { // bottom toolbar
                int max_phys_y = v_env.clamped_screen_dim_h - offset - physH;
                if (physY > max_phys_y) {
                    int delta = physY - max_phys_y;
                    // Check if moving would exceed the top of screen
                    int newY = win->wi_sizing.Ypos - delta;
                    if (newY < 0) {
                        newY = 0;
                    }
                    win->wi_sizing.Ypos = newY;
                    win->dirty = true;
                    moved = true;  // ← SET moved TO TRUE!
                    ESP_LOGI(TAG, "Window '%s' moved up by %d", 
                             win->Currentcfg.name, delta);
                }
                break;
            }
                
            case 3: { // right toolbar
                int max_phys_x = v_env.clamped_screen_dim_w - offset - physW;
                if (physX > max_phys_x) {
                    int delta = physX - max_phys_x;
                    // Check if moving would exceed the left edge of screen
                    int newX = win->wi_sizing.Xpos - delta;
                    if (newX < 0) {
                        newX = 0;
                    }
                    win->wi_sizing.Xpos = newX;
                    win->dirty = true;
                    moved = true;  // ← SET moved TO TRUE!
                    ESP_LOGI(TAG, "Window '%s' moved left by %d", 
                             win->Currentcfg.name, delta);
                }
                break;
            }
            default:
                ESP_LOGE(TAG, "RepositionAllWindows: invalid toolbar rotation %d", (int)m_toolbarConfig.tb_rot);
                break;
        }
        // Positions above are written directly, not through set_position(),
        // so the exposed background is reported here.
        if (win->wi_sizing.Xpos != old_xpos || win->wi_sizing.Ypos != old_ypos) {
            invalidate_vis_cache();
            if (is_drawable(win)) {
                invalidate_exposed(WenvRect{(int16_t)physX, (int16_t)physY, (int16_t)physW, (int16_t)physH},
                                   win->screen_rect());
            }
        }
    }
    
    // Moved this OUTSIDE the loop
    if (moved) {
        windows_repositioned = true;
        tb_dirty = true;
        ESP_LOGI(TAG, "Toolbar repositioning completed");
        // fb_clear(0x0000); //change to background color fixit
        // (done: each moved window reports its exposed rect in the loop above)
    }
}




// In cpp
void WindowManager::SortWindowsByZOrder() {
    Lock guard(*this);
    std::stable_sort(windows.begin(), windows.end(),
        [](const std::shared_ptr<Window>& a, const std::shared_ptr<Window>& b) {
            if (!a || !b) return a != nullptr;  // nulls go to end
            return a->wi_sizing.Zorder < b->wi_sizing.Zorder;  // higher Z draws later = on top
        });
    rebuild_vis_cache();
}


// ====================== FULLSCREEN MANAGEMENT ======================

/* Fullscreen is a draw filter, not a purge. State machine, one state in
   fs_state.fullscreen_win:
     NORMAL     (fullscreen_win == nullptr)  every SHOWN window draws.
     FULLSCREEN (fullscreen_win != nullptr)  only that window draws and is
                hit-tested. The others are SUSPENDED_BY_FULLSCREEN and stay in
                `windows`.
   NORMAL -> FULLSCREEN in make_window_fullscreen(), because an app asked for
   the whole screen. FULLSCREEN -> NORMAL in restore_from_fullscreen(), because
   the app is done, or because its window was unregistered. Nothing in
   FULLSCREEN removes a window from `windows`. */

bool WindowManager::is_registered(const std::shared_ptr<Window>& w) const {
    return w && std::find(windows.begin(), windows.end(), w) != windows.end();
}

bool WindowManager::is_drawable(const std::shared_ptr<Window>& w) const {
    if (!w || !w->is_shown()) return false;
    return !fs_state.fullscreen_win || w == fs_state.fullscreen_win;
}

void WindowManager::make_window_fullscreen(std::shared_ptr<Window> win){
    Lock guard(*this);
    if (!win) return;

    if (!is_registered(win)) {
        ESP_LOGE(TAG, "make_window_fullscreen: '%s' is not registered", win->Currentcfg.name);
        return;
    }
    if (fs_state.fullscreen_win == win) {
        ESP_LOGW(TAG, "make_window_fullscreen: '%s' is already fullscreen", win->Currentcfg.name);
        return;
    }
    if (fs_state.fullscreen_win) {
        ESP_LOGW(TAG, "make_window_fullscreen: '%s' replaces fullscreen window '%s'",
                 win->Currentcfg.name, fs_state.fullscreen_win->Currentcfg.name);
        restore_from_fullscreen(fs_state.fullscreen_win);
    }

    ESP_LOGI(TAG, "=== FULLSCREEN LOCK ENGAGED for '%s' ===", win->Currentcfg.name);

    // Cache state
    fs_state.was_toolbar_active = m_toolbarConfig.showToolbar;
    fs_state.old_clamped_w = v_env.clamped_screen_dim_w;
    fs_state.old_clamped_h = v_env.clamped_screen_dim_h;
    fs_state.saved.layer = win->Initialcfg.Layer;
    fs_state.saved.x = win->wi_sizing.Xpos;
    fs_state.saved.y = win->wi_sizing.Ypos;
    fs_state.saved.w = win->wi_sizing.Width;
    fs_state.saved.h = win->wi_sizing.Height;
    fs_state.saved.initial_borderless = win->Initialcfg.borderless;
    fs_state.saved.current_borderless = win->Currentcfg.borderless;
    fs_state.fullscreen_win = win;

    // Hide the toolbar. It stays registered; restore_from_fullscreen() shows it again.
    SetToolbarActive(false);

    v_env.clamped_screen_dim_w = v_env.screen_dim_w;
    v_env.clamped_screen_dim_h = v_env.screen_dim_h;

    // Force this window to full control
    if (!win->is_shown()) win->set_visibility(WIN_VIS_SHOWN);
    win->set_layer(FULLSCREEN_LAYER);
    win->set_position(0, 0, false);
    // Width/Height are logical: at 90/270 the logical width runs down the
    // screen, so they swap. (It set screen_w x screen_h at every rotation, so
    // a rotated fullscreen window was 280 wide and 240 tall: cut off on the
    // right and short at the bottom.)
    if (win->wi_sizing.rotation & 1) {
        win->set_size(v_env.screen_dim_h, v_env.screen_dim_w);
    } else {
        win->set_size(v_env.screen_dim_w, v_env.screen_dim_h);
    }
    win->Initialcfg.borderless = true;
    win->Currentcfg.borderless = true;
    win->dirty = true;

    // Suspend every other window that is showing. Windows the owner hid
    // stay HIDDEN, so restore does not show them.
    for (auto& w : windows) {
        if (w && w != win && w->is_shown()) {
            w->set_visibility(WIN_VIS_SUSPENDED_BY_FULLSCREEN);
        }
    }

    // No direct draw call here and no delay for the compositor. UpdateAll() is
    // the only code that writes the framebuffer. It sees the filter on its next
    // frame and draws this window, which is dirty and covers the screen.
    rebuild_vis_cache();
    request_full_redraw();
    g_display_dirty = true;

    ESP_LOGI(TAG, "Fullscreen lock active. Other windows suspended, still registered.");
}

esp_err_t WindowManager::restore_from_fullscreen(std::shared_ptr<Window> win)
{
    Lock guard(*this);
    if (!win) {
        ESP_LOGE(TAG, "restore_from_fullscreen: window is null");
        return ESP_ERR_INVALID_ARG;
    }
    if (fs_state.fullscreen_win != win) {
        // Not the fullscreen window (or no fullscreen): nothing to undo.
        ESP_LOGD(TAG, "restore_from_fullscreen: '%s' is not the fullscreen window",
                 win->Currentcfg.name);
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Restoring from fullscreen");

    v_env.clamped_screen_dim_w = fs_state.old_clamped_w;
    v_env.clamped_screen_dim_h = fs_state.old_clamped_h;

    // The fullscreen window may stay registered (an app can go fullscreen and
    // back). Give it the layer, position, size and border it had before.
    std::shared_ptr<Window> fs_win = fs_state.fullscreen_win;
    fs_win->Initialcfg.Layer = fs_state.saved.layer;   // direct: set_layer() refuses OS_LAYER
    fs_win->set_position(fs_state.saved.x, fs_state.saved.y, false);
    fs_win->set_size(fs_state.saved.w, fs_state.saved.h);
    fs_win->Initialcfg.borderless = fs_state.saved.initial_borderless;
    fs_win->Currentcfg.borderless = fs_state.saved.current_borderless;
    fs_win->dirty = true;

    // Resume only what fullscreen suspended. HIDDEN windows stay hidden.
    for (auto& w : windows) {
        if (w && w->get_visibility() == WIN_VIS_SUSPENDED_BY_FULLSCREEN) {
            w->set_visibility(WIN_VIS_SHOWN);
        }
    }

    // Clear the filter before anything that checks it (RepositionAllWindows
    // returns early while it is set).
    fs_state.fullscreen_win.reset();

    // Toolbar back to its state before fullscreen. Marks all windows dirty and
    // asks for a new reposition pass.
    SetToolbarActive(fs_state.was_toolbar_active);

    windows_repositioned = false;   // re-enable normal behavior
    ResetRepositioning();
    RepositionAllWindows();

    SortWindowsByLayer();           // layers changed; also rebuilds vis_cache
    request_full_redraw();          // background first, then every window
    g_display_dirty = true;
    return ESP_OK;
}

void WindowManager::ResetTheRepositioning() {
    Lock guard(*this);
    windows_repositioned = false;
    ResetRepositioning();  // your existing one
}

void WindowManager::UpdateToolbar() {
    Lock guard(*this);
    if (!m_toolbarConfig.showToolbar) return;
    
    uint64_t now = esp_timer_get_time();
    uint64_t update_interval_us = 500000 / m_toolbarConfig.tb_update_hz;
    
    if (now - last_toolbar_update >= update_interval_us || tb_dirty) {
        DrawToolBar();
        last_toolbar_update = now;
    }
}



void WindowManager::rebuild_vis_cache()
{
    Lock guard(*this);
    vis_cache.clear();
    /* The background surface is never added here, so window_at() returns
       nullptr over it. */
    /* windows is sorted low-to-high, so the back is the top. */
    for (auto it = windows.rbegin(); it != windows.rend(); ++it) {
        auto& w = *it;
        if (!is_drawable(w)) continue;   // hidden, suspended and filtered-out windows are not hit-testable
        int x = 0, y = 0, ww = 0, wh = 0;
        w->get_physical_bounds(x, y, ww, wh);
        if (ww <= 0 || wh <= 0) continue;
        VisRect r;
        r.x1 = x; r.y1 = y; r.x2 = x + ww; r.y2 = y + wh;
        r.win = w;
        vis_cache.push_back(r);
    }
}

void WindowManager::invalidate_vis_cache()
{
    Lock guard(*this);
    vis_cache.clear();
}

std::shared_ptr<Window> WindowManager::window_at(int sx, int sy)
{
    Lock guard(*this);
    if (vis_cache.empty()) rebuild_vis_cache();
    for (auto& r : vis_cache) {
        if (sx >= r.x1 && sx < r.x2 && sy >= r.y1 && sy < r.y2)
            return r.win;
    }
    return nullptr;   /* background */
}

void WindowManager::SortWindowsByLayer() {
    Lock guard(*this);
    // Stable: windows on the same layer keep their list order, which is the
    // order raise_to_front() and registerWindow() set. std::sort could swap
    // them between frames without any damage, so the screen and the hit
    // test would disagree about which one is on top.
    std::stable_sort(windows.begin(), windows.end(),
        [](const std::shared_ptr<Window>& a, const std::shared_ptr<Window>& b) {
            if (!a) return false;
            if (!b) return true;
            return a->Initialcfg.Layer < b->Initialcfg.Layer;
        });
    rebuild_vis_cache();
}

// ====================== BACKGROUND SURFACE ======================
/* Hand-off: set_background()/set_theme() run on any task and only write
   bg_req_ under its spinlock. apply_pending_background() runs on the
   compositor task at the start of UpdateAll() and is the only code that
   touches bg_ (the renderer). Damage goes through bg_damage_. */

esp_err_t WindowManager::set_background(const BackgroundCfg& cfg) {
    const esp_err_t err = WenvBackground::validate(cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set_background: config rejected");
        return err;
    }
    taskENTER_CRITICAL(&bg_req_.mux);
    bg_req_.cfg = cfg;
    bg_req_.cfg_pending = true;
    taskEXIT_CRITICAL(&bg_req_.mux);
    return ESP_OK;
}

BackgroundCfg WindowManager::get_background() const {
    taskENTER_CRITICAL(&bg_req_.mux);
    const BackgroundCfg c = bg_req_.cfg;
    taskEXIT_CRITICAL(&bg_req_.mux);
    return c;
}

esp_err_t WindowManager::set_theme(const ui_style_t& theme) {
    taskENTER_CRITICAL(&bg_req_.mux);
    bg_req_.theme = theme;
    bg_req_.theme_pending = true;
    taskEXIT_CRITICAL(&bg_req_.mux);
    return ESP_OK;
}

ui_style_t WindowManager::get_theme() const {
    taskENTER_CRITICAL(&bg_req_.mux);
    const ui_style_t t = bg_req_.theme;
    taskEXIT_CRITICAL(&bg_req_.mux);
    return t;
}

void WindowManager::apply_pending_background() {
    // Copy out under the lock, do the slow work (tile bake, field grid,
    // expf at the zone corners) outside it.
    taskENTER_CRITICAL(&bg_req_.mux);
    const bool cfg_pending   = bg_req_.cfg_pending;
    const bool theme_pending = bg_req_.theme_pending;
    bg_req_.cfg_pending   = false;
    bg_req_.theme_pending = false;
    taskEXIT_CRITICAL(&bg_req_.mux);
    if (!cfg_pending && !theme_pending) return;

    // BackgroundCfg is about 700 bytes; keep it off the compositor stack.
    static BackgroundCfg cfg;
    taskENTER_CRITICAL(&bg_req_.mux);
    cfg = bg_req_.cfg;
    const ui_style_t theme = bg_req_.theme;
    taskEXIT_CRITICAL(&bg_req_.mux);

    // A new config already resolves the theme, so it wins over a theme-only change.
    const esp_err_t err = cfg_pending ? bg_.apply(cfg, theme) : bg_.set_theme(theme);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "background %s: %s; drawing what could be set up",
                 cfg_pending ? "apply" : "theme", esp_err_to_name(err));
    }
    request_full_redraw();
}

namespace {
struct BgPaintCtx {
    WenvBackground*  bg;
    const BgPalette* pal;
};
}  // namespace

static esp_err_t paint_bg_rect_cb(int x0, int y0, int x1, int y1, void* ctx) {
    const BgPaintCtx* c = static_cast<const BgPaintCtx*>(ctx);
    return c->bg->draw_rect(WenvRect{(int16_t)x0, (int16_t)y0,
                                     (int16_t)(x1 - x0 + 1), (int16_t)(y1 - y0 + 1)},
                            c->pal);
}

/* The background renderer takes rects and writes inside them only, so a
   clip mask becomes one draw_rect per run (rows with the same runs merged). */
static esp_err_t paint_bg_in_clip(WenvBackground& bg, const WenvRect& r, const BgPalette* pal) {
    if (wenv_rect_empty(r)) return ESP_OK;
    BgPaintCtx ctx{&bg, pal};
    return fb_clip_for_each_rect(r.x, r.y, r.x + r.w - 1, r.y + r.h - 1, paint_bg_rect_cb, &ctx);
}

esp_err_t WindowManager::paint_background_clip() {
    return paint_bg_in_clip(bg_, wenv_rect_screen(), nullptr);
}

esp_err_t WindowManager::draw_background_rect(int16_t x, int16_t y, int16_t w, int16_t h,
                                              const BgPalette* palette_override) {
    if (!framebuffer) return ESP_ERR_INVALID_STATE;
    // Inside a window's paint the framebuffer clip is that window's visible
    // pixels; the background goes only there, like every other draw.
    return paint_bg_in_clip(bg_, WenvRect{x, y, w, h}, palette_override);
}

void WindowManager::invalidate_background_rect(int16_t x, int16_t y, int16_t w, int16_t h) {
    bg_damage_.add(WenvRect{x, y, w, h});
}

void WindowManager::invalidate_exposed(const WenvRect& old_rect, const WenvRect& new_rect) {
    WenvRect parts[4];
    const uint8_t n = wenv_rect_subtract(old_rect, new_rect, parts);
    for (uint8_t i = 0; i < n; ++i) bg_damage_.add(parts[i]);
}

void WindowManager::request_full_redraw() {
    Lock guard(*this);
    bg_damage_.add_full();
    for (auto& w : windows) {
        if (w) w->dirty = true;
    }
}

const char* win_visibility_name(WindowVisibility v) {
    switch (v) {
        case WIN_VIS_SHOWN:                   return "shown";
        case WIN_VIS_HIDDEN:                  return "hidden";
        case WIN_VIS_SUSPENDED_BY_FULLSCREEN: return "suspended_by_fullscreen";
        default:
            ESP_LOGE(TAG, "win_visibility_name: invalid state %d", (int)v);
            return "invalid";
    }
}

void WindowManager::DebugPrintWindowDOM() const {
    Lock guard(*this);
    ESP_LOGI(TAG, "[debug print]");
    ESP_LOGI(TAG, "<window manager>");
    ESP_LOGI(TAG, "<bar>");  // placeholder for toolbar if you want

    for (const auto& win : windows) {
        if (!win) continue;

        ESP_LOGI(TAG, ">window \"%s\" visibility=%s", win->Currentcfg.name,
                 win_visibility_name(win->get_visibility()));

        // Background info
        const char* tileType = "unknown";
        switch (win->Currentcfg.backgroundType) {
            case BgFillType::Solid:              tileType = "solid"; break;
            case BgFillType::GradientVertical:   tileType = "gradient_v"; break;
            case BgFillType::GradientHorizontal: tileType = "gradient_h"; break;
            case BgFillType::Checkerboard:       tileType = "checkerboard"; break;
            case BgFillType::Noise:              tileType = "noise"; break;
            case BgFillType::Diagonal_lines:     tileType = "diagonal"; break;
            case BgFillType::Transparent:        tileType = "transparent"; break;
            case BgFillType::waves:              tileType = "waves"; break;
            case BgFillType::triangles:          tileType = "triangles"; break;
            case BgFillType::dots:               tileType = "dots"; break;
            default: break;
        }
        ESP_LOGI(TAG, ".backgroundtile: \"%s\"", tileType);

        // Canvas(es) - currently one per window
        if (auto canvas = win->GetCanvas()) {
            ESP_LOGI(TAG, ">>canvas \"default_canvas\"");  // name it as you prefer
            // TODO: dump objects in canvas if you expose shape list
            ESP_LOGI(TAG, ">>>objects in canvas: %d shapes", 
                     canvas->GetShapeBuffer() ? canvas->GetShapeBuffer()->count : 0);
        }

        // Focused / highlighted state
        ESP_LOGI(TAG, "  focused=%d  highlighted=%d  animated_border=%d", 
                 (win->window_highlighted ? 1 : 0),
                 (win->window_highlighted ? 1 : 0),
                 (win->win_internal_optionsBitmask & WIN_OPT_ANIMATED_BORDER ? 1 : 0));
    }
}


void WindowManager::bind_compositor_task()
{
    compositor_task_.store(xTaskGetCurrentTaskHandle(), std::memory_order_release);
}

void WindowManager::request_frame(bool force)
{
    if (force) force_requested_.store(true, std::memory_order_release);
    frame_requested_.store(true, std::memory_order_release);
    g_display_dirty = true;
}

/* One frame, lock held. Bottom to top: background, then every drawable
   window. wenv_compose decides which pixels each one repaints:
   - damage = exposed background rects + the visible part of every window
     that has to redraw (dirty, highlighted, refresh override, forced);
   - each layer repaints damage inside its rect where no opaque window above
     it covers the cell, minus the pixels a halted window keeps;
   - opaque windows hide what is below them, transparent ones do not, halted
     ones hide it and are not painted.
   Cost: O(screen cells + cells of every window rect), no pairwise window test. */
bool WindowManager::compose_frame(bool force)
{
    if (!compositor_.ready() && compositor_.init() != ESP_OK) {
        // No maps, no occlusion: skip the frame rather than paint wrong.
        // Damage stays pending (end_frame is not called).
        ESP_LOGE(TAG, "compose_frame: no memory for the coverage maps, frame skipped");
        return false;
    }

    frame_layers_.clear();
    frame_windows_.clear();
    for (auto& win : windows) {
        if (!is_drawable(win)) continue;   // fullscreen filter + visibility: not drawn, not updated
        if (frame_layers_.size() >= WENV_COMPOSE_MAX_LAYERS) {
            ESP_LOGE(TAG, "compose_frame: more than %u drawable windows, the rest are not drawn",
                     (unsigned)WENV_COMPOSE_MAX_LAYERS);
            break;
        }
        frame_layers_.push_back(win->begin_frame(force));
        frame_windows_.push_back(win);
    }

    bg_damage_.begin_frame();   // snapshot; end_frame() drops it below
    WenvRect damage[WENV_BG_DAMAGE_MAX];
    const size_t n_damage = bg_damage_.full() ? 0 : bg_damage_.count();
    for (size_t i = 0; i < n_damage; ++i) damage[i] = bg_damage_.rect((uint8_t)i);

    esp_err_t err = compositor_.plan(frame_layers_.data(), frame_layers_.size(),
                                     damage, n_damage, bg_damage_.full());
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "compose_frame: plan: %s, frame skipped", esp_err_to_name(err));
        // The rect list is dropped by end_frame; full damage repaints
        // everything next frame, which is always correct.
        bg_damage_.end_frame(false);
        bg_damage_.add_full();
        return false;
    }

    bool painted = false;
    fb_clip_t clip;
    uint32_t pixels = 0;

    // Background.
    err = compositor_.layer_clip(WENV_COMPOSE_BACKGROUND, &clip, &pixels);
    if (err == ESP_OK && pixels) {
        fb_clip_set(&clip);
        err = paint_background_clip();
        if (err != ESP_OK) ESP_LOGW(TAG, "background paint: %s", esp_err_to_name(err));
        fb_clip_reset();
        painted = true;
    }

    // Windows, bottom to top.
    uint8_t since_yield = 0;
    for (size_t i = 0; i < frame_windows_.size(); ++i) {
        Window& win = *frame_windows_[i];
        err = compositor_.layer_clip((int)i, &clip, &pixels);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "layer_clip(%u): %s", (unsigned)i, esp_err_to_name(err));
            continue;
        }
        if (pixels) {
            esp_task_wdt_reset();
            fb_clip_set(&clip);
            win.paint();
            fb_clip_reset();
            esp_task_wdt_reset();
            painted = true;
            if (++since_yield >= frame_cfg_.yield_every_windows) {
                since_yield = 0;
                vTaskDelay(pdMS_TO_TICKS(1));
            }
        }
        // A redraw request is served even when nothing of the window is
        // visible: its pixels are all covered, so there is nothing to show.
        win.end_frame();
    }

    // Every damaged cell was handed to the layers that show it.
    bg_damage_.end_frame(true);
    frame_windows_.clear();   // drop the refs until the next frame
    return painted;
}

// Update UpdateAll to handle toolbar with cooperative yielding
void WindowManager::UpdateAll(bool force, bool ToolbarUpdate, bool repositionWindows, bool draw_toolbar_ontop)
{


 ToolbarUpdate=false;
 draw_toolbar_ontop=false;
 //fuck off, i'm not dealing with this shit

    // Only the compositor task paints. Another task asking for a frame
    // (an app's start, the browser) gets one on the compositor's next pass
    // instead of writing the framebuffer at the same time as it.
    const TaskHandle_t owner = compositor_task_.load(std::memory_order_acquire);
    if (owner && owner != xTaskGetCurrentTaskHandle()) {
        request_frame(force);
        return;
    }

    Lock guard(*this);

    force = force_requested_.exchange(false, std::memory_order_acq_rel) || force;
    const bool requested = frame_requested_.exchange(false, std::memory_order_acq_rel);

    uint32_t now_ms = esp_timer_get_time() / 1000;
    if (!force && !requested && (now_ms - last_update_ms_) < frame_cfg_.min_frame_interval_ms) {
        return;
    }

    last_update_ms_ = now_ms;

    // Sample before drawing. end_focus_frame acks this value, not a later bump.
    const uint32_t focus_epoch = appManager::instance().begin_focus_frame();

    bool did_any_drawing = false;

    // === CRITICAL: Skip repositioning if we are in fullscreen mode ===
    bool is_fullscreen_active = (fs_state.fullscreen_win != nullptr);
    if (repositionWindows && !windows_repositioned && !is_fullscreen_active) {
        RepositionAllWindows();
        tb_dirty = true;
        did_any_drawing = true;
    }

    // Remove null entries. Hidden and suspended windows stay registered;
    // only unregisterWindow() removes a live window.
    if (PruneDeadWindows()) did_any_drawing = true;

    // Sort by layer (stable: equal layers keep their registration order, so
    // two windows on one layer do not swap from frame to frame)
    std::stable_sort(windows.begin(), windows.end(),
        [](const std::shared_ptr<Window>& a, const std::shared_ptr<Window>& b) {
            if (!a) return false;
            if (!b) return true;
            return a->Initialcfg.Layer < b->Initialcfg.Layer;
        });
    rebuild_vis_cache();

    // Background config/theme hand-off, then the frame. An opaque window
    // that covers the screen (fullscreen) hides the background through the
    // coverage map, so nothing under it is painted.
    apply_pending_background();

    // Draw toolbar BEHIND windows
    if (!draw_toolbar_ontop && ToolbarUpdate && m_toolbarConfig.showToolbar) {
        DrawToolBar();
        vTaskDelay(pdMS_TO_TICKS(1));
        did_any_drawing = true;
    }

    // force is for this frame only. (It set enable_refresh_override on every
    // window and never cleared it, so after one forced frame every window
    // repainted on every frame from then on.)
    if (compose_frame(force)) did_any_drawing = true;

    // Draw toolbar ON TOP
    if (draw_toolbar_ontop && ToolbarUpdate && m_toolbarConfig.showToolbar) {
        DrawToolBar();
        vTaskDelay(pdMS_TO_TICKS(1));
        did_any_drawing = true;
    }

    // === Notify display task only when needed ===
    // (core1_createData presents after UpdateAll returns; the push task waits
    //  on that, not on a task notification.)
    if (did_any_drawing || force || tb_dirty) {
        g_display_dirty = true;
    }

    tb_dirty = false;   // reset toolbar dirty flag
    appManager::instance().end_focus_frame(focus_epoch);
}












//WARNING: THIS FUNCTION HAS SIGNIFICANT HISTORY OF CAUSING WDT TIMEOUT FAILURES! THIS IS HEAVY! IF YOU ARE USING REALLY IMPORTANT STUFF WE MIGHT WANT TO USE HEADLESS MODE!

//6/24/2026 attempted fix; was too heavy with interval timing pushing all the time
void core2_push(void* pv)
{
    esp_task_wdt_add(NULL);

    esp_task_wdt_config_t wdt_config = {
        .timeout_ms = 8000,
        .idle_core_mask = (1 << portNUM_PROCESSORS) - 1,
        .trigger_panic = true
    };

    esp_task_wdt_reconfigure(&wdt_config);

    while (!(v_env.headless)){
        //while 1 loop, but only if it has "head" display attatched. no sense if not, really
    //this method waits for the core 1 task to say push instead of automatically doing so continuously
    // (the "say push" is screen_present() in core1_createData: it copies the
    //  dirty rects into the front buffer and hands them here. The wait has a
    //  timeout so the watchdog is fed while nothing is drawn.)
    esp_err_t err = screen_push_service(fb_cfg_default.present_wait_ms);
    if (err == ESP_OK) {
        g_display_dirty = false;
    } else if (err != ESP_ERR_TIMEOUT) {
        ESP_LOGW(TAG, "push: %s", esp_err_to_name(err));
    }

    esp_task_wdt_reset();
}
    //old framegen type disabled for now
    /*
    while (1)
    {
        uint8_t target_fps = v_env.UseFrameThrottle
            ? v_env.framethrottle_target
            : v_env.fpsTarget;

        if (target_fps == 0)
            target_fps = 1; // avoid divide-by-zero

        const uint32_t target_frame_interval_ms = 1000 / target_fps;

        // Wait for notification OR timeout
        ulTaskNotifyTake(
            pdTRUE,
            pdMS_TO_TICKS(target_frame_interval_ms)
        );

        uint32_t now = esp_timer_get_time() / 1000;

        // Don't push faster than target FPS
        if ((now - g_last_display_time) < target_frame_interval_ms)
        {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }

        if (!g_display_dirty)
        {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }

        if (xSemaphoreTake(g_display_mutex, pdMS_TO_TICKS(50)) == pdTRUE)
        {
            esp_task_wdt_reset();

            display_framebuffer(true, false);

            g_last_display_time = now;
            g_display_dirty = false;

            xSemaphoreGive(g_display_mutex);
        }

        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(1));
    }*/

}

void launchTHESTUPIDMOTHERFUCKINGPEICEOFSHITDISPLAYPUSHTASKFUCKYOU(){
xTaskCreatePinnedToCore(core2_push, "core2", 8192, NULL, 5, &core2TaskHandle, 0);
}

// ---------------------------------------------------------------------------
// Toolbar as a Window
// ---------------------------------------------------------------------------

Toolbar::Toolbar(const WindowCfg& cfg)
    : Window(cfg, "")
    , cfg_(g_defaultToolbarConfig)
{
    style = ui_style_dark();
    root = ui_w_box(nullptr, cfg.win_width, cfg.win_height);
    if (root) {
        root->style = style;
        title_ = ui_w_title(root, cfg.name[0] ? cfg.name : "toolbar");
        if (title_) {
            title_->w = cfg.win_width;
            title_->h = 14;
        }
        ui_w_layout_v(root);
    }
}

void Toolbar::set_text(const char* text)
{
    if (title_) title_->text = text;
    dirty = true;
}

void Toolbar::set_items(toolbar_items_t items)
{
    cfg_.icons_shown = items;
    dirty = true;
}

void Toolbar::DrawToolBar()
{
    /* TODO: unfuck this — toolbar stays on plain text, not a text block. */
    if (root) ui_w_draw(root, wi_sizing.Xpos, wi_sizing.Ypos);
    /* Registered status icons, 16x16, left to right. */
    int x = wi_sizing.Xpos + 2;
    int y = wi_sizing.Ypos + 4;
    for (int i = 0; i < 16; ++i) {
        if (!cfg_.ref_iconptrs[i]) continue;
        if (!(cfg_.icons_shown & (1 << i))) continue;
        const uint8_t* bits = (const uint8_t*)cfg_.ref_iconptrs[i]->data;
        icon_draw_1bit(x, y, 16, 16, bits, 0xFFFF);
        x += 18;
        if (x + 16 > wi_sizing.Xpos + wi_sizing.Width) break;
    }
}

ui_widget_t* WindowManager::hit_element(int sx, int sy, std::shared_ptr<Window>* out_win)
{
    Lock guard(*this);
    if (out_win) *out_win = nullptr;
    auto win = window_at(sx, sy);
    if (!win) return nullptr;          /* background */
    if (out_win) *out_win = win;
    if (!win->root) return nullptr;
    int ox = 0, oy = 0, ww = 0, wh = 0;
    win->get_physical_bounds(ox, oy, ww, wh);
    return ui_w_hit(win->root, sx - ox, sy - oy);
}

void WindowManager::raise_to_front(std::shared_ptr<Window> win)
{
    Lock guard(*this);
    if (!win) return;
    /* Higher layer draws later and sits on top. 254 is the app ceiling;
       255 is reserved for the OS. */
    win->set_layer(FULLSCREEN_LAYER);
    /* Other windows can already be at 254. Move this one to the end of the
       list so the stable sort puts it after them, on top. If it was not
       already last, the stacking changed: its rect is damage. */
    auto it = std::find(windows.begin(), windows.end(), win);
    if (it != windows.end() && std::next(it) != windows.end()) {
        std::rotate(it, std::next(it), windows.end());
        if (win->is_shown()) {
            const WenvRect r = win->screen_rect();
            invalidate_background_rect(r.x, r.y, r.w, r.h);
        }
    }
    SortWindowsByLayer();
}


static void window_on_widget_damage(void* owner, int x, int y, int w, int h)
{
    if (owner) static_cast<Window*>(owner)->note_widget_damage(x, y, w, h);
}

void Window::note_widget_damage(int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    WenvRect r{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
    if (content_damage_set_) content_damage_ = wenv_rect_union(content_damage_, r);
    else {
        content_damage_ = r;
        content_damage_set_ = true;
    }
    dirty = true;
}

ui_widget_t* Window::ensure_text_widget()
{
    if (root && root->type == UI_W_TEXT) return root;
    if (root) {
        for (ui_widget_t* c = root->first_child; c; c = c->next) {
            if (c->type == UI_W_TEXT) return c;
        }
        return ui_w_text(root, wi_sizing.Width, wi_sizing.Height);
    }
    root = ui_w_text(nullptr, wi_sizing.Width, wi_sizing.Height);
    return root;
}

static void free_para_children(ui_widget_t* t)
{
    if (!t) return;
    ui_widget_t** link = &t->first_child;
    while (*link) {
        ui_widget_t* c = *link;
        if (c->type == UI_W_TEXT) {
            *link = c->next;
            c->next = nullptr;
            ui_w_free(c);
        } else {
            link = &c->next;
        }
    }
}

static int block_lines(const uint8_t* blob, size_t len)
{
    fb_block_cursor_t c;
    if (fb_block_open(&c, blob, len) != ESP_OK) return 1;
    int lines = 1;
    fb_block_seg_t s;
    for (;;) {
        esp_err_t e = fb_block_next(&c, &s);
        if (e != ESP_OK) break;
        if (s.is_text) {
            for (uint16_t i = 0; i < s.text_len; ++i)
                if (s.text[i] == '\n') lines++;
        } else if (s.op == FB_OP_BREAK) {
            lines++;
        }
    }
    return lines < 1 ? 1 : lines;
}

esp_err_t Window::SetBlock(const uint8_t* blob, size_t len)
{
    ui_widget_t* text = ensure_text_widget();
    if (!text || !text->node) return ESP_ERR_NO_MEM;
    free_para_children(text);
    ui_w_set_owner(root ? root : text, this, window_on_widget_damage);
    text->style = style;
    esp_err_t e = text_node_set_blob(text->node, blob, len);
    if (e != ESP_OK) return e;
    use_block_ = true;
    dirty = true;
    content_dirty = true;   /* first paint of a new block is the whole window */
    return ESP_OK;
}

esp_err_t Window::SetOml(const char* src, size_t len)
{
    if (!src) return ESP_ERR_INVALID_ARG;
    uint8_t* buf = (uint8_t*)heap_caps_malloc(FB_BLOCK_MAX_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) buf = (uint8_t*)malloc(FB_BLOCK_MAX_BYTES);
    if (!buf) return ESP_ERR_NO_MEM;

    fb_oml_para_t paras[FB_OML_MAX_PARAS];
    fb_oml_slot_t slots[FB_BLOCK_MAX_SLOTS];
    int np = 0, ns = 0, el = 0, ec = 0;
    size_t out_len = 0;
    esp_err_t e = fb_oml_parse(src, len, nullptr, buf, FB_BLOCK_MAX_BYTES, &out_len,
                               paras, FB_OML_MAX_PARAS, &np,
                               slots, FB_BLOCK_MAX_SLOTS, &ns,
                               nullptr, &el, &ec);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "oml: %s at %d:%d", esp_err_to_name(e), el, ec);
        free(buf);
        return e;
    }
    ui_widget_t* text = ensure_text_widget();
    if (!text || !text->node) {
        free(buf);
        return ESP_ERR_NO_MEM;
    }
    free_para_children(text);
    ui_w_set_owner(root ? root : text, this, window_on_widget_damage);
    text->style = style;
    int line_h = fb_font_line_h(ui_font(text->font));
    if (line_h < 1) line_h = 8;

    if (np <= 1) {
        const uint8_t* b = np == 1 ? buf + paras[0].off : buf;
        size_t n = np == 1 ? paras[0].len : out_len;
        e = text_node_set_blob(text->node, b, n);
        text->align = np == 1 ? paras[0].align : 0;
    } else {
        text_node_free(text->node);
        text->node = text_node_create();
        if (!text->node) {
            free(buf);
            return ESP_ERR_NO_MEM;
        }
        for (int i = 0; i < np && e == ESP_OK; ++i) {
            ui_widget_t* para = ui_w_paragraph(text, paras[i].align);
            if (!para || !para->node) { e = ESP_ERR_NO_MEM; break; }
            para->style = style;
            para->h = (int16_t)(block_lines(buf + paras[i].off, paras[i].len) * line_h);
            e = text_node_set_blob(para->node, buf + paras[i].off, paras[i].len);
        }
        ui_w_layout_paragraphs(text);
    }
    free(buf);
    if (e != ESP_OK) return e;
    for (int i = 0; i < ns; ++i) {
        ESP_LOGI(TAG, "oml slot %s id %u para %u", slots[i].name, slots[i].id, slots[i].para);
    }
    use_block_ = true;
    dirty = true;
    content_dirty = true;
    return ESP_OK;
}
