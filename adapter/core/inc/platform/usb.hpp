#ifndef ADAPTER_CORE_INC_PLATFORM_USB_HPP
#define ADAPTER_CORE_INC_PLATFORM_USB_HPP

#include <stdint.h>

#include "queue.hpp"

/* Platform interface: implemented by each device under devices/ */
class Usb {
 public:
  explicit Usb(void);
  static Usb *TryInstance(void);

  bool Init(void);
  bool IsReady(void) const;

  bool EnqueueTx(const uint8_t *src, const uint16_t len);
  void ProcessTx(void);
  bool EnqueueRx(const uint8_t *src, const uint16_t len);
  uint16_t DequeueRx(uint8_t *dst, const uint16_t len);

 private:
  static inline Usb *instance_ = nullptr;

  Queue rx_buf_;
  Queue tx_buf_;
};

#endif // ADAPTER_CORE_INC_PLATFORM_USB_HPP
