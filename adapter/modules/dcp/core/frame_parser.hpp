#ifndef ADAPTER_MODULES_DCP_CORE_FRAME_PARSER_HPP
#define ADAPTER_MODULES_DCP_CORE_FRAME_PARSER_HPP

#include <stdint.h>

#include "dcp/core/frame.hpp"
#include "dcp/core/result.hpp"
#include "queue.hpp"

namespace dcp {

class FrameParser {
 public:
  /* Frames of any other type are rejected */
  explicit FrameParser(MessageType accepted_type);

  void Reset(void);

  ParseResult Parse(const uint8_t *data, uint16_t length);

  bool HasFrame(void) const;
  bool PopFrame(Frame &frame);

 private:
  enum class State : uint8_t {
    kSync1,
    kSync2,
    kHeader,
    kPayload,
    kCrc,
  };

  ParseResult ParseByte(uint8_t b);

  MessageType accepted_type_;
  Queue rx_;
  State state_ = State::kSync1;
  Frame frame_;
  uint16_t header_pos_ = 0;
  uint16_t payload_pos_ = 0;
  uint16_t crc_pos_ = 0;
  uint8_t header_buf_[kHeaderSize - 2] {}; /* without sync bytes */
  uint8_t crc_buf_[2] {};
  bool frame_ready_ = false;
};

} // namespace dcp

#endif // ADAPTER_MODULES_DCP_CORE_FRAME_PARSER_HPP
