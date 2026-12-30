#ifndef ADAPTER_MODULES_DCP_UTILS_CRC16_HPP
#define ADAPTER_MODULES_DCP_UTILS_CRC16_HPP

#include <stdint.h>

namespace dcp::utils {

/* CRC-16/CCITT-FALSE. To continue over another buffer, pass the previous
 * result as `seed`. */
uint16_t Crc16Ccitt(const uint8_t *data, uint16_t len, uint16_t seed = 0xFFFF);

} // namespace dcp::utils

#endif // ADAPTER_MODULES_DCP_UTILS_CRC16_HPP
