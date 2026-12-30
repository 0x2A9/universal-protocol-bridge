#ifndef ADAPTER_CORE_INC_APP_HPP
#define ADAPTER_CORE_INC_APP_HPP

class Led;
class DcpHandler;
class PeripheralsController;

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
