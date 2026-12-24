// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jay Chugstein
//
// BEACON BUDDIES on the POOM: the hardware side of the game in sigmon_core.c.
//
// It only ever listens. The radios run in their receive-only modes (Wi-Fi promiscuous listening
// through the POOM's own Wi-Fi observer, a passive Bluetooth LE scan, the 802.15.4 energy and
// packet counter), and nothing is ever sent, joined, probed or jammed. A device's address goes
// straight into a salted hash; the game keeps the hash and the creature type, never the address
// or the network name.

#include "menu_sigmon.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "Arduboy2.h"
#include "bsp_pong.h"
#include "button_driver.h"
#include "buzzer.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_gap_ble_api.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "input_events.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "poom_ble_scan.h"
#include "poom_imu_stream.h"
#include "poom_led_rainbow.h"
#include "poom_sbus.h"
#include "poom_scanner_core.h"
#include "poom_wifi_ctrl.h"
#include "poom_wifi_observer.h"
#include "sigmon_core.h"
#include "ws2812.h"

#define SM_TAG "sigmon"
#define SM_STACK (6144U)
#define SM_PRIO (4U)
#define SM_TICK_MS (40U)
#define SM_MENU_RESUME "poom/menu/resume"
#define SM_NVS_NS "sigmon"
#define SM_NVS_KEY "save"
#define SM_NVS_BACKUP "backup"          /* the save as it was when the game was last opened */
#define SM_NVS_BROKEN "broken"          /* a save that couldn't be read, kept in case it can be rescued */
#define SM_SAVE_GAP_MS (4000U)          /* write the save at most this often */

/* how long each radio listens in turn, and how long a look round lasts while closing in */
#define SM_SLOT_WIFI_MS (9600U)         /* about one full pass over the 2.4 and 5 GHz channels */
#define SM_SLOT_BLE_MS (5000U)
#define SM_SLOT_ZB_MS (3200U)
#define SM_LOOK_ROUND_EVERY_MS (30000U)
#define SM_RADIO_RETRY_MS (30000U)      /* a radio that wouldn't start is skipped for this long */

static TaskHandle_t s_task;
static TaskHandle_t s_sound_task;
static QueueHandle_t s_sound_q;
static QueueHandle_t s_sight_q;
static volatile bool s_active;
static volatile bool s_sound_stop;
static bool s_buttons_subscribed;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
typedef struct
{
    uint32_t at_ms;                    /* when it went down */
    uint8_t button;
    bool held;                         /* an arrow repeating while it's held */
} sm_btn_t;
static sm_btn_t s_btn_queue[16];
#define SM_BTN_ROOM (sizeof(s_btn_queue) / sizeof(s_btn_queue[0]))
static volatile uint8_t s_btn_head, s_btn_tail;
static uint32_t s_salt;
static uint32_t s_plays;

static sm_carry_t s_carry;             /* the wait for the next beast, kept while the POOM stays on */
static bool s_carry_ok;
/* Everything big the game needs, about 26 KB. It's borrowed when the game opens and given back when
   it closes, so it costs the rest of the POOM nothing. It comes from the POOM's 8 MB of extra memory
   when that's switched on. */
typedef struct
{
    sm_game_t game;
    sm_save_t saved;                       /* the copy being read or written */
    uint32_t raw[(SM_SAVE_LOAD_MAX + 3U) / 4U];   /* a save as it was stored, maybe an older version */
    sm_ap_t aps[POOM_OBSERVER_APS];        /* the routers in view */
    int which[POOM_OBSERVER_APS];
} sm_work_t;
static sm_work_t *s_work;
static ws2812_strip_t s_strip;
static bool s_strip_ok;
static bool s_rainbow_was_running;

/* the radios */
static poom_wifi_observer_t *s_obs;
static uint8_t s_radio = SM_RADIO_NONE;
static uint32_t s_radio_until_ms;
static uint32_t s_radio_retry_ms[3];
static uint8_t s_wifi_focus;           /* the channel the observer is locked to, 0 = hopping */
static uint8_t s_zb_focus;
static bool s_drone;                   /* listening for drone IDs instead of the usual sweep */
static uint8_t s_drone_pass;           /* how many of the drone channels this turn has had */
static uint32_t s_ap_seen[POOM_OBSERVER_APS];
static uint32_t s_sta_seen[POOM_OBSERVER_STATIONS];
static uint32_t s_probe_seen[POOM_OBSERVER_PROBES];
static uint32_t s_zb_packets[POOM_SCANNER_CORE_IEEE802154_CH_COUNT];
static uint32_t s_look_round_ms;

static uint32_t now_ms_(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000LL);
}

static uint32_t id_of_(const uint8_t *addr, int len, uint32_t extra)
{
    return sm_hash(addr, len, s_salt ^ (extra * 0x9E3779B9U));
}

