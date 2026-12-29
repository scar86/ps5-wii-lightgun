/* Access to the DolphinBar's four HID interfaces, one per Wiimote slot. */
#ifndef GM_USB_H
#define GM_USB_H

#include <stddef.h>
#include <stdint.h>

#define GM_SLOTS 4
#define GM_VID 0x057E
#define GM_PID 0x0306

typedef struct usb_bar usb_bar_t;

/* Finds and claims the DolphinBar; NULL if it is not there. verbose logs what is scanned. */
usb_bar_t *usb_bar_open(int verbose);

/* Waits up to timeout_ms for a report from any slot: length, 0 on timeout, -1 if the bar is gone. */
int usb_bar_read(usb_bar_t *bar, int *slot, uint8_t *buf, size_t len, int timeout_ms);

/* Sends an output report (first byte is the report id) to a slot; 0 on success. */
int usb_bar_write(usb_bar_t *bar, int slot, const uint8_t *data, size_t len);

/* Releases the device. */
void usb_bar_close(usb_bar_t *bar);

#endif
