#include "dcp.h"

#include <QtEndian>

namespace {

template <typename T>
void appendLe(QByteArray &dst, T value)
{
    char buf[sizeof(T)];
    qToLittleEndian(value, buf);
    dst.append(buf, sizeof(T));
}

template <typename T>
T readLe(const QByteArray &src, int offset)
{
    return qFromLittleEndian<T>(src.constData() + offset);
}

} // namespace

QString dcpMessageTypeToString(DcpMessageType type)
{
    switch (type) {
    case DcpMessageType::Request:  return QStringLiteral("REQUEST");
    case DcpMessageType::Response: return QStringLiteral("RESPONSE");
    case DcpMessageType::Event:    return QStringLiteral("EVENT");
    }

    return QStringLiteral("UNKNOWN_TYPE");
}

QString dcpPeripheralToString(DcpPeripheral peripheral)
{
    switch (peripheral) {
    case DcpPeripheral::System: return QStringLiteral("SYSTEM");
    case DcpPeripheral::Uart:   return QStringLiteral("UART");
    case DcpPeripheral::I2c:    return QStringLiteral("I2C");
    }

    return QStringLiteral("UNKNOWN_PERIPHERAL");
}

QString dcpMessageIdToString(DcpMessageId messageId)
{
    switch (messageId) {
    case DcpMessageId::GetCapabilities: return QStringLiteral("GET_CAPABILITIES");
    case DcpMessageId::Configure:       return QStringLiteral("CONFIGURE");
    case DcpMessageId::GetConfig:       return QStringLiteral("GET_CONFIG");
    case DcpMessageId::Reset:           return QStringLiteral("RESET");
    case DcpMessageId::UartWrite:       return QStringLiteral("UART_WRITE");
    case DcpMessageId::UartRxEvent:     return QStringLiteral("UART_RX");
    case DcpMessageId::HeartbeatEvent:  return QStringLiteral("HEARTBEAT");
    case DcpMessageId::ErrorEvent:      return QStringLiteral("ERROR");
    }

    return QStringLiteral("UNKNOWN_MESSAGE_ID");
}

QString dcpStatusToString(DcpStatus status)
{
    switch (status) {
    case DcpStatus::Ok:               return QStringLiteral("OK");
    case DcpStatus::UnknownMessage:   return QStringLiteral("UNKNOWN_MESSAGE");
    case DcpStatus::InvalidParameter: return QStringLiteral("INVALID_PARAMETER");
    case DcpStatus::InvalidState:     return QStringLiteral("INVALID_STATE");
    case DcpStatus::NotSupported:     return QStringLiteral("NOT_SUPPORTED");
    case DcpStatus::Busy:             return QStringLiteral("BUSY");
    case DcpStatus::Timeout:          return QStringLiteral("TIMEOUT");
    case DcpStatus::BufferFull:       return QStringLiteral("BUFFER_FULL");
    case DcpStatus::Nack:             return QStringLiteral("NACK");
    case DcpStatus::HardwareError:    return QStringLiteral("HARDWARE_ERROR");
    case DcpStatus::ProtocolError:    return QStringLiteral("PROTOCOL_ERROR");
    }

    return QStringLiteral("UNKNOWN_STATUS");
}

QString dcpParseErrorToString(DcpParseError err)
{
    switch (err) {
    case DcpParseError::CrcFail:               return QStringLiteral("CRC_FAIL");
    case DcpParseError::VersionMismatch:       return QStringLiteral("VERSION_MISMATCH");
    case DcpParseError::UnexpectedMessageType: return QStringLiteral("UNEXPECTED_MESSAGE_TYPE");
    case DcpParseError::PayloadTooLarge:       return QStringLiteral("PAYLOAD_TOO_LARGE");
    }

    return QStringLiteral("UNKNOWN_ERROR");
}

uint16_t dcpCrc16(const QByteArray &data)
{
    uint16_t crc = 0xFFFF;
    for (char c : data) {
        crc ^= uint16_t(uint8_t(c) << 8);
        for (int i = 0; i < 8; i++)
            crc = (crc & 0x8000) ? uint16_t((crc << 1) ^ 0x1021) : uint16_t(crc << 1);
    }

    return crc;
}

QByteArray dcpEncode(const DcpFrame &frame)
{
    Q_ASSERT(frame.payload.size() <= kDcpMaxPayload);

    QByteArray body;
    body.reserve(kDcpHeaderSize - 2 + frame.payload.size());
    appendLe(body, kDcpVersion);
    appendLe(body, static_cast<uint8_t>(frame.type));
    appendLe(body, static_cast<uint8_t>(frame.peripheral));
    appendLe(body, frame.resourceId);
    appendLe(body, static_cast<uint16_t>(frame.messageId));
    appendLe(body, frame.tnxId);
    appendLe(body, uint16_t(frame.payload.size()));
    body.append(frame.payload);

    QByteArray raw;
    raw.reserve(2 + body.size() + kDcpCrcSize);
    appendLe(raw, kDcpSync1);
    appendLe(raw, kDcpSync2);
    raw.append(body);
    appendLe(raw, dcpCrc16(body));

    return raw;
}

