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

/* By default HAL keeps bytes with frame, parity or noise errors as if they
 * were fine. Drop the current block and restart instead. */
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
