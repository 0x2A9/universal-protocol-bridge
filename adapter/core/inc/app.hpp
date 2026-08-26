#ifndef ADAPTER_CORE_INC_APP_HPP
#define ADAPTER_CORE_INC_APP_HPP

#include <cstdint>

class Led;
class DcpHandler;
class PeripheralsController;

enum class AhtOperation {
  kNone,
  kInit,
  kMeasure,
  kReceive
};

extern volatile bool aht_tx_complete;
extern volatile bool aht_rx_complete;
extern volatile bool aht_i2c_error;

extern volatile AhtOperation aht_operation;
extern volatile uint32_t aht_i2c_error_code;

/* Application logic, the same for every device */
class App {
 public:
  explicit App(Led &led, DcpHandler &dcp, PeripheralsController &peripherals)
      : led_(led), dcp_(dcp), peripherals_(peripherals) {}

  void Init(void);
  void Run(void);

 private:
  Led &led_;
  DcpHandler &dcp_;
  PeripheralsController &peripherals_;
};

#endif // ADAPTER_CORE_INC_APP_HPP
