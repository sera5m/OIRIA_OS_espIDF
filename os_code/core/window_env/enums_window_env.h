#pragma once
#include <stdint.h>

/* Enums for the window environment (WindowManager and Window).
   One file for all of them, so every user includes the same definitions. */

/* Window visibility. One field per window. Who may change it:

   WIN_VIS_SHOWN
       Drawn, updated and hit-testable. Default.
   WIN_VIS_HIDDEN
       Hidden by the owner (Window::hide()) or by the OS (the toolbar when it is
       switched off). Stays registered. Not drawn, not updated, not hit-testable.
       Only Window::show() or the OS puts it back. Fullscreen restore never
       touches a window in this state.
   WIN_VIS_SUSPENDED_BY_FULLSCREEN
       Set only by WindowManager::make_window_fullscreen() on windows that were
       WIN_VIS_SHOWN. Same effect as HIDDEN while it lasts. Only
       WindowManager::restore_from_fullscreen() clears it, and it clears only
       this state. If the owner calls hide() on a suspended window, the state
       becomes WIN_VIS_HIDDEN, so restore leaves it hidden.

   Transitions:
       SHOWN     -> HIDDEN                       owner or OS hides the window
       HIDDEN    -> SHOWN                        owner or OS shows the window
       SHOWN     -> SUSPENDED_BY_FULLSCREEN      another window goes fullscreen
       SUSPENDED -> SHOWN                        fullscreen ends
       SUSPENDED -> HIDDEN                       owner hides it while suspended
   Removing a window from the manager is a separate operation:
   WindowManager::unregisterWindow(). Visibility never removes a window. */
typedef enum : uint8_t {
    WIN_VIS_SHOWN = 0,
    WIN_VIS_HIDDEN,
    WIN_VIS_SUSPENDED_BY_FULLSCREEN,
    WIN_VIS_COUNT
} WindowVisibility;
