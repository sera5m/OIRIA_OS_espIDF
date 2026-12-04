#pragma once
#include "os_code/core/rShell/rshell_appFramework.hpp"
#include "os_code/core/window_env/MWenv.hpp"
#include <memory>

class SettingsApp : public AppBase {
public:
    explicit SettingsApp(const ApplicationConfig& cfg);
    void on_start() override;
    void on_stop() override;
    void tick_app(uint32_t delta_ms) override;
private:
    std::shared_ptr<Window> win;
    void redraw();
};
void register_settings();
