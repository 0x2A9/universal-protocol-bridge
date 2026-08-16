#include "platform/uart.hpp"

#include "board.h"

Uart::Uart(void) {
  if (instance_ != nullptr) Error_Handler();

  instance_ = this;
}

Uart *Uart::TryInstance(void) {
  return instance_;
}

bool Uart::Init(void) {
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {};

  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_USART2;
  PeriphClkInit.Usart2ClockSelection = RCC_USART2CLKSOURCE_PCLK1;
  
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }

  MX_USART2_UART_Init();
  StartRx();

  return true;
}

bool Uart::Reconfigure(const UartConfig &cfg) {
  HAL_UART_DeInit(&huart2);

  /* Drop data received with the old settings. The interrupt is off here. */
  rx_buf_.Drop(rx_buf_.Count());
  is_new_rx_data_ = false;

  huart2.Instance = USART2;
  huart2.Init.BaudRate = cfg.baud;

  switch (cfg.data_bits) {
    case 9:  huart2.Init.WordLength = UART_WORDLENGTH_9B; break;
    default: huart2.Init.WordLength = UART_WORDLENGTH_8B; break;
  }

  huart2.Init.StopBits = (cfg.stop_bits >= 2) ? UART_STOPBITS_2 : UART_STOPBITS_1;

  switch (cfg.parity) {
    case 1:  huart2.Init.Parity = UART_PARITY_EVEN; break;
    case 2:  huart2.Init.Parity = UART_PARITY_ODD; break;
    default: huart2.Init.Parity = UART_PARITY_NONE; break;
  }

  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;

  if (HAL_UART_Init(&huart2) != HAL_OK) return false;

  StartRx();

  return true;
}

void Uart::StartRx(void) {
  HAL_UART_Receive_IT(&huart2, rx_tmp_, sizeof(rx_tmp_));
}

bool Uart::Transmit(uint8_t *src, const uint16_t len) {
  return HAL_UART_Transmit(&huart2, src, len, 10) == HAL_OK;
}

bool Uart::CopyRx(void) {
  if (!EnqueueRx(rx_tmp_, sizeof(rx_tmp_))) return false;
  is_new_rx_data_ = true;

  return true;
}

bool Uart::EnqueueRx(const uint8_t *src, const uint16_t len) {
  if (rx_buf_.Free() < len) return false;
  rx_buf_.Push(src, len);

  return true;
}

uint16_t Uart::DequeueRx(uint8_t *dst, const uint16_t len) {
  return rx_buf_.Pop(dst, len);
}

bool Uart::IsNewRxData(void) {
  return is_new_rx_data_;
}
void Uart::ClearNewRxDataFlag(void) {
  is_new_rx_data_ = false;
}
