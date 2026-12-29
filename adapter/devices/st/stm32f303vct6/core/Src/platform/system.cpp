#include "platform/system.hpp"

#include "board.h"

void System::Init(void) {
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
}

void System::DelayMs(const uint32_t ms) {
  HAL_Delay(ms);
}

uint32_t System::NowMs(void) {
  return HAL_GetTick();
}

void System::Reset(void) {
  NVIC_SystemReset();
}
