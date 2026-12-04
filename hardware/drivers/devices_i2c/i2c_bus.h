#pragma once
/*
 * One I2C bus. GPIO 9 SDA, GPIO 8 SCL, port 1.
 * Why: every driver was going to open its own bus. The IDF allows one owner.
 * How: i2c_bus_get creates it once and returns the handle.
 * Connection: stage_2 and every I2C driver call this. Probes use it.
 */
#include "esp_err.h"
#include "driver/i2c_master.h"

i2c_master_bus_handle_t i2c_bus_get(void);
