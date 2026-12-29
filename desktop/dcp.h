#ifndef DCP_H
#define DCP_H

#include <QByteArray>
#include <QString>
#include <cstdint>

/* Host side of the protocol, see docs/dcp.md.
 * Keep the values in sync with adapter/modules/dcp. */

enum class DcpMessageType : uint8_t {
    Request  = 0x01,
    Response = 0x02,
    Event    = 0x03,
};

enum class DcpPeripheral : uint8_t {
    System = 0x00,
    Uart   = 0x01,
    I2c    = 0x02,
};

enum class DcpMessageId : uint16_t {
    GetCapabilities = 0x0003,
    Configure       = 0x0100,
    GetConfig       = 0x0101,
    Reset           = 0x0104,
    UartWrite       = 0x0200,
    UartRxEvent     = 0x8000,
    HeartbeatEvent  = 0x8001,
    ErrorEvent      = 0x8F00,
};

enum class DcpStatus : uint16_t {
    Ok               = 0,
    UnknownMessage   = 1,
    InvalidParameter = 2,
    InvalidState     = 3,
    NotSupported     = 4,
    Busy             = 5,
    Timeout          = 6,
    BufferFull       = 7,
    Nack             = 8,
    HardwareError    = 9,
    ProtocolError    = 10,
};

enum class DcpParseError {
    CrcFail,
    VersionMismatch,
    UnexpectedMessageType,
    PayloadTooLarge,
};

QString dcpMessageTypeToString(DcpMessageType type);
QString dcpPeripheralToString(DcpPeripheral peripheral);
QString dcpMessageIdToString(DcpMessageId messageId);
QString dcpStatusToString(DcpStatus status);
QString dcpParseErrorToString(DcpParseError err);

constexpr uint8_t kDcpSync1 = 0xA5;
constexpr uint8_t kDcpSync2 = 0x5A;
constexpr uint8_t kDcpVersion = 0x01;
constexpr int kDcpHeaderSize = 14; /* with sync bytes */
constexpr int kDcpCrcSize = 2;
constexpr int kDcpMaxPayload = 256;
/* 6 bytes go to execute_after_us and data_length */
constexpr int kDcpMaxUartWrite = kDcpMaxPayload - 6;

struct DcpFrame {
    DcpMessageType type = DcpMessageType::Request;
    DcpPeripheral peripheral = DcpPeripheral::System;
    uint8_t resourceId = 0;
    DcpMessageId messageId = DcpMessageId::GetCapabilities;
    uint32_t tnxId = 0;
    QByteArray payload;
};

struct DcpUartConfig {
    uint32_t baudRate = 0;
    uint8_t dataBits = 0;
    uint8_t parity = 0;   /* 0=None, 1=Even, 2=Odd */
    uint8_t stopBits = 0; /* 0=One, 1=Two */
};

/* CRC-16/CCITT-FALSE */
uint16_t dcpCrc16(const QByteArray &data);

/* Payload: up to kDcpMaxPayload bytes */
QByteArray dcpEncode(const DcpFrame &frame);

QByteArray dcpEncodeUartConfig(const DcpUartConfig &config);
/* Data: up to kDcpMaxUartWrite bytes */
QByteArray dcpEncodeUartWrite(const QByteArray &data);

/* Return false if the payload is malformed */
bool dcpDecodeUartConfig(const QByteArray &payload, DcpUartConfig &config);
bool dcpDecodeStatus(const QByteArray &payload, DcpStatus &status, QByteArray &rest);
bool dcpDecodeUartWriteResponse(const QByteArray &payload, uint16_t &bytesAccepted);
bool dcpDecodeUartRxEvent(const QByteArray &payload, QByteArray &data);

enum class DcpPopResult {
    None,          /* no complete frame available yet */
    Frame,         /* a valid frame was decoded into `out` */
    ProtocolError, /* a malformed frame was rejected, see `errOut` */
};

/* Parses what the adapter sends: responses and events */
class DcpParser {
public:
    void feed(const QByteArray &data);
    void reset();

    DcpPopResult popFrame(DcpFrame &out, DcpParseError &errOut, QByteArray &rawOut);

private:
    DcpPopResult step(uint8_t b, DcpFrame &out, DcpParseError &errOut);

    QByteArray rx_;
    QByteArray rawFrame_; /* current frame, with sync bytes */
    int payloadSize_ = 0;
};

#endif // DCP_H