/* ------------------------------------------------------------------ */
/* buttons                                                             */
/* ------------------------------------------------------------------ */

static void button_cb_(const poom_sbus_msg_t *msg, void *user_ctx)
{
    button_event_msg_t ev;
    (void)user_ctx;
    if (!s_active || (msg == NULL) || (msg->len < sizeof(ev)))
    {
        return;
    }
    (void)memcpy(&ev, msg->data, sizeof(ev));
    /* the press itself, so mashing A counts every press; arrows repeat while held */
    static int64_t last_repeat_us;
    bool take = (ev.event == BUTTON_PRESS_DOWN);
    bool held = false;
    if ((ev.event == BUTTON_LONG_PRESS_HOLD) && ((ev.button == BUTTON_UP) || (ev.button == BUTTON_DOWN) ||
                                                 (ev.button == BUTTON_LEFT) || (ev.button == BUTTON_RIGHT)))
    {
        const int64_t t = esp_timer_get_time();
        if ((t - last_repeat_us) > 140000LL)
        {
            last_repeat_us = t;
            take = true;
            held = true;
        }
    }
    if (!take)
    {
        return;
    }
    uint8_t b;
    switch (ev.button)
    {
        case BUTTON_A: b = SM_BTN_A; break;
        case BUTTON_B: b = SM_BTN_B; break;
        case BUTTON_UP: b = SM_BTN_UP; break;
        case BUTTON_DOWN: b = SM_BTN_DOWN; break;
        case BUTTON_LEFT: b = SM_BTN_LEFT; break;
        case BUTTON_RIGHT: b = SM_BTN_RIGHT; break;
        default: return;
    }
    const sm_btn_t press = {now_ms_(), b, held};
    portENTER_CRITICAL(&s_lock);
    const uint8_t next = (uint8_t)((s_btn_head + 1U) % SM_BTN_ROOM);
    if (next != s_btn_tail)
    {
        s_btn_queue[s_btn_head] = press;
        s_btn_head = next;
    }
    portEXIT_CRITICAL(&s_lock);
}

static bool button_next_(sm_btn_t *b)
{
    bool got = false;
    portENTER_CRITICAL(&s_lock);
    if (s_btn_tail != s_btn_head)
    {
        *b = s_btn_queue[s_btn_tail];
        s_btn_tail = (uint8_t)((s_btn_tail + 1U) % SM_BTN_ROOM);
        got = true;
    }
    portEXIT_CRITICAL(&s_lock);
    return got;
}

/* ------------------------------------------------------------------ */
/* sound: the buzzer waits while a note plays, so notes play on their own task */
/* ------------------------------------------------------------------ */

/* a soft bell. The buzzer driver can't change a note once it has started, so this drives its channel directly */
static void bell_(uint32_t hz, uint32_t ms)
{
    (void)ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, hz);
    for (uint32_t at = 0U; (at < ms) && !s_sound_stop && (uxQueueMessagesWaiting(s_sound_q) == 0U); at += 10U)
    {
        (void)ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (2540U * (uint32_t)sm_bell_fade(at, ms)) / 256U);
        (void)ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
        vTaskDelay(pdMS_TO_TICKS(10U));
    }
    (void)ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0U);
    (void)ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static void sound_task_(void *arg)
{
    (void)arg;
    sm_tone_t t;
    buzzer_init(PIN_NUM_BUZZER);   /* the firmware leaves this to each app: without it there's no sound at all */
    while (!s_sound_stop)
    {
        if (xQueueReceive(s_sound_q, &t, pdMS_TO_TICKS(100U)) != pdTRUE)
        {
            continue;
        }
        const uint32_t ms = (t.ms < 8U) ? 8U : t.ms;
        if (t.freq == 0U)
        {
            vTaskDelay(pdMS_TO_TICKS(ms));
        }
        else if ((t.ms & SM_BELL) != 0U)
        {
            bell_(t.freq, t.ms & 0x7FFFU);
        }
        else
        {
            buzzer_tone(t.freq, ms);
        }
    }
    buzzer_tone(0U, 0U);
    s_sound_task = NULL;
    vTaskDelete(NULL);
}

static void sound_push_(sm_game_t *g)
{
    if (g->tone_cut)
    {
        (void)xQueueReset(s_sound_q);
        g->tone_cut = false;
    }
    for (uint8_t i = 0; i < g->tone_count; ++i)
    {
        (void)xQueueSend(s_sound_q, &g->tones[i], 0);
    }
    g->tone_count = 0U;
}

/* ------------------------------------------------------------------ */
/* lights                                                              */
/* ------------------------------------------------------------------ */

static uint8_t s_led_last[SM_LEDS][3];
static uint8_t s_led_level;   /* LIGHTS in the menu: off, low, medium or high */
static bool s_led_first = true;

