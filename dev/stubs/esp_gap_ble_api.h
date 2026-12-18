#pragma once
#include <stdint.h>
typedef uint8_t esp_bd_addr_t[6];
typedef enum { BLE_ADDR_TYPE_PUBLIC = 0x00, BLE_ADDR_TYPE_RANDOM = 0x01 } esp_ble_addr_type_t;
typedef enum { BLE_SCAN_TYPE_PASSIVE = 0, BLE_SCAN_TYPE_ACTIVE = 1 } esp_ble_scan_type_t;
typedef enum { BLE_SCAN_FILTER_ALLOW_ALL = 0 } esp_ble_scan_filter_t;
typedef enum { ESP_GAP_SEARCH_INQ_RES_EVT = 0, ESP_GAP_SEARCH_INQ_CMPL_EVT } esp_gap_search_evt_t;
#define ESP_BLE_ADV_DATA_LEN_MAX 31
#define ESP_BLE_SCAN_RSP_DATA_LEN_MAX 31
typedef union {
    struct ble_scan_result_evt_param {
        esp_gap_search_evt_t search_evt;
        esp_bd_addr_t bda;
        esp_ble_addr_type_t ble_addr_type;
        int rssi;
        uint8_t ble_adv[ESP_BLE_ADV_DATA_LEN_MAX + ESP_BLE_SCAN_RSP_DATA_LEN_MAX];
        int flag;
        int num_resps;
        uint8_t adv_data_len;
        uint8_t scan_rsp_len;
    } scan_rst;
} esp_ble_gap_cb_param_t;
