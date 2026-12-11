# oiriaos is an operating system project, and has many requirements to make it be engineered to the best possible standard

THIS IS FOR BOTH HUMANS AND AI. I AM NOT EXEMPT,. YOU ARE NOT, NOBODY IS EXEMPT

-when changing something, write small notes in a .md file in the same directory as the file, under "systemname_notes.md". in the file use the following format:
"
date and time (like `December 05, 2026, 20:49 CST`)
-overall goal of your changes (brevity, give overview only)
-what specific changes you performed in this update
-why 
"

-avoid stub implementation: if you change a system, complete the changes to that system, write notes on what you did, and then take note of what other systems your current system influenced, so you can propogate the changes to the other systems that are dependant on it, so you can therefore not break the codebase by partial changes

**avoiding shit code**
-no if ladders longer than 5 if else statements. if you need 5 or more, use an enum unless you have a good reason. (and also put enums in their own dedicated .h files, eg enums_this_subsystem.h )
-avoid O(n²) or worse in loops that run every frame or every tick unless it's justified in a comment
-use state machines when complex conditions are present! state machines avoid creating bugs of ambiguity
-avoid removing other modules code if you bungled one module. roll it back, think out the architecture, and try again! i believe in you.
-configs are to be put in structs, in files simular to structs_this_subsystem .h/.c or .hpp/.cpp as needed.

- Layer direction, so dependencies are correctly wrapped behind MINIMAL correct and robust abstraction layers: drivers → HAL (`hrs`) → middle layer → core → apps. Apps never include a driver directly.
- Enum-indexed tables get a `_Static_assert` on the count
- No magic numbers. Those go in config structs. the default values must have a comment saying why.

- state machines are okay if layered but best if explained why. when layering state machines in complex code, split them into functions:
example(not real code, heavily simplified)
function a: drawshape(enum: shape, arr* shape_edges) switches several modes. each mode does something different. example: this picks what shape to draw in the buffer
function a1: covers drawing polygons of any shape, from raw points 
function a2: draws triangles
function a3: draws squares
function a4: draws hexagons

Dispatch and state machines

    A mode dispatch selects behavior from an input value. A state machine stores state between calls and changes state on events. Name which one you are writing.
    The top-level function only selects. It contains a switch on an enum (or an enum-indexed function table), and each case calls one dedicated function. Put no logic in the cases.
    Every switch has a default that logs and returns an error.
    When you layer state machines, each layer is its own function and its own enum, and the parent layer does not read the child layer's state directly.
    Write one comment per state machine that lists the states and why each transition exists.
    If two cases do the same work with different parameters, merge them into one general function and pass the parameter.


 embedded rules

    Memory: DMA buffers go in internal DMA-capable RAM, never PSRAM. No allocation in ISRs or per-frame hot paths. Big buffers go in PSRAM, do not let this overflow internal memory!
    ISRs: mark them IRAM_ATTR, never block in them, and hand work off to tasks through queues or notifications.
    Concurrency: every piece of shared state has one owning task, and everything else gets to it through a queue or mutex. No unowned globals.
    Errors: return esp_err_t or a subsystem error enum. ESP_ERROR_CHECK only during boot. No silent failures.
    One type for one fact. Do not add a second enum that means the same thing as one that already exists.




**language and phrasing**
-either do something entirely, or say you can't do it, or simply write a partial implementation if you can't do the whole thing yourself, then FLAG IT in the todo. it is OKAY to not finish. it is NOT okay to say you have finished when you do not
-no ai-isms in documentation. be straightforward, do not be dramatic. be literal, use no triple emphasis phrasing, english only, preffered technical english to avoid ambiguity
asd-ste100 technical english provides an example.
do not confuse plausibility for correctness. 





**orderly codebase**
-if you are making functions,enums, or other reusable code, place it in a location where it can be reused, so that it can actually be a general case standard. this avoids boilerplate, ambiguity, transformations, and eigenbugs. general purpose libraries and reusable clean code are the backbone of an efficient, low maintence, and functional codebase. 
-cmakelists has to be updated for new files. if they're incomplete, just comment them out on cmake but put them there under the relavent sub-category

**Missing: repo hygiene**
- Don't edit `third_party`. Don't touch KiCad or board files unless the task is about hardware.
- Ask before deleting files or renaming folders.
- Keep the author's existing comments.


-clean seperation of concerns into subfolders:

subfolder explanation and library:

