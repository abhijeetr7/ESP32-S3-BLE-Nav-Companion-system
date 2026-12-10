/*
 * main.cpp — ESP32-S3 Nav Companion firmware entry point.
 *
 * Module map (docs/ARCHITECTURE.md):
 *   display.cpp        TFT_eSPI + LVGL glue, touch, backlight PWM
 *   ui.cpp             theme, screen manager, event queue, boot/status
 *   ui_nav.cpp         navigation screen (arrow canvas, countdown)
 *   ui_call.cpp        caller ID screen
 *   ui_music.cpp       media control screen
 *   arrows.c/.h        arrow renderer; arrows_geo.c (generated) geometry
 *   companion_ble.cpp  NimBLE GATT server (BLE_PROTOCOL.md profile)
 *   nav_packets.c/.h   protocol codec (shared with the conformance tests)
 *
 * Everything runs in the Arduino loop; BLE writes are marshalled to it
 * through the UI event queue (see ui.h).
 */
#include <Arduino.h>

#include "companion_ble.h"
#include "display.h"
#include "ui.h"

void setup()
{
    Serial.begin(115200);
    delay(50);
    Serial.println();
    Serial.println("=== NavCompanion S3 " NAVC_FW_VERSION " (proto 1) ===");

    navc_display_init();
    navc_ui_init();
    navc_ble_init();

    Serial.println("ready; advertising as \"" "NavCompanion S3" "\"");
}

void loop()
{
    navc_ui_tick();    /* drain BLE events + run LVGL */
    delay(3);          /* keeps the WDT happy; LVGL refreshes at 20 ms */
}
