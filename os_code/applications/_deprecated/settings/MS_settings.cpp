#include "MS_settings.hpp"
#include "hardware/drivers/rtc/ds3231.h"
#include "os_code/core/com/ble_link.h"
#include "esp_log.h"
#include <stdio.h>

/*
 * Settings. Conf, time, sleep window, about.
 * Why: the menu listed it and it did not exist.
 * How: one window, text lines, redraw on tick.
 */
static const char* TAG = "settings";

SettingsApp::SettingsApp(const ApplicationConfig& cfg) : AppBase(cfg) {}

void SettingsApp::on_start() {
    win = std::make_shared<Window>("settings", 0, 0, 240, 240);
    WindowManager::getInstance().add_window(win);
    redraw();
}
void SettingsApp::on_stop() {
    if (win) WindowManager::getInstance().remove_window(win);
    win.reset();
}
void SettingsApp::tick_app(uint32_t) { redraw(); }

void SettingsApp::redraw() {
    if (!win) return;
    auto c = win->GetCanvas();
    if (!c) return;
    c->Clear();
    char line[48];
    ds3231_time_t t{};
    if (ds3231_read_time(&t) == ESP_OK)
        snprintf(line, sizeof(line), "%04u-%02u-%02u %02u:%02u", t.year, t.month, t.day, t.hour, t.min);
    else
        snprintf(line, sizeof(line), "time: no rtc");
    c->Text(4, 8, line);
    snprintf(line, sizeof(line), "bt: %s", ble_link_connected() ? "up" : "down");
    c->Text(4, 24, line);
    c->Text(4, 40, "sleep window via companion");
    c->Text(4, 64, "Oiria OS");
    c->Text(4, 80, "sera5m");
}

void register_settings() {
    AppManifest m;
    m.name = "SettingsApp";
    m.display_name = "Settings";
    m.description = "Time, link, about";
    m.capabilities = static_cast<uint32_t>(AppCapability::NEEDS_WINDOW);
    m.stack_size_bytes = 4096;
    m.priority = 4;
    m.tick_rate_hz = 1;
    m.create = [](const ApplicationConfig& cfg) { return std::make_shared<SettingsApp>(cfg); };
    appManager::instance().register_app(m);
    ESP_LOGI(TAG, "settings registered");
}
