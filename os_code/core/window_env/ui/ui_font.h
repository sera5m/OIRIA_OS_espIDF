#pragma once
#include <stdint.h>
#include "hardware/drivers/lcd/fonts/font_basic_types.h"
#include "os_code/core/window_env/ui/enums_ui_font.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Size request -> font. Unknown sizes below 12 give 6x8, 12 and up 8x16. */
fontdata ui_font(ui_font_size_t size);
/* Named face -> font. Out of range logs an error and gives 6x8. */
fontdata ui_font_face(ui_font_face_t face);

#ifdef __cplusplus
}
#endif
