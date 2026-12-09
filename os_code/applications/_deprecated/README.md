# Deprecated applications

December 08, 2026, 18:55 CST

Goal: take the applications out of the build while the OS is reworked, and keep them as design notes (how apps use `AppBase`, windows, canvas, the input events and the old markup).

## What is here

Moved with `git mv`, so `git log --follow` still works:

| Folder | What it was |
|---|---|
| `watch/` | WatchApp, the default app opened at boot |
| `menu/` | `app_launcher_menu`, the launcher |
| `fileviewer/` | File_Viewer_App (with `file_viewer_notes.md`) |
| `browser/` | BrowserApp and `html_to_mwenv` (HTML to OML, for `Window::SetOml`) |
| `pong/`, `snake/`, `2048/` | games; `game_stats.hpp` is shared by the three |
| `siggen/`, `scope/`, `siglab/` | signal generator and scope apps; `siglab/trace_plot.hpp` is shared |
| `health/` | HealthApp |
| `settings/` | SettingsApp |
| `keyboard/` | on-screen keyboard (`KeyboardApp::show/hide`, nothing called it) |
| `toplethosApp/` | Toplethos VM host app (`rsvm_install_esp_host_ui`) |
| `toolkit/RemoteKeyboard/app_rubberducky.*` | rubberducky app |

The `#include` lines between the moved files point at the new paths. Nothing else in these files was changed, so they do not build from here (not compiled, not in `main/CMakeLists.txt`).

## What stayed in `os_code/applications/`

- `discord/discord_rpc.*`: not an app. `tusb_hid_example_main.cpp` calls `send_discord_rpc_msg`, and the file's own header says it belongs under `os_code/core/com/`.
- `toolkit/RemoteKeyboard/keymap.*`: `input_handler.cpp` and `ipt_x.cpp` include `keymap.hpp`.

## What was changed outside to remove the references

- `main/CMakeLists.txt`: sources and include dirs of the apps removed.
- `app_registerTable.h`: `App_reg_table` is empty.
- `tusb_hid_example_main.cpp`: app includes, `extern register_health`, and the `open_app("WatchApp")` at boot (now a log line).
- `Fboot/bootfunctions.cpp`: include of `MS_watchapp.hpp`.
- `os_code/core/com/dplbs.c`: `register_settings()` in the HEAVY_HW stage.

## Still naming apps at run time (not changed)

These look an app up by its name, which now fails at run time instead of at build time: `rs_toplethos_httpd.cpp` (web buttons for `SigGenApp` and `ScopeApp`), `rs_vm_host_esp.cpp` (`sys_open_app`), the `.vul` examples (`open_app("Pong")`), and the stale `os_code/core/window_env/bootloader_final_app.snippet.cpp`, which is not built.
