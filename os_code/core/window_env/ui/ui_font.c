#include "ui_font.h"
#include "esp_log.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_avr_classic_6x8.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_avr_classic_8x16.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_digits_8x8.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_mono_10x16.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_dejavu_mono_12.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_dejavu_mono_16.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_ter_8x16.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_micro_sp_5x9.h"

static const char* TAG = "ui_font";

/* Size request at or above this picks the 16 px face. */
#define UI_FONT_LARGE_FROM 12

/* Indexed by ui_font_face_t. */
static const fontdata* const k_faces[UI_FACE_COUNT] = {
    [UI_FACE_AVR6]          = &ft_AVR_classic_6x8,
    [UI_FACE_AVR16]         = &ft_avr_classic_8x16,
    [UI_FACE_DIGITS]        = &ft_digits_8x8,
    [UI_FACE_MONO10x16]     = &ft_mono_10x16,
    [UI_FACE_DEJAVU_MONO12] = &ft_dejavu_mono_12,
    [UI_FACE_DEJAVU_MONO16] = &ft_dejavu_mono_16,
    [UI_FACE_TER8x16]       = &ft_ter_8x16,
    [UI_FACE_MICRO_SP]      = &ft_micro_sp_5x9,
};
_Static_assert(sizeof(k_faces) / sizeof(k_faces[0]) == UI_FACE_COUNT, "one font per ui_font_face_t");

fontdata ui_font(ui_font_size_t size)
{
    if (size == UI_FONT_DIGITS) return ft_digits_8x8;
    if (size >= UI_FONT_LARGE_FROM) return ft_avr_classic_8x16;
    return ft_AVR_classic_6x8;
}

fontdata ui_font_face(ui_font_face_t face)
{
    if ((unsigned)face >= UI_FACE_COUNT) {
        ESP_LOGE(TAG, "face %d not known, using 6x8", (int)face);
        return ft_AVR_classic_6x8;
    }
    return *k_faces[face];
}