static void leds_begin_(void)
{
    s_led_first = true;   /* always send the first frame, also on a second visit */
    s_rainbow_was_running = poom_led_rainbow_deinit();
    s_strip_ok = (ws2812_init(&s_strip, PIN_NUM_WS2812, PIN_NUM_LEDS, false, (10 * 1000 * 1000)) == ESP_OK);
    if (s_strip_ok)
    {
        ws2812_set_brightness(&s_strip, 255U);
        ws2812_clear(&s_strip);
        (void)ws2812_show(&s_strip);
    }
}

static void leds_end_(void)
{
    if (s_strip_ok)
    {
        ws2812_clear(&s_strip);
        (void)ws2812_show(&s_strip);
        ws2812_deinit(&s_strip);
        s_strip_ok = false;
    }
#ifndef APP_NO_BLINK   /* by itself in the GAME SLOT, starting these would blink a light twice */
    poom_led_rainbow_init();
#endif
    if (s_rainbow_was_running)
    {
        (void)poom_led_rainbow_start();
    }
}

static void leds_push_(const sm_game_t *g)
{
    if (!s_strip_ok)
    {
        return;
    }
    const uint32_t level = sm_light_level(g);
    if (!s_led_first && (level == s_led_level) && (memcmp(s_led_last, g->leds, sizeof(s_led_last)) == 0))
    {
        return;
    }
    s_led_first = false;
    s_led_level = (uint8_t)level;
    (void)memcpy(s_led_last, g->leds, sizeof(s_led_last));
    for (int i = 0; (i < SM_LEDS) && (i < PIN_NUM_LEDS); ++i)
    {
        ws2812_set_pixel(&s_strip, i, (uint8_t)((g->leds[i][0] * level) / 255U),
                         (uint8_t)((g->leds[i][1] * level) / 255U), (uint8_t)((g->leds[i][2] * level) / 255U), 0);
    }
    (void)ws2812_show(&s_strip);
}

/* ------------------------------------------------------------------ */
/* the save, in the POOM's flash                                       */
/* ------------------------------------------------------------------ */

static esp_err_t nvs_begin_(nvs_open_mode_t mode, nvs_handle_t *h)
{
    esp_err_t err = nvs_open(SM_NVS_NS, mode, h);
    if (err == ESP_ERR_NVS_NOT_INITIALIZED)
    {
        (void)nvs_flash_init();
        err = nvs_open(SM_NVS_NS, mode, h);
    }
    return err;
}

/* what opening the save came to */
enum { SAVE_NONE = 0, SAVE_OK, SAVE_FROM_BACKUP, SAVE_UNREADABLE };

static bool blob_load_(nvs_handle_t h, const char *key, sm_save_t *out, bool *there)
{
    /* read it as stored: an older version is a different size, and the game brings it up to date */
    void *const raw = s_work->raw;
    size_t len = sizeof(s_work->raw);
    const esp_err_t err = nvs_get_blob(h, key, raw, &len);
    *there = (err != ESP_ERR_NVS_NOT_FOUND);
    if ((err == ESP_OK) && sm_save_load(raw, (uint32_t)len, out))
    {
        return true;
    }
    if (err == ESP_OK)
    {
        /* something's there but it isn't a save this version can read: keep a copy before a new one
           takes its place */
        nvs_handle_t w;
        if (nvs_begin_(NVS_READWRITE, &w) == ESP_OK)
        {
            if (nvs_set_blob(w, SM_NVS_BROKEN, raw, len) == ESP_OK)
            {
                (void)nvs_commit(w);
            }
            nvs_close(w);
        }
    }
    return false;
}

static int save_load_(sm_save_t *out)
{
    nvs_handle_t h;
    if (nvs_begin_(NVS_READONLY, &h) != ESP_OK)
    {
        return SAVE_NONE;   /* nothing saved yet */
    }
    bool there = false, backup_there = false;
    int got = SAVE_NONE;
    if (blob_load_(h, SM_NVS_KEY, out, &there))
    {
        got = SAVE_OK;
    }
    else if (blob_load_(h, SM_NVS_BACKUP, out, &backup_there))
    {
        got = SAVE_FROM_BACKUP;
    }
    else if (there || backup_there)
    {
        got = SAVE_UNREADABLE;
    }
    nvs_close(h);
    return got;
}

static bool save_write_(sm_save_t *s, const char *key)
{
    nvs_handle_t h;
    esp_err_t err = nvs_begin_(NVS_READWRITE, &h);
    if (err != ESP_OK)
    {
        ESP_LOGW(SM_TAG, "save: can't open flash (%s)", esp_err_to_name(err));
        return false;
    }
    sm_save_seal(s);
    err = nvs_set_blob(h, key, s, sizeof(*s));
    if ((err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) && (strcmp(key, SM_NVS_KEY) == 0))
    {
        /* no room: the real save matters more than the copies */
        (void)nvs_erase_key(h, SM_NVS_BROKEN);
        (void)nvs_erase_key(h, SM_NVS_BACKUP);
        (void)nvs_commit(h);
        err = nvs_set_blob(h, key, s, sizeof(*s));
    }
    if (err == ESP_OK)
    {
        err = nvs_commit(h);
    }
    nvs_close(h);
    if (err != ESP_OK)
    {
        ESP_LOGW(SM_TAG, "save failed (%s)", esp_err_to_name(err));
    }
    return err == ESP_OK;
}

