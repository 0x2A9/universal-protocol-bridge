#include "app.hpp"
#include "controllers/peripherals_controller.hpp"
#include "dcp/dcp_sender.hpp"
#include "dcp/dcp_handler.hpp"
#include "platform/led.hpp"
#include "platform/system.hpp"
#include "platform/uart.hpp"
#include "platform/usb.hpp"
#include "platform/i2c.hpp"

Led led;
Usb usb;
I2c i2c;
Uart uart;
PeripheralsController peripherals(uart, i2c);
DcpSender dcp_sender(usb);
DcpHandler dcp_handler(usb, peripherals, dcp_sender);
App app(led, dcp_handler, peripherals);

int main(void) {
  app.Init();

  while (true) {
    app.Run();
    System::DelayMs(100);
  }

  return 0;
}
