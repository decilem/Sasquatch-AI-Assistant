#include <ctime>
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_log.h"
#include "wifi_manager.h"
#include "ssid_manager.h"
#include "bsp/esp-bsp.h"
#include "esp_brookesia.hpp"
#ifdef ESP_UTILS_LOG_TAG
#   undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "Main"
#include "esp_lib_utils.h"

using namespace esp_brookesia;
using namespace esp_brookesia::gui;
using namespace esp_brookesia::systems::phone;

static void start_wifi_and_sntp()
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    setenv("TZ", "CST-8", 1);
    tzset();

    auto &wifi = WifiManager::GetInstance();
    WifiManagerConfig cfg;
    cfg.ssid_prefix = "Sasquatch";
    cfg.language = "zh-CN";
    wifi.Initialize(cfg);
    wifi.SetEventCallback([](WifiEvent e, const std::string &) {
        if (e == WifiEvent::Connected) {
            ESP_LOGI("Main", "Wi-Fi connected, syncing SNTP...");
            if (!esp_sntp_enabled()) {
                esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
                esp_sntp_setservername(0, "ntp.aliyun.com");
                esp_sntp_setservername(1, "pool.ntp.org");
                esp_sntp_init();
            }
        }
    });

    if (SsidManager::GetInstance().GetSsidList().empty()) {
        ESP_LOGI("Main", "No saved Wi-Fi found, starting SoftAP Sasquatch");
        wifi.StartConfigAp();
    } else {
        wifi.StartStation();
    }
}

extern "C" void app_main(void)
{
    ESP_UTILS_LOGI("Starting ESP-Brookesia Sasquatch AI Assistant");
    start_wifi_and_sntp();

    ESP_UTILS_CHECK_NULL_EXIT(bsp_display_start(), "Start display failed");
    ESP_UTILS_CHECK_ERROR_EXIT(bsp_display_backlight_on(), "Turn on display backlight failed");

    LvLock::registerCallbacks([](int timeout_ms) {
        esp_err_t ret = bsp_display_lock(timeout_ms);
        ESP_UTILS_CHECK_FALSE_RETURN(ret == ESP_OK, false, "Lock failed (timeout_ms: %d)", timeout_ms);
        return true;
    }, []() {
        bsp_display_unlock();
        return true;
    });

    Phone *phone = new (std::nothrow) Phone();
    ESP_UTILS_CHECK_NULL_EXIT(phone, "Create phone failed");

    {
        LvLockGuard gui_guard;
        ESP_UTILS_CHECK_FALSE_EXIT(phone->begin(), "Begin failed");

        std::vector<systems::base::Manager::RegistryAppInfo> inited_apps;
        ESP_UTILS_CHECK_FALSE_EXIT(phone->initAppFromRegistry(inited_apps), "Init app registry failed");
        ESP_UTILS_CHECK_FALSE_EXIT(phone->installAppFromRegistry(inited_apps), "Install app registry failed");

        lv_timer_create([](lv_timer_t *t) {
            time_t now;
            struct tm timeinfo;
            Phone *p = (Phone *)t->user_data;
            if (!p) return;
            time(&now);
            localtime_r(&now, &timeinfo);
            p->getDisplay().getStatusBar()->setClock(timeinfo.tm_hour, timeinfo.tm_min);
        }, 1000, phone);
    }
}