**Hardware docs and board files**
- `hardware`: board-support root with wiring, the hardware registry, drivers, and the BOM
- `hardware/docs`: the firmware BOM, `components_bom.csv`
- `hardware/hrs`: hardware registration macros; `gen_hw_regtable.py` builds the boot table from them
- `hardware/wiring`: ESP32-S3 pin map and bus assignments, in `wiring.h`
- `device_info/ESP32_Smartwatch_final`: design notes, an older copy of the BOM, datasheets, and the KiCad project
- `device_info/.../datasheets`: PDFs for the DS3231, IST8310, LoRa1262, BMA400, MAX30102, and the displays
- `device_info/.../esp32smart`: KiCad schematic, PCB, gerbers, custom footprints, and BOMs
- `device_info/wiki_ulp`: a written guide to the sss/ULP shared-state API

**Drivers** (`hardware/drivers/`)
- `abstraction_layers`: the `ScreenDriver` table (`al_scr`): picks the panel and plugs its send function into the framebuffer layer
- `accel`: BMA400 driver plus a background motion service for steps, tilt, and g-force
- `devices_i2c`: the shared I2C bus handle and helper transactions
- `encoders`: KY-040 rotary encoder driver and its boot check
- `generic`: GPIO buttons, a USB-serial check, and shared device states
- `generic/buzzermotor`: **empty**, both files are 0 bytes
- `heartMonitor`: MAX30102 heart rate and SpO2, plus metrics, live sessions, and profiles
- `image`: one loader for BMP, TGA, JPEG, PNG, GIF, and others
- `lcd/fb`: the generic framebuffer layer: back/front buffers, dirty tracking, present/push handoff, drawing primitives, color order, text, shape lists. No panel code
- `lcd/lcd_spi_io`: SPI transport for DC-pin panels: polled commands, pixel data streamed through internal DMA staging buffers
- `lcd/st7789v2`: ST7789V2 panel driver (init, windows, send), the main display
- `lcd/ssd1351`: SSD1351 panel driver with the same structure as st7789v2; not in the build
- `lcd/crt_rca_mono`: black-and-white NTSC composite video out, using DMA and a resistor network
- `lcd/fonts`: font handles (`fontdata`); `lcd/fonts/blitmaps` holds the generated fonts, their sources and `LICENSES/`
- `lcd/blitmap`: the blitmap format (packed fonts and 1-bit images) and its host test
- `lora`: SX1262 driver with config, send/receive, RSSI/SNR, and a test
- `mag`: IST8310 magnetometer detect and read; its header says the read may still be a stub
- `nfc`: PN532 read/write for Mifare Classic and Ultralight, no DESFire
- `power`: TP4056 charging policy, with the CE pin, a 95% charge hold, and the LED
- `psram_std`: a PSRAM allocator so `string` and `vector` can live in PSRAM
- `rtc`: DS3231 detect, read, set, and a test
- `sd_card`: SD mounting and the file-viewer extension lookup table
- `sd_card/fs`: the filesystem API apps use, covering FAT, ext4, LittleFS, USB mass storage, and reformatting
- `secondary_cpu`: just a header sketch, **not a real driver**
- `touch`: CST816 driver, input filtering, and turning touches into events
- `touch/lcd_touch_interact`: notes plus a **second `touchscreen_cfg.hpp` that doesn't match the first**

**OS core** (`os_code/`)
- `core/com`: boot sequence (`dplbs`), device table, BLE link, remote commands, collective UART, and roles
- `core/notification_sys`: posting and processing notifications; the ULP alarm and timer hooks are still stubs
- `core/output`: **empty** `rShell_output_module` files, plus a bus-type enum that looks AI-generated
- `core/output/audio_out`: **empty**, just a 0-byte `New Text Document.txt`
- `core/rShell`: the app framework and app manager (lifecycle, focus, registration)
- `core/rShell/enviroment`: packed config for user, BLE, radio, time, and CPU scaling
- `core/rShell/ext_programs`: `.orp` header, the app loader, ELF symbol linking, and fetching
- `core/rShell/streams`: pipes, pools, the pump, filters, and stream definitions; the CBOR output isn't finished
- `core/rs_vm`: the toplethos VM runtime and docs (an interpreter, no JIT)
  - `vm`: bytecode VM, parser, opcodes, host hooks, latex, nseq, and trig
  - `vm_modules`: optional language modules: shell, threads, flowmap, `@immut`, and property bits
  - `debugger`: stats dump, error messages, and a reference-table printer
  - `examples`: sample `.vul` scripts; `stdlib`: `siggen.vul`
