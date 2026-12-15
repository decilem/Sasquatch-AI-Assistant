"""
Custom patch script for 78/xiaozhi-esp32 v2.6.0 on Waveshare ESP32-S3-Touch-AMOLED-2.16.

Changes applied:
1. Enable full-screen WeChat chat bubble UI (CONFIG_USE_WECHAT_MESSAGE_STYLE=y) with 30px font.
2. Hide center large emoji completely so the entire 480x480 AMOLED screen is reserved for readable text.
3. Single-turn button mode: press once -> listen -> answer -> automatically close audio channel and return to Idle
   (while keeping the last answer visible on screen so kids can keep reading phone numbers / task steps).
4. Enlarge Opus decode & playback queues to absorb Wi-Fi / UDP jitter.

Usage:
    python3 firmware/patch_xiaozhi.py /path/to/xiaozhi-esp32
"""
import pathlib
import sys


def apply_patches(root: pathlib.Path) -> None:
    # 1. Enable WeChat full-screen chat bubble style in board config.json
    cfg_path = root / 'main/boards/waveshare/esp32-s3-touch-amoled-2.16/config.json'
    cfg = cfg_path.read_text('utf-8')
    assert '"CONFIG_USE_WECHAT_MESSAGE_STYLE=n"' in cfg, 'config.json pattern not found'
    cfg = cfg.replace('"CONFIG_USE_WECHAT_MESSAGE_STYLE=n"', '"CONFIG_USE_WECHAT_MESSAGE_STYLE=y"')
    cfg_path.write_text(cfg, 'utf-8')

    # 2. Single-turn mode in application.cc + keep last message visible in Idle
    app_path = root / 'main/application.cc'
    app = app_path.read_text('utf-8')

    old_stop = """                Schedule([this]() {
                    if (GetDeviceState() == kDeviceStateSpeaking) {
                        if (listening_mode_ == kListeningModeManualStop) {
                            SetDeviceState(kDeviceStateIdle);
                        } else {
                            SetDeviceState(kDeviceStateListening);
                        }
                    }
                });"""
    new_stop = """                Schedule([this]() {
                    if (GetDeviceState() == kDeviceStateSpeaking) {
                        if (protocol_ && protocol_->IsAudioChannelOpened()) {
                            protocol_->CloseAudioChannel();
                        }
                        SetDeviceState(kDeviceStateIdle);
                    }
                });"""
    assert old_stop in app, 'old_stop block not found'
    app = app.replace(old_stop, new_stop, 1)

    old_idle_clear = """            if (last_error_message_.empty()) {
                display->SetStatus(Lang::Strings::STANDBY);
                display->ClearChatMessages();  // Clear messages first
                display->SetEmotion(
                    "neutral");  // Then set emotion (wechat mode checks child count)
            }"""
    new_idle_clear = """            if (last_error_message_.empty()) {
                display->SetStatus(Lang::Strings::STANDBY);
                // Keep chat messages visible on screen so the child can read the guide answer
            }"""
    assert old_idle_clear in app, 'old_idle_clear block not found'
    app = app.replace(old_idle_clear, new_idle_clear, 1)
    app_path.write_text(app, 'utf-8')

    # 3. Hide the big center emoji completely in lcd_display.cc
    lcd_path = root / 'main/display/lcd_display.cc'
    lcd = lcd_path.read_text('utf-8')

    old_show_emoji = """    if (emoji_label_ != nullptr) {
        if (emotion_uses_image_) {
            lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (emoji_image_ != nullptr) {
        if (emotion_uses_image_) {
            lv_obj_remove_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);
        }
    }"""
    new_show_emoji = """    if (emoji_label_ != nullptr) {
        lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);
    }
    if (emoji_image_ != nullptr) {
        lv_obj_add_flag(emoji_image_, LV_OBJ_FLAG_HIDDEN);
    }"""
    assert old_show_emoji in lcd, 'old_show_emoji block not found'
    lcd = lcd.replace(old_show_emoji, new_show_emoji, 1)

    old_boot_emoji = """    // Display AI logo while booting
    emoji_label_ = lv_label_create(screen);
    lv_obj_center(emoji_label_);
    lv_obj_set_style_text_font(emoji_label_, large_icon_font, 0);
    lv_obj_set_style_text_color(emoji_label_, lvgl_theme->text_color(), 0);
    lv_label_set_text(emoji_label_, MATERIAL_SYMBOLS_ROBOT_2);"""
    new_boot_emoji = """    // Keep center emoji hidden so full screen is reserved for large chat text
    emoji_label_ = lv_label_create(screen);
    lv_obj_add_flag(emoji_label_, LV_OBJ_FLAG_HIDDEN);"""
    assert old_boot_emoji in lcd, 'old_boot_emoji block not found'
    lcd = lcd.replace(old_boot_emoji, new_boot_emoji, 1)
    lcd_path.write_text(lcd, 'utf-8')

    # 4. Smooth out audio playback jitter by enlarging playback & decode queues
    aud_path = root / 'main/audio/audio_service.h'
    aud = aud_path.read_text('utf-8')
    assert '#define MAX_PLAYBACK_TASKS_IN_QUEUE 2' in aud
    assert '#define MAX_DECODE_PACKETS_IN_QUEUE (1200 / OPUS_FRAME_DURATION_MS)' in aud
    aud = aud.replace('#define MAX_PLAYBACK_TASKS_IN_QUEUE 2', '#define MAX_PLAYBACK_TASKS_IN_QUEUE 4', 1)
    aud = aud.replace(
        '#define MAX_DECODE_PACKETS_IN_QUEUE (1200 / OPUS_FRAME_DURATION_MS)',
        '#define MAX_DECODE_PACKETS_IN_QUEUE (2400 / OPUS_FRAME_DURATION_MS)',
        1,
    )
    aud_path.write_text(aud, 'utf-8')


if __name__ == '__main__':
    target = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path('.')
    apply_patches(target)
    print('ALL_4_PATCHES_APPLIED_OK')
