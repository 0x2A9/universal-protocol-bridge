#include "platform/usb.hpp"

#include "board.h"
#include "usb_device.h"
#include "usbd_cdc_if.h"

Usb::Usb(void) {
  if (instance_ != nullptr) Error_Handler();

  instance_ = this;
}

Usb *Usb::TryInstance(void) {
  return instance_;
}

bool Usb::Init(void) {
  MX_USB_DEVICE_Init();
  return true;
}

bool Usb::IsReady(void) const {
  return USB_GetDeviceHandle()->dev_state == USBD_STATE_CONFIGURED;
}

bool Usb::EnqueueTx(const uint8_t *src, const uint16_t len) {
  if (tx_buf_.Free() < len) return false;
  tx_buf_.Push(src, len);

  return true;
}

void Usb::ProcessTx(void) {
  if (!IsReady()) return;

  uint16_t avail = tx_buf_.Count();
  if (avail == 0) return;

  uint8_t tmp[64];
  uint16_t n = (avail > sizeof(tmp)) ?
               (uint16_t)sizeof(tmp) :
               avail;

  n = tx_buf_.Peek(tmp, n);
  if (n == 0) return;

  uint8_t st = CDC_Transmit_FS(tmp, n);
  if (st == USBD_OK) {
    tx_buf_.Drop(n); // on failure keep it and retry later
  }
}

bool Usb::EnqueueRx(const uint8_t *src, const uint16_t len) {
  if (rx_buf_.Free() < len) return false;
  rx_buf_.Push(src, len);

  return true;
}

uint16_t Usb::DequeueRx(uint8_t *dst, const uint16_t len) {
  return rx_buf_.Pop(dst, len);
}
