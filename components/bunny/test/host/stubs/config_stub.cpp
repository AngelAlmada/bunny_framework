#include "config/config.h"

static bunny_config_t s_mock_config = {
    /* device */ { "esp32-001", "Bunny ESP32 Mock", "Device for host tests", "mock", "1.0.0" },
    /* discovery */ { false, 0, 0 },
    /* webhook */ { 80, "/", 1000 },
    /* wifi */ { "mock_ssid", "mock_pass", "WPA2", 3, 10000 },
    /* security */ { "secret-token" }
};

const bunny_config_t* bunny_config_get(void) {
    return &s_mock_config;
}

void bunny_config_load(void) {
}
