#ifndef ADAPTER_CORE_INC_APP_HPP
#define ADAPTER_CORE_INC_APP_HPP

class Led;
class DcpHandler;
class PeripheralsController;

/** High-level application logic. Hardware is reached only through the
  * interfaces in core/inc/platform/ 
  */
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