/* ------------------------------------------------------------------ */
/* Bluetooth LE: a passive scan, results classified and hashed straight away */
/* ------------------------------------------------------------------ */

static void ble_cb_(const esp_ble_gap_cb_param_t *p)
{
    if (!s_active || (p == NULL) || (p->scan_rst.search_evt != ESP_GAP_SEARCH_INQ_RES_EVT) || (s_sight_q == NULL))
    {
        return;
    }
    size_t len = (size_t)p->scan_rst.adv_data_len + (size_t)p->scan_rst.scan_rsp_len;
    if (len > sizeof(p->scan_rst.ble_adv))
    {
        len = sizeof(p->scan_rst.ble_adv);
    }
    sm_sighting_t s;
    /* bda comes maker-first; only a public address names its maker */
    s.type = sm_classify_ble(p->scan_rst.ble_adv, (int)len, p->scan_rst.bda,
                             p->scan_rst.ble_addr_type == BLE_ADDR_TYPE_PUBLIC);
    s.id = id_of_(p->scan_rst.bda, 6, 1U);
    s.radio = SM_RADIO_BLE;
    s.channel = 0U;
    s.rssi = (int8_t)p->scan_rst.rssi;
    (void)xQueueSend(s_sight_q, &s, 0);
}

static void ble_start_(void)
{
    poom_ble_scan_set_uart_forward_enabled(false);
    poom_ble_scan_set_scan_type(BLE_SCAN_TYPE_PASSIVE);   /* listen only: no scan requests go out */
    poom_ble_scan_register_cb(ble_cb_);
    if (poom_ble_scan_start() != ESP_OK)
    {
        poom_ble_scan_register_cb(NULL);
        s_radio_retry_ms[SM_RADIO_BLE] = now_ms_() + SM_RADIO_RETRY_MS;
        s_radio = SM_RADIO_NONE;
        return;
    }
    s_radio = SM_RADIO_BLE;
}

static void ble_stop_(void)
{
    poom_ble_scan_register_cb(NULL);
    (void)poom_ble_scan_stop();
    vTaskDelay(pdMS_TO_TICKS(30U));
}

/* ------------------------------------------------------------------ */
/* Wi-Fi: the POOM's own observer (promiscuous listening, hopping 2.4 and 5 GHz) */
/* ------------------------------------------------------------------ */

/* Drones: the POOM's observer doesn't look for drone IDs, so at the end of each Wi-Fi turn the game
   listens for them itself for a couple of seconds: on channel 6, where most send it, and on one other
   channel, a different one each turn. The sweep can't simply
   carry on after that, so the turn ends there, or Wi-Fi starts afresh. */
static void drone_cb_(void *buf, wifi_promiscuous_pkt_type_t type)
{
    const wifi_promiscuous_pkt_t *p = (const wifi_promiscuous_pkt_t *)buf;
    if (!s_active || (p == NULL) || (type != WIFI_PKT_MGMT) || (s_sight_q == NULL) || (p->rx_ctrl.rx_state != 0) ||
        (p->rx_ctrl.sig_len < 40U) || !sm_drone_frame(p->payload, (int)p->rx_ctrl.sig_len - 4))
    {
        return;
    }
    const sm_sighting_t s = {id_of_(&p->payload[10], 6, 5U), SM_WHIRLY, SM_RADIO_WIFI, (uint8_t)p->rx_ctrl.channel,
                             (int8_t)p->rx_ctrl.rssi};
    (void)xQueueSend(s_sight_q, &s, 0);
}

static void drone_listen_(uint8_t channel)
{
    if (!s_drone)
    {
        s_drone = (poom_wifi_ctrl_set_promiscuous_rx_cb(drone_cb_) == ESP_OK);
    }
    (void)poom_wifi_ctrl_set_channel(channel);   /* refused in some countries: then it stays on the last one */
}

static void wifi_start_(void)
{
    s_drone = false;
    s_drone_pass = 0U;
    (void)memset(s_ap_seen, 0, sizeof(s_ap_seen));
    (void)memset(s_sta_seen, 0, sizeof(s_sta_seen));
    (void)memset(s_probe_seen, 0, sizeof(s_probe_seen));
    s_wifi_focus = 0U;
    const esp_err_t err = poom_wifi_observer_start(&s_obs);
    if (err != ESP_OK)
    {
        ESP_LOGW(SM_TAG, "wi-fi listen wouldn't start (%s)", esp_err_to_name(err));
        s_obs = NULL;
        s_radio_retry_ms[SM_RADIO_WIFI] = now_ms_() + SM_RADIO_RETRY_MS;
        s_radio = SM_RADIO_NONE;
        return;
    }
    s_radio = SM_RADIO_WIFI;
}