- `core/screenshot`: saves the framebuffer to `/sdcard/shots/*.bmp`
- `core/window_env`: the window manager, canvas, DOM pack, and UART discovery; also a **leftover copy of `boot_role.c`** and a bootloader snippet
- `core/window_env/icons`: bitmap icons and a helper to draw them; `ui`: widget tree, styles, and font picker
- `yapSys`: the Unirc messenger, all in headers (comm tables, payload map, route sorter); sending and the UI are stubs, and it **isn't in the firmware CMake**

**Middle layer** (`os_code/middle_layer/input/`)
- the folder itself: event types, the combined device list, and the input queue
- `hostusb`: USB keyboard/mouse host sketch, plus a todo for mass storage and rubber ducky
- `inputProscessorTask`: the task that polls input devices and routes events
- `rubberducky`: injects keystrokes from strings; it **includes a `keymap.hpp` that isn't in this folder**
- `touch`: the pointer model, with relocating, double-tap to select, and hiding when idle

**Apps** (`os_code/applications/`)
- `menu`, `settings` (time, link, about), `watch` (face, alarms, ULP time), `keyboard` (on-screen, takes over half the screen), `fileviewer`, `health` (overview, graph, live heart rate)
- `2048`, `pong`, `snake`: playable games
- `scope`: oscilloscope; `siggen`: function generator UI; `siglab`: **header-only, not a registered app**
- `browser`: renders HTML/markup in a window, **not a real network browser**
- `discord`: webhook helper, compiled in but not a windowed app
- `toolkit/RemoteKeyboard`: rubber-ducky app and keymap, **not in CMake**
- `toplethosApp`: a minimal VM console on the watch

**Firmware entry and low level**
- `main`: the ESP-IDF main component; its CMake lists sources from across the repo
- `main/Vm_accel`: optional speedups for the toplethos VM (a Q15 sine table), off unless you opt in
- `Fboot`: boot stages split out (encoders, I2C, SPI, SD, LCD), **overlaps the newer `dplbs`**
- `sss`: the main CPU's copy of the ULP's clock, alarms, and wake flags
- `ulp`: the ULP RISC-V program, handling the minute clock, timers, alarms, and shake to wake
- `.github/workflows`: a push hook that posts change summaries to Discord

**Desktop tools**
- `desktop`: host-side tools, including `orp_pack.py` and `blitmap.sh` (fonts and 1-bit images to blitmap C data)
- `desktop/msvg`: `svg_to_msvg.py`, which converts simple SVG rectangles to msvg CBOR
- `desktop/toplethos_ide`: a **leftover** GTK4 IDE; its own README says don't treat it as the real one
- `scripts`: `gen_hw_regtable.py`

**Scratch and support**
- `assets`: embedded bitmaps and icons
- `code_stuff`: shared types and helpers (these are compiled in)
  - `precomputed_math`: Q15 trig lookup tables, and `gfx_raster_i16` (integer line/circle/arc/Bezier rasterizers, piecewise-linear curves, Bayer dither; for the background and the graphing calculator), compiled in
  - `signal_gen`: signal generator instructions and output backends, compiled in
  - `custom_vartypyes`: a broken angle-sensor sketch and an empty header
  - `power`: an unused sleep plan, `powermanager5000`, separate from the power driver
- `components`: only `MSVG.md`, so **not actually an IDF components folder**
- `examples`: one `wave.vul` that **differs from the one in the VM's examples**

**Third-party**: `AnimatedGIF`, `PNGdec`, `lwext4`, `nanosvg` are submodules that **aren't checked out**. `toplethos-lang` is listed in `.gitmodules` but **the folder doesn't exist**.

**Cleanup candidates**
- **Empty:** `buzzermotor`, `audio_out`, the `rShell_output_module` files, `Fboot/includeblobs.h`, and `CommonMathConst.h`
- **Misspelled:** `custom_vartypyes`, `enviroment`, `inputProscessorTask`, and `yapSys/messanger_services.h`
- **Duplicates:** two `boot_role.c`, two `touchscreen_cfg.hpp`, two `components_bom.csv`, and two `wave.vul`
- **Leftover or stale:** `Fboot`, the toplethos IDE, `components/`, `code_stuff/power`, and the repo-root `tusb_hid_example_main.cpp`, which is actually `app_main`
- **Broken references:** the rubber-ducky `keymap.hpp` include, the missing `toplethos-lang` submodule, and `esp32smart/.history`, which is registered as a submodule but has no entry in `.gitmodules`
