#include "app.hpp"

#include "controllers/peripherals_controller.hpp"
#include "dcp/dcp_handler.hpp"
#include "platform/led.hpp"
#include "platform/system.hpp"

void App::Init(void) {
  System::Init();

  dcp_.Init();
  peripherals_.Init();
}

void App::Run(void) {
  if (!dcp_.IsReady()) return;

  led_.ResetWarn();
  led_.ToggleInfo();

  DcpHandler::ProcessResult result = dcp_.Process();
  if (result.uart_rx_processed) led_.SetWarn();

  dcp_.Tick(System::NowMs());
}