static void wifi_stop_(void)
{
    s_drone = false;
    for (int tries = 0; (s_obs != NULL) && (tries < 20); ++tries)
    {
        if (poom_wifi_observer_stop(&s_obs) == ESP_OK)
        {
            s_obs = NULL;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(50U));
    }
    vTaskDelay(pdMS_TO_TICKS(30U));
}

static void sight_(sm_game_t *g, uint32_t id, uint8_t type, uint8_t radio, uint8_t ch, int8_t rssi)
{
    const sm_sighting_t s = {id, type, radio, ch, rssi};
    sm_sight(g, &s);
}

static void wifi_poll_(sm_game_t *g)
{
    if ((s_obs == NULL) || s_drone)
    {
        return;
    }
    poom_wifi_observer_poll(s_obs);
    const poom_observer_model_t *m = poom_wifi_observer_model(s_obs);
    if (m == NULL)
    {
        return;
    }
    /* access points: sorted into creatures with the others in view (for extenders) */
    sm_ap_t *const aps = s_work->aps;
    int *const which = s_work->which;
    int n = 0;
    for (int i = 0; i < (int)POOM_OBSERVER_APS; ++i)
    {
        const poom_observer_ap_t *a = &m->aps[i];
        if (!a->used)
        {
            continue;
        }
        sm_ap_t *o = &aps[n];
        (void)memcpy(o->bssid, a->bssid, 6);
        o->ssid_len = (a->ssid_length > 32U) ? 32U : a->ssid_length;
        (void)memcpy(o->ssid, a->raw_ssid, o->ssid_len);
        o->channel = a->channel;
        o->rssi = a->rssi;
        o->open = (a->security == POOM_OBSERVER_OPEN);
        o->camera = (a->flags & (POOM_OBSERVER_FLOCK_NAME | POOM_OBSERVER_FLOCK_OUI)) != 0U;
        o->pineapple = (a->flags & POOM_OBSERVER_PINE_CONFIRMED) != 0U;
        o->pwnagotchi = (a->flags & POOM_OBSERVER_PWNAGOTCHI) != 0U;
        which[n] = i;
        n++;
    }
    for (int k = 0; k < n; ++k)
    {
        const poom_observer_ap_t *a = &m->aps[which[k]];
        if (a->observations == s_ap_seen[which[k]])
        {
            continue;   /* nothing new heard from it */
        }
        s_ap_seen[which[k]] = a->observations;
        sight_(g, id_of_(a->bssid, 6, 2U), sm_classify_ap(aps, n, k), SM_RADIO_WIFI, a->channel, a->rssi);
    }
    /* gadgets on someone's Wi-Fi, and phones looking for Wi-Fi */
    for (int i = 0; i < (int)POOM_OBSERVER_STATIONS; ++i)
    {
        const poom_observer_station_t *st = &m->stations[i];
        if (!st->used || (st->observations == s_sta_seen[i]))
        {
            continue;
        }
        s_sta_seen[i] = st->observations;
        sight_(g, id_of_(st->mac, 6, 3U), sm_classify_sta(st->mac, st->has_ap), SM_RADIO_WIFI, st->channel, st->rssi);
    }
    for (int i = 0; i < (int)POOM_OBSERVER_PROBES; ++i)
    {
        const poom_observer_probe_t *pr = &m->probes[i];
        if (!pr->used || (pr->count == s_probe_seen[i]))
        {
            continue;
        }
        s_probe_seen[i] = pr->count;
        sight_(g, id_of_(pr->mac, 6, 3U), sm_classify_sta(pr->mac, false), SM_RADIO_WIFI, pr->channel, pr->rssi);
    }
}

/* ------------------------------------------------------------------ */
/* Zigbee / Thread: packets heard per channel (the radio can't name devices, so a busy channel
   is a creature, one per channel each time the game is opened) */
/* ------------------------------------------------------------------ */

static void zb_start_(void)
{
    (void)memset(s_zb_packets, 0, sizeof(s_zb_packets));
    s_zb_focus = 0U;
    if (poom_scanner_core_start_ieee802154(180U) != ESP_OK)
    {
        s_radio_retry_ms[SM_RADIO_ZB] = now_ms_() + SM_RADIO_RETRY_MS;
        s_radio = SM_RADIO_NONE;
        return;
    }
    s_radio = SM_RADIO_ZB;
}

static void zb_stop_(void)
{
    (void)poom_scanner_core_stop();
    vTaskDelay(pdMS_TO_TICKS(30U));
}

