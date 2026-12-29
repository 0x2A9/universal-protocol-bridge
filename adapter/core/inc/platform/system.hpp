#ifndef ADAPTER_CORE_INC_PLATFORM_SYSTEM_HPP
#define ADAPTER_CORE_INC_PLATFORM_SYSTEM_HPP

#include <stdint.h>

/* Platform interface: implemented by each device under devices/ */
class System {
 public:
  // Must run before any other platform init. 
  // Includes: clocks, GPIO and tick timer
  static void Init(void);
  static void DelayMs(const uint32_t ms);
  static uint32_t NowMs(void);
  static void Reset(void);
};

#endif // ADAPTER_CORE_INC_PLATFORM_SYSTEM_HPP
