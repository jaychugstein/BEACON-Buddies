#pragma once
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NVS_NOT_INITIALIZED 0x1101
const char *esp_err_to_name(esp_err_t e);