QByteArray dcpEncodeUartConfig(const DcpUartConfig &config)
{
    QByteArray payload;
    appendLe(payload, config.baudRate);
    appendLe(payload, config.dataBits);
    appendLe(payload, config.parity);
    appendLe(payload, config.stopBits);

    return payload;
}

QByteArray dcpEncodeUartWrite(const QByteArray &data)
{
    Q_ASSERT(data.size() <= kDcpMaxUartWrite);

    QByteArray payload;
    appendLe(payload, uint32_t(0)); /* execute_after_us: right away */
    appendLe(payload, uint16_t(data.size()));
    payload.append(data);

    return payload;
}

bool dcpDecodeStatus(const QByteArray &payload, DcpStatus &status, QByteArray &rest)
{
    if (payload.size() < 2) return false;

    status = static_cast<DcpStatus>(readLe<uint16_t>(payload, 0));
    rest = payload.mid(2);

    return true;
}

bool dcpDecodeUartConfig(const QByteArray &payload, DcpUartConfig &config)
{
    if (payload.size() != 7) return false;

    config.baudRate = readLe<uint32_t>(payload, 0);
    config.dataBits = uint8_t(payload.at(4));
    config.parity = uint8_t(payload.at(5));
    config.stopBits = uint8_t(payload.at(6));

    return true;
}

bool dcpDecodeUartWriteResponse(const QByteArray &payload, uint16_t &bytesAccepted)
{
    if (payload.size() != 2) return false;

    bytesAccepted = readLe<uint16_t>(payload, 0);

    return true;
}

bool dcpDecodeUartRxEvent(const QByteArray &payload, QByteArray &data)
{
    /* timestamp_us:u32, data_length:u16, data */
    if (payload.size() < 6) return false;
    if (payload.size() != 6 + int(readLe<uint16_t>(payload, 4))) return false;

    data = payload.mid(6);

    return true;
}

void DcpParser::feed(const QByteArray &data)
{
    rx_.append(data);
}

void DcpParser::reset()
{
    rx_.clear();
    rawFrame_.clear();
}

DcpPopResult DcpParser::step(uint8_t b, DcpFrame &out, DcpParseError &errOut)
{
    if (rawFrame_.isEmpty()) {
        if (b == kDcpSync1) rawFrame_.append(char(b));
        return DcpPopResult::None;
    }

    if (rawFrame_.size() == 1) {
        if (b == kDcpSync2)
            rawFrame_.append(char(b));
        else if (b != kDcpSync1)
            rawFrame_.clear();
        return DcpPopResult::None;
    }

    rawFrame_.append(char(b));
    if (rawFrame_.size() < kDcpHeaderSize) return DcpPopResult::None;

    if (rawFrame_.size() == kDcpHeaderSize) {
        const auto type = static_cast<DcpMessageType>(uint8_t(rawFrame_.at(3)));
        payloadSize_ = readLe<uint16_t>(rawFrame_, 12);

        if (uint8_t(rawFrame_.at(2)) != kDcpVersion) {
            errOut = DcpParseError::VersionMismatch;
            return DcpPopResult::ProtocolError;
        }
        if (type != DcpMessageType::Response && type != DcpMessageType::Event) {
            errOut = DcpParseError::UnexpectedMessageType;
            return DcpPopResult::ProtocolError;
        }
        if (payloadSize_ > kDcpMaxPayload) {
            errOut = DcpParseError::PayloadTooLarge;
            return DcpPopResult::ProtocolError;
        }

        return DcpPopResult::None;
    }

    const int crcOffset = kDcpHeaderSize + payloadSize_;
    if (rawFrame_.size() < crcOffset + kDcpCrcSize) return DcpPopResult::None;

    if (readLe<uint16_t>(rawFrame_, crcOffset) != dcpCrc16(rawFrame_.mid(2, crcOffset - 2))) {
        errOut = DcpParseError::CrcFail;
        return DcpPopResult::ProtocolError;
    }

    out.type = static_cast<DcpMessageType>(uint8_t(rawFrame_.at(3)));
    out.peripheral = static_cast<DcpPeripheral>(uint8_t(rawFrame_.at(4)));
    out.resourceId = uint8_t(rawFrame_.at(5));
    out.messageId = static_cast<DcpMessageId>(readLe<uint16_t>(rawFrame_, 6));
    out.tnxId = readLe<uint32_t>(rawFrame_, 8);
    out.payload = rawFrame_.mid(kDcpHeaderSize, payloadSize_);

    return DcpPopResult::Frame;
}

DcpPopResult DcpParser::popFrame(DcpFrame &out, DcpParseError &errOut, QByteArray &rawOut)
{
    DcpPopResult result = DcpPopResult::None;
    int pos = 0;

    while (pos < rx_.size() && result == DcpPopResult::None)
        result = step(uint8_t(rx_.at(pos++)), out, errOut);

    rx_.remove(0, pos);

    if (result != DcpPopResult::None) {
        rawOut = rawFrame_;
        rawFrame_.clear();
    }

    return result;
}
