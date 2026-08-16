#ifndef ADAPTER_CORE_INC_PLATFORM_UART_HPP
#define ADAPTER_CORE_INC_PLATFORM_UART_HPP

#include <stdint.h>

#include "queue.hpp"

struct UartConfig {
  uint32_t baud = 115200; /* keep in sync with the device's Uart::Init() */
  uint8_t data_bits = 8;
  uint8_t stop_bits = 1;
  uint8_t parity = 0; /* 0=None, 1=Even, 2=Odd */
};

/* Each device has its own implementation, see devices/ */
class Uart {
 public:
  explicit Uart(void);
  static Uart *TryInstance(void);

  bool Init(void);
  void StartRx(void);
  bool Reconfigure(const UartConfig &cfg);

  bool Transmit(uint8_t *src, const uint16_t len);
  bool CopyRx(void);
  bool EnqueueRx(const uint8_t *src, const uint16_t len);
  uint16_t DequeueRx(uint8_t *dst, const uint16_t len);

  bool IsNewRxData(void);
  void ClearNewRxDataFlag(void);

 private:
  static constexpr uint16_t kRxTmpBufSize = 8U;
  static inline Uart *instance_ = nullptr;

  bool is_new_rx_data_ = false;

  /* The Rx interrupt callback fires once this is full */
  uint8_t rx_tmp_[kRxTmpBufSize];
  Queue rx_buf_;
};

#endif // ADAPTER_CORE_INC_PLATFORM_UART_HPP