static void zb_poll_(sm_game_t *g)
{
    poom_scanner_core_ieee802154_stats_t st;
    if (!poom_scanner_core_get_ieee802154_stats(&st))
    {
        return;
    }
    for (int i = 0; i < (int)POOM_SCANNER_CORE_IEEE802154_CH_COUNT; ++i)
    {
        if (st.packet_count[i] <= s_zb_packets[i])
        {
            s_zb_packets[i] = st.packet_count[i];
            continue;
        }
        s_zb_packets[i] = st.packet_count[i];
        const uint8_t ch = (uint8_t)(POOM_SCANNER_CORE_IEEE802154_CH_MIN + i);
        const uint8_t key[2] = {ch, (uint8_t)(s_plays & 0xFFU)};
        sight_(g, id_of_(key, 2, 4U + (s_plays >> 8)), SM_ZIGGLET, SM_RADIO_ZB, ch, st.rssi_max_dbm[i]);
    }
}

/* ------------------------------------------------------------------ */
/* taking turns on the radios                                          */
/* ------------------------------------------------------------------ */

static void radio_stop_(void)
{
    switch (s_radio)
    {
        case SM_RADIO_WIFI: wifi_stop_(); break;
        case SM_RADIO_BLE: ble_stop_(); break;
        case SM_RADIO_ZB: zb_stop_(); break;
        default: break;
    }
    s_radio = SM_RADIO_NONE;
}

static void radio_start_(uint8_t r)
{
    const uint32_t now = now_ms_();
    switch (r)
    {
        case SM_RADIO_WIFI: wifi_start_(); s_radio_until_ms = now + SM_SLOT_WIFI_MS; break;
        case SM_RADIO_BLE: ble_start_(); s_radio_until_ms = now + SM_SLOT_BLE_MS; break;
        case SM_RADIO_ZB: zb_start_(); s_radio_until_ms = now + SM_SLOT_ZB_MS; break;
        default: break;
    }
}

static uint8_t radio_next_(uint8_t after)
{
    const uint32_t now = now_ms_();
    for (int k = 1; k <= 3; ++k)
    {
        const uint8_t r = (uint8_t)((after + k) % 3U);
        if ((int32_t)(now - s_radio_retry_ms[r]) >= 0)
        {
            return r;
        }
    }
    return SM_RADIO_NONE;
}

static void radio_manage_(sm_game_t *g)
{
    const uint32_t now = now_ms_();
    const uint8_t want = g->focus_radio;
    static uint8_t last = SM_RADIO_ZB;
    static bool looking_round;

    /* in the middle of a catch: stay on this radio. Switching takes a moment, and presses of A would
       pile up while you mash. */
    if (g->radio_hold)
    {
        return;
    }

    if (want != SM_RADIO_NONE)
    {
        /* closing in: keep listening on the target's radio (and channel), with a short look
           round now and then so other creatures still show up */
        if (looking_round)
        {
            if ((int32_t)(now - s_radio_until_ms) < 0)
            {
                return;
            }
            looking_round = false;
        }
        else if ((s_radio == want) && ((int32_t)(now - s_look_round_ms) >= 0))
        {
            s_look_round_ms = now + SM_LOOK_ROUND_EVERY_MS;
            const uint8_t other = radio_next_(want);
            if ((other != SM_RADIO_NONE) && (other != want))
            {
                radio_stop_();
                radio_start_(other);
                s_radio_until_ms = now + 3000U;
                looking_round = true;
                return;
            }
        }
        if (s_radio != want)
        {
            if ((int32_t)(now - s_radio_retry_ms[want]) < 0)
            {
                return;
            }
            radio_stop_();
            radio_start_(want);
            s_look_round_ms = now + SM_LOOK_ROUND_EVERY_MS;
        }
        if ((s_radio == SM_RADIO_WIFI) && (s_obs != NULL) && (s_drone != g->focus_drone))
        {
            if (s_drone)
            {
                radio_stop_();
                radio_start_(want);   /* back to the usual listening */
            }
            else
            {
                drone_listen_((g->focus_channel != 0U) ? g->focus_channel : 6U);
            }
        }
        if (s_drone && (s_wifi_focus != g->focus_channel) && (g->focus_channel != 0U))
        {
            drone_listen_(g->focus_channel);   /* stay on the drone's own channel */
            s_wifi_focus = g->focus_channel;
        }
        if ((s_radio == SM_RADIO_WIFI) && (s_obs != NULL) && !s_drone && (s_wifi_focus != g->focus_channel) && (g->focus_channel != 0U))
        {
            if (poom_wifi_observer_focus(s_obs, g->focus_channel) == ESP_OK)
            {
                s_wifi_focus = g->focus_channel;
            }
        }
        if ((s_radio == SM_RADIO_ZB) && (s_zb_focus != g->focus_channel) && (g->focus_channel != 0U))
        {
            if (poom_scanner_core_ieee802154_set_channel(g->focus_channel) == ESP_OK)
            {
                s_zb_focus = g->focus_channel;
            }
        }
        return;
    }

    looking_round = false;
    if ((s_radio == SM_RADIO_WIFI) && (s_wifi_focus != 0U) && (s_obs != NULL))
    {
        if (poom_wifi_observer_focus(s_obs, 0U) == ESP_OK)
        {
            s_wifi_focus = 0U;   /* back to hopping */
        }
    }
    if ((s_radio == SM_RADIO_WIFI) && (s_obs != NULL) && (s_drone_pass < 2U) && ((int32_t)(now - s_radio_until_ms) >= 0))
    {
        /* the end of Wi-Fi's turn: drone IDs. They go out about once a second, so each channel gets a
           little longer than that */
        static const uint8_t others[] = {149U, 1U, 11U, 44U, 157U, 36U, 165U, 161U, 153U, 48U, 40U};
        static uint8_t turn;
        if (s_drone_pass == 0U)
        {
            drone_listen_(6U);
        }
        else
        {
            drone_listen_(others[turn]);
            turn = (uint8_t)((turn + 1U) % (sizeof(others) / sizeof(others[0])));
        }
        s_radio_until_ms = now + 1150U;
        s_drone_pass++;
        return;
    }
    if ((s_radio == SM_RADIO_NONE) || ((int32_t)(now - s_radio_until_ms) >= 0))
    {
        const uint8_t from = (s_radio != SM_RADIO_NONE) ? s_radio : last;
        const uint8_t next = radio_next_(from);
        if (next == SM_RADIO_NONE)
        {
            return;
        }
        if ((next == s_radio) && !s_drone)
        {
            s_radio_until_ms = now + 3000U;   /* the only radio that works: keep it */
            return;
        }
        radio_stop_();
        radio_start_(next);
        last = next;
    }
}

