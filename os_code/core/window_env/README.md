# Window environment split

Original monolithic `MWenv.cpp` / `MWenv.hpp` split into three units:

| Unit | Header | Source | Contents |
|------|--------|--------|----------|
| **Psram tile** | `PsramBackgroundTile.hpp` | `PsramBackgroundTile.cpp` | `BgFillType`, `p_bgTile_cfg`, `PsramBackgroundTile`, `blit_tile` / `blit_tile_clipped` |
| **Canvas** | `Canvas.hpp` | `Canvas.cpp` | `CanvasCfg`, `Canvas` |
| **Window / WindowManager** | `MWenv.hpp` | `MWenv.cpp` | rich-text tags, `WindowCfg`, `Window`, toolbar types, `WindowManager`, display-push task |
| **Background surface** | `wenv_background.hpp` | `wenv_background.cpp` | `WenvBackground` (renderer), `WenvBgDamage` (exposed rects), `WenvRect` helpers, `wenv_bg_palette()` |
| **Background presets** | `wenv_bg_presets.hpp` | `wenv_bg_presets.cpp` | `wenv_bg_preset_solid()`, `wenv_bg_preset_topography()`, `wenv_bg_preset_contours()` |

`enums_window_env.h` (`WindowVisibility`), `enums_wenv_background.h` (`BgMode`, `BgCurveType`), `ui/ui_style_role.h` (`ui_style_role_t`) and `structs_window_env.h` (`BackgroundCfg` and its parts) are header-only and are included by `MWenv.hpp`. They need no CMake entry.

The background rasterizers and the Bayer matrix come from `code_stuff/precomputed_math/gfx_raster_i16.c` (see `precomputed_math_notes.md` there).

`wenv_basicThemes.h` is unchanged and lives beside these files.

## Include order / dependencies

```
PsramBackgroundTile.hpp   (standalone)
Canvas.hpp                → needs Window forward-decl (provided)
MWenv.hpp                 → includes both of the above
```

`Canvas.cpp` includes `MWenv.hpp` for the full `Window` definition (LocalToScreen, dirty flags, etc.).

## ESP-IDF integration

Point `COMPONENT_SRCS` / `CMakeLists.txt` at all three `.cpp` files in the same component that previously only listed `MWenv.cpp`. Keep the include path covering this directory (or `os_code/core/window_env/`).

Example CMake fragment:

```cmake
set(srcs
    "os_code/core/window_env/MWenv.cpp"
    "os_code/core/window_env/Canvas.cpp"
    "os_code/core/window_env/PsramBackgroundTile.cpp"
    "os_code/core/window_env/wenv_background.cpp"
    "os_code/core/window_env/wenv_bg_presets.cpp"
    "code_stuff/precomputed_math/gfx_raster_i16.c"
)
```

Existing `#include "os_code/core/window_env/MWenv.hpp"` continues to work for code that only needs Window / WindowManager; pull in `Canvas.hpp` or `PsramBackgroundTile.hpp` directly when you only need those types.
