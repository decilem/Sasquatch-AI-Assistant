#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include "lvgl.h"
#include "esp_brookesia.hpp"
#include "esp_websocket_client.h"
#include "esp_codec_dev.h"

namespace esp_brookesia::apps {

enum class VoiceUiState {
    IDLE,
    LISTENING,
    THINKING,
    ANSWERING,
    ERROR_MSG,
};

class SasquatchApp : public systems::phone::App {
public:
    static SasquatchApp *requestInstance(bool use_status_bar = true, bool use_navigation_bar = true);
    ~SasquatchApp();

    // Called from background audio/ws tasks to schedule thread-safe UI updates
    void postState(VoiceUiState st, const std::string &question = "", const std::string &answer = "");
    void postAudioLevel(int level_0_100);
    void triggerManualListen();

protected:
    bool run(void) override;
    bool back(void) override;
    bool close(void) override;
    bool pause(void) override;
    bool resume(void) override;

private:
    SasquatchApp(bool use_status_bar, bool use_navigation_bar);
    void buildUi();
    void refreshUiTimerCb();
    void startWorker();
    void stopWorker();
    void workerLoop();
    void ensureAudioInit();
    void playTone(int freq_hz, int duration_ms);
    bool connectWsAndStream(const std::vector<int16_t> &pcm_samples);

    static void wsEventHandler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data);
    void onWsText(const char *data, int len);
    void onWsBinary(const char *data, int len);

    static SasquatchApp *_instance;

    // LVGL widgets
    lv_obj_t *root_ = nullptr;
    lv_obj_t *idle_panel_ = nullptr;
    lv_obj_t *listen_panel_ = nullptr;
    lv_obj_t *answer_panel_ = nullptr;

    lv_obj_t *siri_ring_outer_ = nullptr;
    lv_obj_t *siri_ring_mid_ = nullptr;
    lv_obj_t *siri_core_ = nullptr;
    lv_obj_t *wave_bars_[5] = {nullptr};
    lv_obj_t *listen_hint_label_ = nullptr;
    lv_obj_t *listen_asr_label_ = nullptr;

    lv_obj_t *ans_question_label_ = nullptr;
    lv_obj_t *ans_body_label_ = nullptr;
    lv_obj_t *ans_footer_label_ = nullptr;
    lv_timer_t *ui_timer_ = nullptr;

    // Shared UI state (guarded by ui_mtx_)
    std::mutex ui_mtx_;
    bool ui_dirty_ = false;
    VoiceUiState ui_state_ = VoiceUiState::IDLE;
    std::string ui_question_;
    std::string ui_answer_;
    std::atomic<int> audio_level_{0};

    // Worker & Audio
    std::atomic<bool> running_{false};
    std::atomic<bool> manual_trigger_{false};
    std::atomic<bool> ws_done_{false};
    TaskHandle_t worker_task_ = nullptr;
    esp_codec_dev_handle_t mic_dev_ = nullptr;
    esp_codec_dev_handle_t spk_dev_ = nullptr;
    std::string ws_text_accum_;
    std::vector<int16_t> spk_stereo_buf_;
};

} // namespace esp_brookesia::apps
