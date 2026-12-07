#pragma once
// Ready-made background configs. Pass one to
// WindowManager::getInstance().set_background(). None is enabled by default;
// the system default stays wenv_bg_preset_solid() (black with ui_style_dark).

#include "structs_window_env.h"

/* The default: one color, the theme's bg role. */
BackgroundCfg wenv_bg_preset_solid();

/* Topography: the three-blob field with a sin*cos warp,
     z = e^-((x-1)^2+(y-1)^2) + 0.8 e^-((x+1.2)^2+(y+0.8)^2)/0.8
       - 0.7 e^-((x-0.5)^2+(y+1.5)^2)/0.6 + 0.5 sin(x) cos(y)
   with x = 3u, y = 3v, dithered bands from bg to border, contour lines in
   accent, plus one rotated parabola and two arcs as overlays. */
BackgroundCfg wenv_bg_preset_topography();

/* Same field, contour lines only (no dithered fill): the quietest version. */
BackgroundCfg wenv_bg_preset_contours();