static void radio_poll_(sm_game_t *g)
{
    if (s_radio == SM_RADIO_WIFI)
    {
        wifi_poll_(g);
    }
    else if (s_radio == SM_RADIO_ZB)
    {
        zb_poll_(g);
    }
    sm_sighting_t s;
    while (xQueueReceive(s_sight_q, &s, 0) == pdTRUE)
    {
        sm_sight(g, &s);
    }
}

/* ------------------------------------------------------------------ */
/* the game task                                                       */
/* ------------------------------------------------------------------ */

/* reads the motion sensor once a tick: how much it's moving (for the still parts of a catch) */
static sm_steady_t s_steady;

static float motion_(sm_game_t *g, bool working)
{
    poom_imu_data_t d;
    if (!working)
    {
        return 0.0f;
    }
    if (!poom_imu_stream_read_data(&d))
    {
        const float m = sm_steady_missed(&s_steady);
        if (s_steady.missed >= SM_STEADY_LOST)
        {
            g->imu_ok = false;   /* it stopped answering: catches go on without it, until it's back */
        }
        return m;
    }
    g->imu_ok = true;
    const float turn[3] = {d.angular_rate_mdps[0] / 1000.0f, d.angular_rate_mdps[1] / 1000.0f, d.angular_rate_mdps[2] / 1000.0f};
    const float m = sm_steady(&s_steady, d.acceleration_mg, turn);
    g->on_table = s_steady.table;
    sm_tilt(g, s_steady.lp);   /* which way is down, for the dot in step 1 of a catch */
    return m;
}

