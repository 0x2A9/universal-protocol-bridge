#include <stdio.h>
#include "board.h"
#include "platform/uart.hpp"
#include "platform/usb.hpp"

extern "C" void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
  if (huart->Instance != USART2) return;

  if (Uart *u = Uart::TryInstance()) {
    u->CopyRx();
    u->StartRx();
  }
}

/* Frame/parity/noise errors are non-blocking in HAL_UART_IRQHandler: the
 * corrupted byte is still stored into the Receive_IT buffer and the
 * transfer is left running as if nothing happened unless this callback
 * explicitly aborts it (see stm32f3xx_hal_uart.c's own module docs). Without
 * this override, line noise or a baud/parity mismatch on USART2 gets
 * silently forwarded to the host as if it were real UART data. */
extern "C" void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart) {
  if (huart->Instance != USART2) return;

  if (Uart *u = Uart::TryInstance()) {
    HAL_UART_AbortReceive_IT(huart);
    u->StartRx();
  }
}

extern "C" void BoardUsb_OnRx(const uint8_t* data, uint16_t len) {
  if (Usb *u = Usb::TryInstance()) {
    u->EnqueueRx(data, len);
  }
}
