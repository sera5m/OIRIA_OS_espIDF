#include "sensor_tests.h"
#include "esp_log.h"
extern int ds3231_test(void);
extern int ist8310_test(void);
extern int pn532_test(void);
extern int lora1262_test(void);
extern int bma400_test(void);
extern int motion_test(void);
extern int heartrate_test(void);
extern int cst816_test(void);
static const char* TAG = "sensor_tests";
int sensor_tests_run(void) {
    int f = 0;
    f += ds3231_test();
    f += ist8310_test();
    f += pn532_test();
    f += lora1262_test();
    f += bma400_test();
    f += motion_test();
    f += heartrate_test();
    f += cst816_test();
    ESP_LOGI(TAG, "done, %d failed", f);
    return f;
}
