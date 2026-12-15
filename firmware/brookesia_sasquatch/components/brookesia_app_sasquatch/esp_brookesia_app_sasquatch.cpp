#include "esp_brookesia_app_sasquatch.hpp"

#include <cmath>
#include <cstring>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "cJSON.h"
#include "wifi_manager.h"
#include "bsp/esp-bsp.h"
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "model_path.h"

#ifdef ESP_UTILS_LOG_TAG
#   undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "SasquatchApp"
#include "esp_lib_utils.h"

#ifndef VOICE_HUB_WS_URL
#define VOICE_HUB_WS_URL "ws://10.0.0.201:8790/ws"
#endif

#ifndef VOICE_HUB_APP_ID
#define VOICE_HUB_APP_ID "sasquatch"
#endif

LV_IMG_DECLARE(img_app_sasquatch);
LV_FONT_DECLARE(font_puhui_20_4);

namespace esp_brookesia::apps {

SasquatchApp *SasquatchApp::_instance = nullptr;

SasquatchApp *SasquatchApp::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new SasquatchApp(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

SasquatchApp::SasquatchApp(bool use_status_bar, bool use_navigation_bar)
    : App("Sasquatch", &img_app_sasquatch, false, use_status_bar, use_navigation_bar)
{
}

SasquatchApp::~SasquatchApp()
{
    stopWorker();
}

void SasquatchApp::postState(VoiceUiState st, const std::string &question, const std::string &answer)
{
    std::lock_guard<std::mutex> lk(ui_mtx_);
    ui_state_ = st;
    if (!question.empty()) ui_question_ = question;
    if (!answer.empty()) ui_answer_ = answer;
    ui_dirty_ = true;
}

void SasquatchApp::postAudioLevel(int level_0_100)
{
    if (level_0_100 < 0) level_0_100 = 0;
    if (level_0_100 > 100) level_0_100 = 100;
    audio_level_.store(level_0_100);
}

void SasquatchApp::triggerManualListen()
{
    manual_trigger_.store(true);
}

void SasquatchApp::buildUi()
{
    lv_obj_t *scr = lv_scr_act();
    root_ = lv_obj_create(scr);
    lv_obj_set_size(root_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(root_, lv_color_hex(0x0B1020), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(root_, 0, 0);
    lv_obj_set_style_radius(root_, 0, 0);
    lv_obj_set_style_pad_all(root_, 0, 0);
    lv_obj_set_scrollbar_mode(root_, LV_SCROLLBAR_MODE_OFF);

    // Tap anywhere on Idle or Answer panel to trigger listening manually as a fallback
    lv_obj_add_event_cb(root_, [](lv_event_t *e) {
        auto *self = static_cast<SasquatchApp *>(lv_event_get_user_data(e));
        if (self) self->triggerManualListen();
    }, LV_EVENT_CLICKED, this);

    // ==================== 1. IDLE PANEL ====================
    idle_panel_ = lv_obj_create(root_);
    lv_obj_set_size(idle_panel_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(idle_panel_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(idle_panel_, 0, 0);
    lv_obj_set_flex_flow(idle_panel_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(idle_panel_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(idle_panel_, 24, 0);
    lv_obj_add_flag(idle_panel_, LV_OBJ_FLAG_EVENT_BUBBLE);

    lv_obj_t *icon = lv_image_create(idle_panel_);
    lv_image_set_src(icon, &img_app_sasquatch);

    lv_obj_t *prompt_lbl = lv_label_create(idle_panel_);
    lv_obj_set_style_text_font(prompt_lbl, &font_puhui_20_4, 0);
    lv_obj_set_style_text_color(prompt_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_align(prompt_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(prompt_lbl, "请说：“你好大脚怪”");

    lv_obj_t *sub_lbl = lv_label_create(idle_panel_);
    lv_obj_set_style_text_font(sub_lbl, &font_puhui_20_4, 0);
    lv_obj_set_style_text_color(sub_lbl, lv_color_hex(0x8CA0C4), 0);
    lv_obj_set_style_text_align(sub_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(sub_lbl, WifiManager::GetInstance().IsConnected()
                                   ? "Wi-Fi 已连接 · 轻点屏幕也可提问"
                                   : "未连网：请连热点 Sasquatch 配网");

    // ==================== 2. LISTENING / THINKING PANEL (Siri Style) ====================
    listen_panel_ = lv_obj_create(root_);
    lv_obj_set_size(listen_panel_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(listen_panel_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(listen_panel_, 0, 0);
    lv_obj_set_scrollbar_mode(listen_panel_, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(listen_panel_, LV_OBJ_FLAG_HIDDEN);

    // Siri glowing outer ring
    siri_ring_outer_ = lv_obj_create(listen_panel_);
    lv_obj_set_size(siri_ring_outer_, 190, 190);
    lv_obj_align(siri_ring_outer_, LV_ALIGN_CENTER, 0, -55);
    lv_obj_set_style_radius(siri_ring_outer_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(siri_ring_outer_, lv_color_hex(0x6C4BFF), 0);
    lv_obj_set_style_bg_opa(siri_ring_outer_, LV_OPA_30, 0);
    lv_obj_set_style_border_width(siri_ring_outer_, 0, 0);

    // Siri middle ring
    siri_ring_mid_ = lv_obj_create(listen_panel_);
    lv_obj_set_size(siri_ring_mid_, 140, 140);
    lv_obj_align(siri_ring_mid_, LV_ALIGN_CENTER, 0, -55);
    lv_obj_set_style_radius(siri_ring_mid_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(siri_ring_mid_, lv_color_hex(0x1BD4FF), 0);
    lv_obj_set_style_bg_opa(siri_ring_mid_, LV_OPA_50, 0);
    lv_obj_set_style_border_width(siri_ring_mid_, 0, 0);

    // Siri inner core
    siri_core_ = lv_obj_create(listen_panel_);
    lv_obj_set_size(siri_core_, 96, 96);
    lv_obj_align(siri_core_, LV_ALIGN_CENTER, 0, -55);
    lv_obj_set_style_radius(siri_core_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(siri_core_, lv_color_hex(0x3CF2C8), 0);
    lv_obj_set_style_bg_opa(siri_core_, LV_OPA_90, 0);
    lv_obj_set_style_border_width(siri_core_, 0, 0);

    // 5 dynamic voice wave bars inside core
    lv_obj_t *bar_box = lv_obj_create(siri_core_);
    lv_obj_set_size(bar_box, 72, 56);
    lv_obj_center(bar_box);
    lv_obj_set_style_bg_opa(bar_box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bar_box, 0, 0);
    lv_obj_set_style_pad_all(bar_box, 0, 0);
    lv_obj_set_flex_flow(bar_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar_box, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < 5; i++) {
        wave_bars_[i] = lv_obj_create(bar_box);
        lv_obj_set_size(wave_bars_[i], 8, 16);
        lv_obj_set_style_radius(wave_bars_[i], 4, 0);
        lv_obj_set_style_bg_color(wave_bars_[i], lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_border_width(wave_bars_[i], 0, 0);
    }

    listen_hint_label_ = lv_label_create(listen_panel_);
    lv_obj_set_style_text_font(listen_hint_label_, &font_puhui_20_4, 0);
    lv_obj_set_style_text_color(listen_hint_label_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(listen_hint_label_, LV_ALIGN_CENTER, 0, 75);
    lv_label_set_text(listen_hint_label_, "我在听，请说...");

    listen_asr_label_ = lv_label_create(listen_panel_);
    lv_obj_set_width(listen_asr_label_, 420);
    lv_label_set_long_mode(listen_asr_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(listen_asr_label_, &font_puhui_20_4, 0);
    lv_obj_set_style_text_color(listen_asr_label_, lv_color_hex(0xA6D8FF), 0);
    lv_obj_set_style_text_align(listen_asr_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(listen_asr_label_, LV_ALIGN_CENTER, 0, 130);
    lv_label_set_text(listen_asr_label_, "");

    // ==================== 3. ANSWER PANEL (Clean Full-Screen Large Text) ====================
    answer_panel_ = lv_obj_create(root_);
    lv_obj_set_size(answer_panel_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(answer_panel_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(answer_panel_, 0, 0);
    lv_obj_set_style_pad_top(answer_panel_, 26, 0);
    lv_obj_set_style_pad_bottom(answer_panel_, 20, 0);
    lv_obj_set_style_pad_left(answer_panel_, 28, 0);
    lv_obj_set_style_pad_right(answer_panel_, 28, 0);
    lv_obj_set_flex_flow(answer_panel_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(answer_panel_, 14, 0);
    lv_obj_add_flag(answer_panel_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(answer_panel_, LV_OBJ_FLAG_EVENT_BUBBLE);

    ans_question_label_ = lv_label_create(answer_panel_);
    lv_obj_set_width(ans_question_label_, LV_PCT(100));
    lv_label_set_long_mode(ans_question_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(ans_question_label_, &font_puhui_20_4, 0);
    lv_obj_set_style_text_color(ans_question_label_, lv_color_hex(0x7CC4FF), 0);
    lv_label_set_text(ans_question_label_, "");

    lv_obj_t *scroll_box = lv_obj_create(answer_panel_);
    lv_obj_set_width(scroll_box, LV_PCT(100));
    lv_obj_set_flex_grow(scroll_box, 1);
    lv_obj_set_style_bg_opa(scroll_box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(scroll_box, 0, 0);
    lv_obj_set_style_pad_all(scroll_box, 0, 0);
    lv_obj_add_flag(scroll_box, LV_OBJ_FLAG_EVENT_BUBBLE);

    ans_body_label_ = lv_label_create(scroll_box);
    lv_obj_set_width(ans_body_label_, LV_PCT(100));
    lv_label_set_long_mode(ans_body_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(ans_body_label_, &font_puhui_20_4, 0);
    lv_obj_set_style_text_color(ans_body_label_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_line_space(ans_body_label_, 8, 0);
    lv_label_set_text(ans_body_label_, "");

    ans_footer_label_ = lv_label_create(answer_panel_);
    lv_obj_set_width(ans_footer_label_, LV_PCT(100));
    lv_obj_set_style_text_font(ans_footer_label_, &font_puhui_20_4, 0);
    lv_obj_set_style_text_color(ans_footer_label_, lv_color_hex(0x6B7D9E), 0);
    lv_obj_set_style_text_align(ans_footer_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ans_footer_label_, "再说“你好大脚怪”或轻点屏幕继续提问");

    ui_timer_ = lv_timer_create([](lv_timer_t *t) {
        auto *self = static_cast<SasquatchApp *>(lv_timer_get_user_data(t));
        if (self) self->refreshUiTimerCb();
    }, 50, this);
}

void SasquatchApp::refreshUiTimerCb()
{
    VoiceUiState st;
    std::string q, a;
    bool dirty = false;
    {
        std::lock_guard<std::mutex> lk(ui_mtx_);
        st = ui_state_;
        if (ui_dirty_) {
            q = ui_question_;
            a = ui_answer_;
            ui_dirty_ = false;
            dirty = true;
        }
    }

    if (dirty) {
        lv_obj_add_flag(idle_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(listen_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(answer_panel_, LV_OBJ_FLAG_HIDDEN);

        if (st == VoiceUiState::IDLE) {
            lv_obj_remove_flag(idle_panel_, LV_OBJ_FLAG_HIDDEN);
        } else if (st == VoiceUiState::LISTENING) {
            lv_obj_remove_flag(listen_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(listen_hint_label_, "我在听，请说...");
            lv_label_set_text(listen_asr_label_, "");
        } else if (st == VoiceUiState::THINKING) {
            lv_obj_remove_flag(listen_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(listen_hint_label_, "大脚怪正在想...");
            lv_label_set_text(listen_asr_label_, q.empty() ? "" : ("“" + q + "”").c_str());
        } else if (st == VoiceUiState::ANSWERING || st == VoiceUiState::ERROR_MSG) {
            lv_obj_remove_flag(answer_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(ans_question_label_, q.empty() ? "" : ("问：" + q).c_str());
            lv_label_set_text(ans_body_label_, a.c_str());
        }
    }

    // Animate Siri rings & voice bars continuously while listening/thinking
    if (st == VoiceUiState::LISTENING || st == VoiceUiState::THINKING) {
        uint32_t ms = (uint32_t)(esp_timer_get_time() / 1000);
        int lvl = (st == VoiceUiState::LISTENING) ? audio_level_.load() : (int)(25 + 15 * sinf(ms * 0.008f));
        int outer_sz = 176 + (lvl * 64) / 100 + (int)(8 * sinf(ms * 0.006f));
        int mid_sz = 132 + (lvl * 38) / 100 + (int)(6 * cosf(ms * 0.009f));
        lv_obj_set_size(siri_ring_outer_, outer_sz, outer_sz);
        lv_obj_set_size(siri_ring_mid_, mid_sz, mid_sz);
        lv_obj_align(siri_ring_outer_, LV_ALIGN_CENTER, 0, -55);
        lv_obj_align(siri_ring_mid_, LV_ALIGN_CENTER, 0, -55);

        const float phase[5] = {0.0f, 1.1f, 2.2f, 3.3f, 4.4f};
        const float weight[5] = {0.6f, 0.9f, 1.1f, 0.9f, 0.6f};
        for (int i = 0; i < 5; i++) {
            float wave = 0.5f + 0.5f * sinf(ms * 0.015f + phase[i]);
            int h = 12 + (int)((lvl * 0.42f * weight[i]) * (0.4f + 0.6f * wave));
            if (h > 50) h = 50;
            lv_obj_set_height(wave_bars_[i], h);
        }
    }
}

void SasquatchApp::ensureAudioInit()
{
    if (mic_dev_ == nullptr) {
        mic_dev_ = bsp_audio_codec_microphone_init();
        if (mic_dev_) {
            esp_codec_dev_sample_info_t fs = {
                .bits_per_sample = 16,
                .channel = 2,
                .channel_mask = 0,
                .sample_rate = 16000,
                .mclk_multiple = 0,
            };
            esp_codec_dev_open(mic_dev_, &fs);
            esp_codec_dev_set_in_gain(mic_dev_, 30.0f);
        }
    }
    if (spk_dev_ == nullptr) {
        spk_dev_ = bsp_audio_codec_speaker_init();
        if (spk_dev_) {
            esp_codec_dev_sample_info_t fs = {
                .bits_per_sample = 16,
                .channel = 2,
                .channel_mask = 0,
                .sample_rate = 16000,
                .mclk_multiple = 0,
            };
            esp_codec_dev_open(spk_dev_, &fs);
            esp_codec_dev_set_out_vol(spk_dev_, 80);
        }
    }
}

void SasquatchApp::playTone(int freq_hz, int duration_ms)
{
    if (!spk_dev_) return;
    const int sr = 16000;
    int samples = (sr * duration_ms) / 1000;
    std::vector<int16_t> buf(samples * 2);
    for (int i = 0; i < samples; i++) {
        float env = 1.0f;
        if (i < 160) env = i / 160.0f;
        if (i > samples - 160) env = (samples - i) / 160.0f;
        int16_t v = (int16_t)(6000.0f * env * sinf(2.0f * 3.1415926f * freq_hz * i / sr));
        buf[i * 2] = v;
        buf[i * 2 + 1] = v;
    }
    esp_codec_dev_write(spk_dev_, buf.data(), buf.size() * sizeof(int16_t));
}

void SasquatchApp::wsEventHandler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    auto *self = static_cast<SasquatchApp *>(handler_args);
    auto *data = static_cast<esp_websocket_event_data_t *>(event_data);
    if (!self || !data) return;

    if (event_id == WEBSOCKET_EVENT_DATA) {
        if (data->op_code == 0x01) {
            self->onWsText(data->data_ptr, data->data_len);
        } else if (data->op_code == 0x02) {
            self->onWsBinary(data->data_ptr, data->data_len);
        }
    } else if (event_id == WEBSOCKET_EVENT_DISCONNECTED || event_id == WEBSOCKET_EVENT_ERROR) {
        self->ws_done_.store(true);
    }
}

void SasquatchApp::onWsText(const char *data, int len)
{
    std::string raw(data, len);
    cJSON *root = cJSON_Parse(raw.c_str());
    if (!root) return;
    cJSON *type = cJSON_GetObjectItem(root, "type");
    if (cJSON_IsString(type)) {
        if (strcmp(type->valuestring, "asr") == 0) {
            cJSON *txt = cJSON_GetObjectItem(root, "text");
            if (cJSON_IsString(txt)) {
                postState(VoiceUiState::THINKING, txt->valuestring, "");
            }
        } else if (strcmp(type->valuestring, "answer") == 0) {
            cJSON *txt = cJSON_GetObjectItem(root, "text");
            if (cJSON_IsString(txt)) {
                postState(VoiceUiState::ANSWERING, "", txt->valuestring);
            }
        } else if (strcmp(type->valuestring, "tts_end") == 0) {
            ws_done_.store(true);
        }
    }
    cJSON_Delete(root);
}

void SasquatchApp::onWsBinary(const char *data, int len)
{
    if (!spk_dev_ || len < 2) return;
    // Server streams 16kHz 16-bit mono PCM; duplicate to stereo for ES8311 I2S
    int mono_samples = len / 2;
    const int16_t *src = reinterpret_cast<const int16_t *>(data);
    spk_stereo_buf_.resize(mono_samples * 2);
    for (int i = 0; i < mono_samples; i++) {
        spk_stereo_buf_[i * 2] = src[i];
        spk_stereo_buf_[i * 2 + 1] = src[i];
    }
    esp_codec_dev_write(spk_dev_, spk_stereo_buf_.data(), spk_stereo_buf_.size() * sizeof(int16_t));
}

bool SasquatchApp::connectWsAndStream(const std::vector<int16_t> &pcm_samples)
{
    ws_done_.store(false);
    esp_websocket_client_config_t ws_cfg = {};
    ws_cfg.uri = VOICE_HUB_WS_URL;
    ws_cfg.buffer_size = 8192;
    ws_cfg.network_timeout_ms = 10000;

    esp_websocket_client_handle_t client = esp_websocket_client_init(&ws_cfg);
    if (!client) return false;
    esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, &SasquatchApp::wsEventHandler, this);
    if (esp_websocket_client_start(client) != ESP_OK) {
        esp_websocket_client_destroy(client);
        return false;
    }

    int wait_ms = 0;
    while (!esp_websocket_client_is_connected(client) && wait_ms < 5000 && running_.load()) {
        vTaskDelay(pdMS_TO_TICKS(50));
        wait_ms += 50;
    }
    if (!esp_websocket_client_is_connected(client)) {
        esp_websocket_client_stop(client);
        esp_websocket_client_destroy(client);
        return false;
    }

    const char *start_json = "{\"type\":\"start\",\"app_id\":\"" VOICE_HUB_APP_ID "\",\"sample_rate\":16000,\"tts_rate\":16000}";
    esp_websocket_client_send_text(client, start_json, strlen(start_json), pdMS_TO_TICKS(3000));

    const uint8_t *raw = reinterpret_cast<const uint8_t *>(pcm_samples.data());
    size_t total_bytes = pcm_samples.size() * sizeof(int16_t);
    const size_t chunk = 4096;
    for (size_t off = 0; off < total_bytes && running_.load(); off += chunk) {
        size_t n = (total_bytes - off > chunk) ? chunk : (total_bytes - off);
        esp_websocket_client_send_bin(client, reinterpret_cast<const char *>(raw + off), n, pdMS_TO_TICKS(3000));
    }

    const char *end_json = "{\"type\":\"end\"}";
    esp_websocket_client_send_text(client, end_json, strlen(end_json), pdMS_TO_TICKS(3000));

    int reply_wait_ms = 0;
    while (!ws_done_.load() && reply_wait_ms < 30000 && running_.load()) {
        vTaskDelay(pdMS_TO_TICKS(50));
        reply_wait_ms += 50;
    }

    esp_websocket_client_stop(client);
    esp_websocket_client_destroy(client);
    return true;
}

void SasquatchApp::workerLoop()
{
    ensureAudioInit();

    // Initialize MultiNet6 Chinese command model for offline "你好大脚怪"
    srmodel_list_t *models = esp_srmodel_init("model");
    char *mn_name = models ? esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_CHINESE) : nullptr;
    esp_mn_iface_t *multinet = mn_name ? esp_mn_handle_from_name(mn_name) : nullptr;
    model_iface_data_t *mn_data = (multinet && mn_name) ? multinet->create(mn_name, 6000) : nullptr;

    int mn_chunk = 512;
    if (multinet && mn_data) {
        esp_mn_commands_clear();
        esp_mn_commands_add(1, "ni hao da jiao guai");
        esp_mn_commands_add(2, "da jiao guai");
        esp_mn_commands_update();
        mn_chunk = multinet->get_samp_chunksize(mn_data);
        ESP_LOGI("SasquatchApp", "MultiNet6 ready (%s), chunk=%d, wake='ni hao da jiao guai'", mn_name, mn_chunk);
    } else {
        ESP_LOGW("SasquatchApp", "MultiNet model unavailable, tap screen to speak");
    }

    std::vector<int16_t> stereo_buf(mn_chunk * 2);
    std::vector<int16_t> mono_buf(mn_chunk);
    std::vector<int16_t> utterance;
    utterance.reserve(16000 * 10);

    while (running_.load()) {
        if (!mic_dev_) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (esp_codec_dev_read(mic_dev_, stereo_buf.data(), stereo_buf.size() * sizeof(int16_t)) != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        for (int i = 0; i < mn_chunk; i++) {
            mono_buf[i] = stereo_buf[i * 2];
        }

        bool triggered = manual_trigger_.exchange(false);
        if (!triggered && multinet && mn_data) {
            esp_mn_state_t mn_state = multinet->detect(mn_data, mono_buf.data());
            if (mn_state == ESP_MN_STATE_DETECTED) {
                esp_mn_results_t *res = multinet->get_results(mn_data);
                ESP_LOGI("SasquatchApp", "Wake phrase detected! cmd=%d prob=%.2f",
                         res ? res->command_id[0] : -1, res ? res->prob[0] : 0.0f);
                triggered = true;
                multinet->clean(mn_data);
            }
        }

        if (!triggered) continue;

        // ==================== TRIGGERED: SIRI LISTENING ====================
        playTone(880, 110);
        postState(VoiceUiState::LISTENING, "", "");
        utterance.clear();

        // Simple energy-based VAD with 1.2s end-of-speech silence detection
        const int max_chunks = (16000 * 10) / mn_chunk;
        const int silence_limit_chunks = (16000 * 12 / 10) / mn_chunk;
        const int min_speech_chunks = (16000 * 5 / 10) / mn_chunk;
        int silent_chunks = 0;
        bool heard_speech = false;

        for (int c = 0; c < max_chunks && running_.load(); c++) {
            if (esp_codec_dev_read(mic_dev_, stereo_buf.data(), stereo_buf.size() * sizeof(int16_t)) != ESP_OK) {
                break;
            }
            int64_t energy = 0;
            for (int i = 0; i < mn_chunk; i++) {
                int16_t s = stereo_buf[i * 2];
                mono_buf[i] = s;
                energy += (int64_t)s * s;
            }
            int rms = (int)sqrtf((float)energy / mn_chunk);
            int level = (rms * 100) / 3500;
            postAudioLevel(level);
            utterance.insert(utterance.end(), mono_buf.begin(), mono_buf.end());

            if (rms > 320) {
                heard_speech = true;
                silent_chunks = 0;
            } else {
                silent_chunks++;
                if (heard_speech && c > min_speech_chunks && silent_chunks >= silence_limit_chunks) {
                    break;
                }
                if (!heard_speech && silent_chunks >= silence_limit_chunks * 3) {
                    break;
                }
            }
        }

        postAudioLevel(0);
        if (!running_.load()) break;

        if (!heard_speech) {
            postState(VoiceUiState::ANSWERING, "", "我没听到声音，再喊一声“你好大脚怪”试试吧！");
            continue;
        }

        // ==================== THINKING & ANSWERING ====================
        playTone(660, 80);
        postState(VoiceUiState::THINKING, "", "");
        bool ok = connectWsAndStream(utterance);
        if (!ok && running_.load()) {
            postState(VoiceUiState::ERROR_MSG, "", "连不上家里语音中枢(10.0.0.201:8790)，请检查Wi-Fi连接。");
        }
        if (multinet && mn_data) {
            multinet->clean(mn_data);
        }
        // Keep answer text on screen and immediately resume wake-word listening!
    }

    if (multinet && mn_data) {
        multinet->destroy(mn_data);
    }
    if (models) {
        esp_srmodel_deinit(models);
    }
    worker_task_ = nullptr;
    vTaskDelete(nullptr);
}

void SasquatchApp::startWorker()
{
    if (running_.exchange(true)) return;
    xTaskCreatePinnedToCore(
        [](void *arg) { static_cast<SasquatchApp *>(arg)->workerLoop(); },
        "sasq_voice",
        8192,
        this,
        5,
        &worker_task_,
        1);
}

void SasquatchApp::stopWorker()
{
    running_.store(false);
    ws_done_.store(true);
    int wait = 0;
    while (worker_task_ != nullptr && wait < 2000) {
        vTaskDelay(pdMS_TO_TICKS(20));
        wait += 20;
    }
}

bool SasquatchApp::run(void)
{
    buildUi();
    postState(VoiceUiState::IDLE, "", "");
    startWorker();
    return true;
}

bool SasquatchApp::back(void)
{
    ESP_UTILS_CHECK_FALSE_RETURN(notifyCoreClosed(), false, "Notify core closed failed");
    return true;
}

bool SasquatchApp::close(void)
{
    stopWorker();
    if (ui_timer_) {
        lv_timer_del(ui_timer_);
        ui_timer_ = nullptr;
    }
    root_ = nullptr;
    return true;
}

bool SasquatchApp::pause(void)
{
    stopWorker();
    return true;
}

bool SasquatchApp::resume(void)
{
    startWorker();
    return true;
}

ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR(systems::base::App, SasquatchApp, "Sasquatch", []() {
    return std::shared_ptr<SasquatchApp>(SasquatchApp::requestInstance(), [](SasquatchApp *p) {});
})

} // namespace esp_brookesia::apps
