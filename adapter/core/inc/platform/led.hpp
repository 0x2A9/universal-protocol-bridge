#ifndef ADAPTER_CORE_INC_PLATFORM_LED_HPP
#define ADAPTER_CORE_INC_PLATFORM_LED_HPP

/* Platform interface: implemented by each device under devices/ */
class Led {
 public:
  void ToggleInfo(void);
  void SetWarn(void);
  void ResetWarn(void);
};

#endif // ADAPTER_CORE_INC_PLATFORM_LED_HPP
