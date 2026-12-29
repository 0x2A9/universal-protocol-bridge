#ifndef ADAPTER_CORE_INC_PLATFORM_SYSTEM_HPP
#define ADAPTER_CORE_INC_PLATFORM_SYSTEM_HPP

#include <stdint.h>

/* Each device has its own implementation, see devices/ */
class System {
 public:
  /* Clocks, GPIO and tick timer. Call it before any other Init() */
  static void Init(void);
  static void DelayMs(const uint32_t ms);
  static uint32_t NowMs(void);
  static void Reset(void);
};

#endif // ADAPTER_CORE_INC_PLATFORM_SYSTEM_HPP
