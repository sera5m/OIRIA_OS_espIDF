/* Host-test stand-in for al_scr's screen_get_subpixel_order(): the panel
   reports RGB. Tests that need other orders (blitmap host test) define
   their own. Not part of the firmware build. */
#include "hardware/drivers/abstraction_layers/enums_subpixel.h"

subpixel_order_t screen_get_subpixel_order(void)
{
    return SUBPIXEL_ORDER_RGB;
}