static void game_task_(void *arg)
{
    (void)arg;
    sm_game_t *const g = &s_work->game;
    sm_save_t *const saved = &s_work->saved;
    const int had = save_load_(saved);
    if (had == SAVE_OK)
    {
        (void)save_write_(saved, SM_NVS_BACKUP);   /* it reads fine: keep a copy of it as it is now */
    }
    /* the slow parts first, so the title plays from its very start */
    sm_steady_t fresh_start = {0};
    s_steady = fresh_start;
    const bool imu_ok = poom_imu_stream_try_init();
    leds_begin_();
    sm_init(g, ((had == SAVE_OK) || (had == SAVE_FROM_BACKUP)) ? saved : NULL, esp_random(), now_ms_());
    if ((had == SAVE_FROM_BACKUP) || (had == SAVE_UNREADABLE))
    {
        g->notice_msg = (had == SAVE_FROM_BACKUP) ? "SAVE REPAIRED" : "OLD SAVE LOST";
        g->notice = true;
    }
    if (s_carry_ok)
    {
        sm_carry_in(g, &s_carry);   /* closing and opening again doesn't skip a wait */
    }
    s_salt = g->save.salt;
    s_plays = g->save.plays;
    g->imu_ok = imu_ok;
    uint32_t last_save = 0U;
    bool save_warned = false;
    s_look_round_ms = now_ms_() + SM_LOOK_ROUND_EVERY_MS;

    while (!g->quit)
    {
        sm_btn_t b;
        while (button_next_(&b))
        {
            sm_press(g, b.button, b.at_ms, b.held);
        }
        if (!sm_on_title(g))
        {
            radio_manage_(g);   /* starting a radio takes a moment, which would trip up the title */
        }
        radio_poll_(g);
        g->radio_now = s_radio;
        sm_motion(g, motion_(g, imu_ok));
        sm_tick(g, now_ms_());

        (void)memcpy(poom_arduboy_get_buffer(), g->fb, sizeof(g->fb));
        poom_arduboy_display();
        leds_push_(g);
        sound_push_(g);

        if (g->save_dirty && (g->save_now || ((now_ms_() - last_save) >= SM_SAVE_GAP_MS)))
        {
            g->save_now = false;
            g->save_dirty = false;
            last_save = now_ms_();
            *saved = g->save;
            if (!save_write_(saved, SM_NVS_KEY))
            {
                g->save_dirty = true;   /* try again in a few seconds, and say so once */
                if (!save_warned)
                {
                    save_warned = true;
                    g->notice_msg = "CAN'T SAVE NOW";
                    g->notice = true;
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(SM_TICK_MS));
    }

    /* ---- leaving: save, radios off, lights and sound back as they were ---- */
    s_active = false;
    radio_stop_();
    sm_carry_out(g, &s_carry);
    s_carry_ok = true;
    *saved = g->save;
    (void)save_write_(saved, SM_NVS_KEY);
    s_sound_stop = true;
    for (int i = 0; (i < 30) && (s_sound_task != NULL); ++i)
    {
        vTaskDelay(pdMS_TO_TICKS(20U));
    }
    leds_end_();
    poom_arduboy_clear();
    poom_arduboy_display();
    if (s_buttons_subscribed)
    {
        (void)poom_sbus_unsubscribe_cb("input/button", button_cb_, "menu_sigmon");
        s_buttons_subscribed = false;
    }
    if (s_sight_q != NULL)
    {
        vQueueDelete(s_sight_q);
        s_sight_q = NULL;
    }
    if ((s_sound_q != NULL) && (s_sound_task == NULL))
    {
        vQueueDelete(s_sound_q);
        s_sound_q = NULL;
    }
    heap_caps_free(s_work);   /* nothing uses it any more: the radios, sound and buttons are all stopped */
    s_work = NULL;
    ESP_LOGI(SM_TAG, "left the game");
    s_task = NULL;
    const uint8_t token = 1U;
    (void)poom_sbus_publish(SM_MENU_RESUME, &token, sizeof(token), 0);
    vTaskDelete(NULL);
}

static void give_up_(void)
{
    s_active = false;
    heap_caps_free(s_work);
    s_work = NULL;
    if (s_buttons_subscribed)
    {
        (void)poom_sbus_unsubscribe_cb("input/button", button_cb_, "menu_sigmon");
        s_buttons_subscribed = false;
    }
    const uint8_t token = 1U;
    (void)poom_sbus_publish(SM_MENU_RESUME, &token, sizeof(token), 0);
}

void menu_sigmon_show(void)
{
    if (s_task != NULL)
    {
        return;
    }
    if (s_work == NULL)
    {
        s_work = (sm_work_t *)heap_caps_calloc(1U, sizeof(sm_work_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (s_work == NULL)
        {
            s_work = (sm_work_t *)heap_caps_calloc(1U, sizeof(sm_work_t), MALLOC_CAP_8BIT);
        }
    }
    if (s_sight_q == NULL)
    {
        s_sight_q = xQueueCreate(64, sizeof(sm_sighting_t));
    }
    if (s_sound_q == NULL)
    {
        s_sound_q = xQueueCreate(SM_TONES * 2, sizeof(sm_tone_t));
    }
    if ((s_work == NULL) || (s_sight_q == NULL) || (s_sound_q == NULL))
    {
        ESP_LOGE(SM_TAG, "not enough memory to start");
        give_up_();
        return;
    }
    s_btn_head = 0U;
    s_btn_tail = 0U;
    s_active = true;
    s_sound_stop = false;
    s_radio = SM_RADIO_NONE;
    (void)memset(s_radio_retry_ms, 0, sizeof(s_radio_retry_ms));
    if (!s_buttons_subscribed)
    {
        if (!poom_sbus_subscribe_cb("input/button", button_cb_, "menu_sigmon"))
        {
            give_up_();
            return;
        }
        s_buttons_subscribed = true;
    }
    if ((s_sound_task == NULL) && (xTaskCreate(sound_task_, "sigmon_snd", 2560U, NULL, SM_PRIO, &s_sound_task) != pdPASS))
    {
        s_sound_task = NULL;
    }
    if (xTaskCreate(game_task_, "sigmon", SM_STACK, NULL, SM_PRIO, &s_task) != pdPASS)
    {
        s_task = NULL;
        s_sound_stop = true;
        give_up_();
    }
}
