#ifndef ADAPTER_CORE_INC_CONTROLLERS_PERIPHERALS_CONTROLLER_HPP
#define ADAPTER_CORE_INC_CONTROLLERS_PERIPHERALS_CONTROLLER_HPP

#include <stdint.h>

#include "dcp/payloads/uart/messages.hpp"
#include "platform/uart.hpp"
#include "platform/i2c.hpp"

#ifdef __cplusplus
extern "C" {
#endif


class PeripheralsController {
 public:
  explicit PeripheralsController(Uart &uart, I2c &i2c) 
      : uart_(uart), i2c_(i2c) {}

  bool Init(void);
  void ConfigureUart(const dcp::uart::Config &cfg);
  dcp::uart::Config GetUartConfig(void) const;
  void ResetUart(void);
  uint16_t WriteUart(const uint8_t *data, uint16_t len);
  uint16_t ReadUart(uint8_t *dst, uint16_t cap);
  void ResetSystem(void);

 private:
  Uart &uart_;
  UartConfig uart_cfg_;

  I2c &i2c_;
};

#ifdef __cplusplus
}
#endif

#endif // ADAPTER_CORE_INC_CONTROLLERS_PERIPHERALS_CONTROLLER_HPP
