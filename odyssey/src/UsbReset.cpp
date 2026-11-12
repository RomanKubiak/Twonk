/// @file
/// @brief The picotool reset interface: lets the host reboot the board to BOOTSEL.
///
/// Without this, `picotool load -f` cannot reach a board running this firmware
/// (its own USB is MIDI + vendor bulk, neither of which picotool can ask to
/// reboot), so reflashing would mean reaching for the BOOTSEL button every
/// time. The interface is a zero-endpoint vendor interface identified by
/// subclass 0 / protocol 1, exactly as the SDK's pico_stdio_usb does it, and is
/// registered with TinyUSB as an extra class driver.
#include <cstdint>

#include "hardware/watchdog.h"
#include "pico/bootrom.h"
#include "pico/usb_reset_interface.h"
#include "tusb.h"
#include "device/usbd_pvt.h"

extern "C" {

namespace {

std::uint8_t resetItf = 0;   ///< interface number the host assigned us

void resetInit() {}

void resetReset(std::uint8_t) { resetItf = 0; }

std::uint16_t resetOpen(std::uint8_t, tusb_desc_interface_t const* itf, std::uint16_t maxLen) {
    TU_VERIFY(TUSB_CLASS_VENDOR_SPECIFIC == itf->bInterfaceClass &&
              RESET_INTERFACE_SUBCLASS == itf->bInterfaceSubClass &&
              RESET_INTERFACE_PROTOCOL == itf->bInterfaceProtocol, 0);
    const std::uint16_t len = sizeof(tusb_desc_interface_t);
    TU_VERIFY(maxLen >= len, 0);
    resetItf = itf->bInterfaceNumber;
    return len;
}

bool resetControl(std::uint8_t, std::uint8_t stage, tusb_control_request_t const* request) {
    if (stage != CONTROL_STAGE_SETUP) return true;
    if (request->wIndex != resetItf) return false;
    if (request->bRequest == RESET_REQUEST_BOOTSEL) {
        // mask 0: BOOTSEL keeps both its mass-storage drive and PICOBOOT, so a
        // UF2 copy still works if picotool cannot talk to the board
        reset_usb_boot(0, 0);       // does not return
    }
    if (request->bRequest == RESET_REQUEST_FLASH) {
        watchdog_reboot(0, 0, 100);
        return true;
    }
    return false;
}

bool resetXfer(std::uint8_t, std::uint8_t, xfer_result_t, std::uint32_t) { return true; }

const usbd_class_driver_t resetDriver = {
    .name = "RESET",
    .init = resetInit,
    .deinit = nullptr,
    .reset = resetReset,
    .open = resetOpen,
    .control_xfer_cb = resetControl,
    .xfer_cb = resetXfer,
    .sof = nullptr,
};

}  // namespace

const usbd_class_driver_t* usbd_app_driver_get_cb(std::uint8_t* count) {
    *count = 1;
    return &resetDriver;
}

}  // extern "C"
