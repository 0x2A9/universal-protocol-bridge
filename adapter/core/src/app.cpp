#include "app.hpp"

#include "board.h"
#include "controllers/peripherals_controller.hpp"
#include "dcp/dcp_handler.hpp"
#include "platform/led.hpp"
#include "platform/system.hpp"


volatile bool aht_tx_complete = false;
volatile bool aht_rx_complete = false;
volatile bool aht_i2c_error = false;



volatile AhtOperation aht_operation = AhtOperation::kNone;
volatile uint32_t aht_i2c_error_code = 0;
namespace {

constexpr uint16_t kAht10Address = 0x38U << 1;
constexpr uint32_t kAht10PowerUpDelayMs = 40;
constexpr uint32_t kAht10InitDelayMs = 10;
constexpr uint32_t kAht10MeasurementDelayMs = 80;
constexpr uint32_t kAht10PeriodMs = 1000;
constexpr uint32_t kAht10RetryDelayMs = 1000;

enum class Aht10State {
  kPowerUp,
  kStartMeasure,
  kMeasureTx,
  kMeasurementWait,
  kReceive,
  kDataReady,
  kError
};

Aht10State aht_state = Aht10State::kPowerUp;

uint8_t aht_init_cmd[3] = {
    0xE1,
    0x08,
    0x00
};

uint8_t aht_measure_cmd[3] = {
    0xAC,
    0x33,
    0x00
};

uint8_t aht_rx[6]{};

uint32_t aht_timestamp = 0;

/* Keep this visible for debugger */
volatile float aht_humidity = 0.0F;

}  // namespace


void TestAht10It()
{
  if (aht_i2c_error) {
    aht_i2c_error = false;
    aht_timestamp = HAL_GetTick();
    aht_state = Aht10State::kError;
  }

  switch (aht_state) {

    case Aht10State::kPowerUp:
      if (HAL_GetTick() >= kAht10PowerUpDelayMs) {
        aht_state = Aht10State::kStartMeasure;
      }
      break;

    case Aht10State::kStartMeasure: {
      /* Preparation before asynch operation */
      aht_tx_complete = false;
      aht_operation = AhtOperation::kMeasure;
      aht_state = Aht10State::kMeasureTx;

      HAL_StatusTypeDef st =
          HAL_I2C_Master_Transmit_IT(
              &hi2c2,
              kAht10Address,
              aht_measure_cmd,
              sizeof(aht_measure_cmd));

      if (st != HAL_OK) {
        aht_timestamp = HAL_GetTick();
        aht_state = Aht10State::kError;
      }
      break;
    }

    case Aht10State::kMeasureTx:
      if (aht_tx_complete) {
        aht_tx_complete = false;

        /* AC 33 00 has now been transmitted */
        aht_timestamp = HAL_GetTick();

        aht_state = Aht10State::kMeasurementWait;
      }
      break;

    case Aht10State::kMeasurementWait:
      if ((HAL_GetTick() - aht_timestamp) >=
          kAht10MeasurementDelayMs) {

        aht_rx_complete = false;
        aht_operation = AhtOperation::kReceive;
        aht_state = Aht10State::kReceive;

        HAL_StatusTypeDef st =
            HAL_I2C_Master_Receive_IT(
                &hi2c2,
                kAht10Address,
                aht_rx,
                sizeof(aht_rx));

        if (st != HAL_OK) {
          aht_timestamp = HAL_GetTick();
          aht_state = Aht10State::kError;
        }
      }
      break;

    case Aht10State::kReceive:
      if (aht_rx_complete) {
        aht_rx_complete = false;

        /* Bit 7: BUSY */
        if ((aht_rx[0] & 0x80U) != 0U) {
          aht_timestamp = HAL_GetTick();
          aht_state = Aht10State::kError;
          break;
        }

        uint32_t raw_humidity =
            ((uint32_t)aht_rx[1] << 12U) |
            ((uint32_t)aht_rx[2] << 4U) |
            ((uint32_t)aht_rx[3] >> 4U);

        aht_humidity =
            ((float)raw_humidity * 100.0F) /
            1048576.0F;

        aht_state = Aht10State::kDataReady;
      }
      break;

    case Aht10State::kDataReady:
      /* aht_timestamp is still the time this measurement started */
      if ((HAL_GetTick() - aht_timestamp) >= kAht10PeriodMs) {
        aht_state = Aht10State::kStartMeasure;
      }
      break;

    case Aht10State::kError:
      if ((HAL_GetTick() - aht_timestamp) >= kAht10RetryDelayMs) {
        aht_state = Aht10State::kStartMeasure;
      }
      break;
  }
}

void App::Init(void) {
  System::Init();

  dcp_.Init();
  peripherals_.Init();
}

void App::Run(void) {
  if (!dcp_.IsReady()) return;

  constexpr uint16_t kAht10Address = 0x38U << 1U;

  volatile HAL_StatusTypeDef status =
    HAL_I2C_IsDeviceReady(
      &hi2c2,
      kAht10Address,
      3,
      100);

  uint8_t sensor_status = 0;

  led_.ResetWarn();
  led_.ToggleInfo();

  TestAht10It();

  DcpHandler::ProcessResult result = dcp_.Process();
  if (result.uart_rx_processed) led_.SetWarn();

  dcp_.Tick(System::NowMs());
}
