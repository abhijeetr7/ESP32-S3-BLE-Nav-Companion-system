/*
 * companion_ble.h — NimBLE GATT server for the Nav Companion protocol.
 */
#ifndef COMPANION_BLE_H
#define COMPANION_BLE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Init the stack, build the GATT profile of docs/BLE_PROTOCOL.md §2 and
 * start advertising. Call once from setup().
 */
void navc_ble_init(void);

bool navc_ble_is_connected(void);

/* Device -> phone messages (CMD_FROM_DEVICE, §10.2). No-ops (false) when
 * no central is subscribed to the MediaCommand characteristic. */
bool navc_ble_send_media_cmd(uint8_t button);
bool navc_ble_send_call_ctrl(uint8_t action);
bool navc_ble_send_pong(void);

/* Rebuild + notify the DeviceStatus block (§7). Safe to call any time. */
void navc_ble_notify_status(void);

#ifdef __cplusplus
}
#endif

#endif /* COMPANION_BLE_H */
