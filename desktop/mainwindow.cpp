#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QDateTime>
#include <QScrollBar>
#include <QTextCursor>
#include <QMessageBox>
#include <QTimer>
#include <QtEndian>

#include <cctype>

namespace {

QString dcpPayloadPreview(const QByteArray &payload)
{
    QString out;
    out.reserve(payload.size());
    for (unsigned char c : payload)
        out += QChar(std::isprint(c) ? c : '.');
    return out;
}

QString dcpHex(uint32_t value, int digits)
{
    return QStringLiteral("0x")
           + QStringLiteral("%1").arg(value, digits, 16, QChar('0')).toUpper();
}

// Built from raw bytes, so the log can show rejected frames too
struct DcpFieldView {
    bool hasHeader = false;
    uint8_t ver = 0;
    uint8_t type = 0;
    uint8_t peripheral = 0;
    uint8_t resource = 0;
    uint16_t messageId = 0;
    uint32_t tnxId = 0;
    uint16_t len = 0;
    bool hasPayload = false;
    QByteArray payload; // without status
    bool hasStatus = false;
    DcpStatus status = DcpStatus::Ok;
    uint16_t crc = 0;
    uint16_t crcExpected = 0;
};

DcpFieldView dcpParseRawFields(const QByteArray &raw)
{
    DcpFieldView v;
    if (raw.size() < kDcpHeaderSize)
        return v;

    const char *p = raw.constData();
    v.hasHeader = true;
    v.ver = uint8_t(p[2]);
    v.type = uint8_t(p[3]);
    v.peripheral = uint8_t(p[4]);
    v.resource = uint8_t(p[5]);
    v.messageId = qFromLittleEndian<uint16_t>(p + 6);
    v.tnxId = qFromLittleEndian<uint32_t>(p + 8);
    v.len = qFromLittleEndian<uint16_t>(p + 12);

    const int crcOffset = kDcpHeaderSize + int(v.len);
    if (raw.size() >= crcOffset + kDcpCrcSize) {
        v.hasPayload = true;
        v.payload = raw.mid(kDcpHeaderSize, v.len);
        v.crc = qFromLittleEndian<uint16_t>(p + crcOffset);
        v.crcExpected = dcpCrc16(raw.mid(2, crcOffset - 2));

        if (v.type == uint8_t(DcpMessageType::Response)) {
            const QByteArray payload = v.payload;
            v.hasStatus = dcpDecodeStatus(payload, v.status, v.payload);
        }
    }

    return v;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , settings("UPB", "UPB UI")
{
    ui->setupUi(this);

    connect(ui->dsConnect, &QPushButton::clicked,
            this, &MainWindow::saveDevice);
    connect(ui->uartSave, &QPushButton::clicked,
            this, &MainWindow::saveUartSettings);

    connect(ui->cbTimestamp, &QCheckBox::toggled, this,
            [this](bool v){ settings.setValue(KEY_TIMESTAMP, v); });

    connect(ui->cbHexView, &QCheckBox::toggled, this,
            [this](bool v){ settings.setValue(KEY_HEX, v); });

    connect(&serial, &QSerialPort::readyRead,
            this, &MainWindow::onSerialDataReady);

    connect(&serial, &QSerialPort::errorOccurred,
            this, &MainWindow::onSerialError);

    connect(ui->smSend, &QPushButton::clicked,
            this, &MainWindow::onSendMessage);

    connect(ui->dcpClear, &QPushButton::clicked, this, [this]() {
        dcpEntries.clear();
        ui->dcpLog->clear();
    });

    connect(ui->cbDcpHex, &QCheckBox::toggled, this, [this](bool v) {
        settings.setValue(KEY_DCP_HEX, v);
        rebuildDcpLog();
    });

    connect(ui->cbDcpParsed, &QCheckBox::toggled, this, [this](bool v) {
        settings.setValue(KEY_DCP_PARSED, v);
        rebuildDcpLog();
    });

    connect(this, &MainWindow::connectionStatusChanged,
            this, &MainWindow::updateConnectionStatus);

    heartbeatTimer = new QTimer(this);
    heartbeatTimer->setInterval(DEF_HEARTBEAT_INTERVAL);

    ensureDefaults();
    loadUiFromSettings();

    connect(heartbeatTimer, &QTimer::timeout,
            this, &MainWindow::checkConnectionHealth);
}

MainWindow::~MainWindow()
{
    serial.close();

    delete heartbeatTimer;
    delete ui;
}

void MainWindow::ensureDefaults()
{
    setConnectionState(ConnectionState::Disconnected);

    if (!settings.contains(KEY_DEVICE))
        settings.setValue(KEY_DEVICE, DEF_DEVICE);
    if (!settings.contains(KEY_BAUDRATE))
        settings.setValue(KEY_BAUDRATE, DEF_BAUDRATE);
    if (!settings.contains(KEY_DATABITS))
        settings.setValue(KEY_DATABITS, DEF_DATABITS);
    if (!settings.contains(KEY_STOPBITS))
        settings.setValue(KEY_STOPBITS, DEF_STOPBITS);
    if (!settings.contains(KEY_PARITY))
        settings.setValue(KEY_PARITY, PARITY_NONE);
    if (!settings.contains(KEY_LINE_END))
        settings.setValue(KEY_LINE_END, LINE_LF);

    if (!settings.contains(KEY_TIMESTAMP))
        settings.setValue(KEY_TIMESTAMP, true);
    if (!settings.contains(KEY_HEX))
        settings.setValue(KEY_HEX, false);

    if (!settings.contains(KEY_DCP_HEX))
        settings.setValue(KEY_DCP_HEX, true);
    if (!settings.contains(KEY_DCP_PARSED))
        settings.setValue(KEY_DCP_PARSED, true);
}

void MainWindow::loadUiFromSettings()
{
    ui->dsInput->setPlainText(settings.value(KEY_DEVICE).toString());

    ui->brsInput->setPlainText(
        QString::number(settings.value(KEY_BAUDRATE).toInt()));
    ui->dtsInput->setPlainText(
        QString::number(settings.value(KEY_DATABITS).toInt()));
    ui->spsInput->setPlainText(
        QString::number(settings.value(KEY_STOPBITS).toInt()));

    const QString parity = settings.value(KEY_PARITY).toString();
    ui->pbsEven->setChecked(parity == PARITY_EVEN);
    ui->pbsOdd->setChecked(parity == PARITY_ODD);
    ui->pbsNone->setChecked(parity == PARITY_NONE);

    ui->cbTimestamp->setChecked(settings.value(KEY_TIMESTAMP).toBool());
    ui->cbHexView->setChecked(settings.value(KEY_HEX).toBool());
    ui->cbLineEnding->setCurrentText(
        settings.value(KEY_LINE_END).toString());

    ui->cbDcpHex->setChecked(settings.value(KEY_DCP_HEX).toBool());
    ui->cbDcpParsed->setChecked(settings.value(KEY_DCP_PARSED).toBool());
}

void MainWindow::saveDevice()
{
    const QString dev = ui->dsInput->toPlainText().trimmed();
    settings.setValue(KEY_DEVICE, dev);
    reconnect();
}

void MainWindow::saveUartSettings()
{
    // Settings are loaded from the adapter on connect, so saving offline is useless
    if (!serial.isOpen()) {
        QMessageBox::warning(this, "UART",
                             "Serial port not open");
        return;
    }

    settings.setValue(KEY_BAUDRATE, ui->brsInput->toPlainText().toInt());
    settings.setValue(KEY_DATABITS, ui->dtsInput->toPlainText().toInt());
    settings.setValue(KEY_STOPBITS, ui->spsInput->toPlainText().toInt());

    if (ui->pbsEven->isChecked())
        settings.setValue(KEY_PARITY, PARITY_EVEN);
    else if (ui->pbsOdd->isChecked())
        settings.setValue(KEY_PARITY, PARITY_ODD);
    else
        settings.setValue(KEY_PARITY, PARITY_NONE);

    sendUartCfgFrame();
}

void MainWindow::sendUartCfgFrame()
{
    DcpUartConfig config;
    config.baudRate = uint32_t(settings.value(KEY_BAUDRATE).toInt());
    config.dataBits = uint8_t(settings.value(KEY_DATABITS).toInt());
    // 1 or 2 in the UI, 0 or 1 in the protocol
    config.stopBits = uint8_t(settings.value(KEY_STOPBITS).toInt() - 1);

    const QString parity = settings.value(KEY_PARITY).toString();
    if (parity == PARITY_EVEN)
        config.parity = 1;
    else if (parity == PARITY_ODD)
        config.parity = 2;

    sendDcpRequest(DcpMessageId::Configure, DcpPeripheral::Uart,
                   dcpEncodeUartConfig(config));
}

void MainWindow::requestUartCfg()
{
    sendDcpRequest(DcpMessageId::GetConfig, DcpPeripheral::Uart);
}

// Shows and saves what the adapter really uses
void MainWindow::applyUartCfg(const DcpUartConfig &config)
{
    settings.setValue(KEY_BAUDRATE, int(config.baudRate));
    settings.setValue(KEY_DATABITS, int(config.dataBits));
    settings.setValue(KEY_STOPBITS, int(config.stopBits) + 1);
    settings.setValue(KEY_PARITY, config.parity == 1   ? PARITY_EVEN
                                  : config.parity == 2 ? PARITY_ODD
                                                       : PARITY_NONE);
    loadUiFromSettings();
}

void MainWindow::reconnect()
{
    if (serial.isOpen())
        serial.close();

    dcpParser.reset();
    pendingWrites.clear();

    setConnectionState(ConnectionState::Connecting);

    const QString dev = settings.value(KEY_DEVICE).toString();
    if (dev.isEmpty())
        return;

    serial.setPortName(dev);
    serial.open(QIODevice::ReadWrite);

    if (!serial.isOpen()) {
        setConnectionState(ConnectionState::Error);
        QMessageBox::warning(this, "Error", serial.errorString());
        return;
    }

    setConnectionState(ConnectionState::Connected);
    requestUartCfg();
}

void MainWindow::onSerialDataReady()
{
    dcpParser.feed(serial.readAll());

    DcpFrame frame;
    DcpParseError err;
    DcpPopResult r;
    QByteArray raw;
    while ((r = dcpParser.popFrame(frame, err, raw)) != DcpPopResult::None) {
        if (r == DcpPopResult::ProtocolError) {
            qWarning() << "DCP protocol error:" << dcpParseErrorToString(err);
            logDcpFrame(false, raw, err);
            continue;
        }

        // Random bytes don't count as a live adapter
        lastRxTimer.restart();
        logDcpFrame(false, raw);
        handleDcpFrame(frame);
    }
}

void MainWindow::handleDcpFrame(const DcpFrame &frame)
{
    if (frame.type == DcpMessageType::Response) {
        handleDcpResponse(frame);
        return;
    }

    if (frame.messageId == DcpMessageId::UartRxEvent) {
        QByteArray data;
        if (dcpDecodeUartRxEvent(frame.payload, data))
            appendRx(data);
        else
            appendError(QStringLiteral("malformed UART_RX event"));
    } else if (frame.messageId == DcpMessageId::ErrorEvent) {
        DcpStatus status;
        QByteArray rest;
        if (dcpDecodeStatus(frame.payload, status, rest))
            appendError(dcpStatusToString(status));
    }
}

void MainWindow::handleDcpResponse(const DcpFrame &frame)
{
    const QString messageName = dcpMessageIdToString(frame.messageId);
    const int requested = pendingWrites.take(frame.tnxId);

    DcpStatus status;
    QByteArray payload;
    if (!dcpDecodeStatus(frame.payload, status, payload)) {
        appendError(messageName + QStringLiteral(": malformed response"));
        return;
    }

    if (status != DcpStatus::Ok) {
        appendError(messageName + QStringLiteral(": ") + dcpStatusToString(status));
        // Rejected, so show the settings still in use
        if (frame.messageId == DcpMessageId::Configure)
            requestUartCfg();
        return;
    }

    if (frame.messageId == DcpMessageId::GetConfig) {
        DcpUartConfig config;
        if (dcpDecodeUartConfig(payload, config))
            applyUartCfg(config);
        else
            appendError(messageName + QStringLiteral(": malformed response"));
    } else if (frame.messageId == DcpMessageId::UartWrite) {
        uint16_t accepted = 0;
        if (!dcpDecodeUartWriteResponse(payload, accepted))
            appendError(messageName + QStringLiteral(": malformed response"));
        else if (accepted < requested)
            appendError(QStringLiteral("%1: adapter confirmed %2 of %3 bytes")
                            .arg(messageName).arg(accepted).arg(requested));
    }
}

void MainWindow::appendMessage(const QByteArray &data,
                               QLatin1StringView prefix,
                               const QColor &color)
{
    QTextCursor cursor(ui->messages->document());

    const bool atBottom =
        ui->messages->verticalScrollBar()->value() ==
        ui->messages->verticalScrollBar()->maximum();

    cursor.movePosition(QTextCursor::End);

    QTextCharFormat fmt;
    fmt.setForeground(color);

    QString text = settings.value(KEY_HEX).toBool()
                       ? data.toHex(' ')
                       : QString::fromUtf8(data);
    text = text.trimmed();

    if (settings.value(KEY_TIMESTAMP).toBool()) {
        cursor.insertText(QDateTime::currentDateTime()
                              .toString("[hh:mm:ss.zzz] "), fmt);
    }

    cursor.insertText(QStringLiteral("[") + prefix + "] " + text + "\n",
                      fmt);

    if (atBottom)
        ui->messages->verticalScrollBar()->setValue(
            ui->messages->verticalScrollBar()->maximum());
}

void MainWindow::appendRx(const QByteArray &data)
{
    appendMessage(data, QLatin1StringView{"RX"}, Qt::darkGreen);
}

void MainWindow::appendError(const QString &text)
{
    appendRx(QByteArrayLiteral("ERR ") + text.toUtf8());
}

void MainWindow::onSendMessage()
{
    if (!serial.isOpen()) {
        QMessageBox::warning(this, "UART",
                             "Serial port not open");
        return;
    }

    QByteArray data = ui->smInput->toPlainText().toUtf8();

    const QString lineEnding = ui->cbLineEnding->currentText();
    if (lineEnding == LINE_CRLF)
        data.append("\r\n");
    else
        data.append("\n");

    for (int pos = 0; pos < data.size(); pos += kDcpMaxUartWrite) {
        const QByteArray chunk = data.mid(pos, kDcpMaxUartWrite);
        const uint32_t id = sendDcpRequest(DcpMessageId::UartWrite, DcpPeripheral::Uart,
                                           dcpEncodeUartWrite(chunk));
        pendingWrites.insert(id, int(chunk.size()));
    }
    appendTx(data);
    ui->smInput->clear();
}

void MainWindow::appendTx(const QByteArray &data)
{
    appendMessage(data, QLatin1StringView{"TX"}, Qt::magenta);
}

void MainWindow::logDcpFrame(bool isTx, const QByteArray &raw,
                             std::optional<DcpParseError> error)
{
    DcpLogEntry entry;
    entry.timestamp = QDateTime::currentDateTime();
    entry.isTx = isTx;
    entry.raw = raw;
    entry.error = error;

    dcpEntries.append(entry);
    renderDcpEntry(entry);
}

void MainWindow::rebuildDcpLog()
{
    ui->dcpLog->clear();
    for (const DcpLogEntry &entry : dcpEntries)
        renderDcpEntry(entry);
}

void MainWindow::renderDcpEntry(const DcpLogEntry &entry)
{
    QTextCursor cursor(ui->dcpLog->document());

    const bool atBottom =
        ui->dcpLog->verticalScrollBar()->value() ==
        ui->dcpLog->verticalScrollBar()->maximum();

    cursor.movePosition(QTextCursor::End);

    QTextCharFormat timeFmt;  timeFmt.setForeground(Qt::gray);
    QTextCharFormat dirFmt;   dirFmt.setForeground(entry.isTx ? QColor(30, 144, 255)
                                                               : QColor(0, 170, 60));
    QTextCharFormat msgFmt;   msgFmt.setForeground(QColor(170, 0, 170));
    QTextCharFormat metaFmt;  metaFmt.setForeground(QColor(160, 130, 0));
    QTextCharFormat labelFmt; labelFmt.setForeground(Qt::gray);
    QTextCharFormat hexFmt;   hexFmt.setForeground(QColor(0, 140, 140));
    QTextCharFormat valueFmt; valueFmt.setForeground(Qt::black);
    QTextCharFormat okFmt;    okFmt.setForeground(QColor(0, 150, 0));
    QTextCharFormat errFmt;   errFmt.setForeground(Qt::red);

    const DcpFieldView v = dcpParseRawFields(entry.raw);

    // Always shown, whatever the checkboxes say
    cursor.insertText(entry.timestamp.toString("[hh:mm:ss.zzz] "), timeFmt);
    cursor.insertText(entry.isTx ? QStringLiteral(">> TX ") : QStringLiteral("<< RX "),
                      dirFmt);

    if (entry.error) {
        cursor.insertText(QStringLiteral("PROTOCOL ERROR "), errFmt);
        cursor.insertText(dcpParseErrorToString(*entry.error), errFmt);
    } else {
        cursor.insertText(dcpMessageIdToString(static_cast<DcpMessageId>(v.messageId)), msgFmt);
    }

    if (v.hasStatus)
        cursor.insertText(QStringLiteral("  %1").arg(dcpStatusToString(v.status)),
                          v.status == DcpStatus::Ok ? okFmt : errFmt);
    if (v.hasHeader)
        cursor.insertText(QStringLiteral("  %1  %2  id=%3  len=%4")
                              .arg(dcpMessageTypeToString(static_cast<DcpMessageType>(v.type)),
                                   dcpPeripheralToString(static_cast<DcpPeripheral>(v.peripheral)))
                              .arg(v.tnxId)
                              .arg(v.len),
                          metaFmt);
    cursor.insertText("\n");

    if (ui->cbDcpHex->isChecked()) {
        cursor.insertText(QStringLiteral("    ") + QStringLiteral("hex:").leftJustified(12),
                          labelFmt);
        cursor.insertText(QString::fromLatin1(entry.raw.toHex(' ').toUpper()), hexFmt);
        cursor.insertText("\n");
    }

    if (ui->cbDcpParsed->isChecked() && v.hasHeader) {
        auto field = [&](const QString &label, const QString &value,
                         const QTextCharFormat &fmt) {
            cursor.insertText(QStringLiteral("    ") + label.leftJustified(12), labelFmt);
            cursor.insertText(value, fmt);
            cursor.insertText("\n");
        };

        QString ver = dcpHex(v.ver, 2);
        if (v.ver != kDcpVersion)
            ver += QStringLiteral(" (expected %1)").arg(dcpHex(kDcpVersion, 2));
        field(QStringLiteral("ver:"), ver, v.ver == kDcpVersion ? valueFmt : errFmt);

        field(QStringLiteral("type:"),
              QStringLiteral("%1 (%2)").arg(
                  dcpHex(v.type, 2),
                  dcpMessageTypeToString(static_cast<DcpMessageType>(v.type))),
              valueFmt);
        field(QStringLiteral("peripheral:"),
              QStringLiteral("%1 (%2)").arg(
                  dcpHex(v.peripheral, 2),
                  dcpPeripheralToString(static_cast<DcpPeripheral>(v.peripheral))),
              valueFmt);
        field(QStringLiteral("resource:"), QString::number(v.resource), valueFmt);
        field(QStringLiteral("message id:"),
              QStringLiteral("%1 (%2)").arg(
                  dcpHex(v.messageId, 4),
                  dcpMessageIdToString(static_cast<DcpMessageId>(v.messageId))),
              valueFmt);
        field(QStringLiteral("tnx id:"), QString::number(v.tnxId), valueFmt);

        QString len = QString::number(v.len);
        const bool tooLarge = v.len > kDcpMaxPayload;
        if (tooLarge)
            len += QStringLiteral(" (exceeds max %1)").arg(kDcpMaxPayload);
        field(QStringLiteral("length:"), len, tooLarge ? errFmt : valueFmt);

        if (v.hasStatus)
            field(QStringLiteral("status:"),
                  QStringLiteral("%1 (%2)").arg(uint16_t(v.status)).arg(dcpStatusToString(v.status)),
                  v.status == DcpStatus::Ok ? okFmt : errFmt);

        if (v.hasPayload) {
            field(QStringLiteral("payload:"),
                  v.payload.isEmpty() ? QStringLiteral("(empty)") : dcpPayloadPreview(v.payload),
                  valueFmt);

            const bool crcOk = v.crc == v.crcExpected;
            QString crc = dcpHex(v.crc, 4);
            crc += crcOk ? QStringLiteral(" (ok)")
                         : QStringLiteral(" (FAIL, expected %1)").arg(dcpHex(v.crcExpected, 4));
            field(QStringLiteral("crc16:"), crc, crcOk ? okFmt : errFmt);
        }
    }

    cursor.insertText("\n");

    if (atBottom)
        ui->dcpLog->verticalScrollBar()->setValue(
            ui->dcpLog->verticalScrollBar()->maximum());
}

uint32_t MainWindow::sendDcpRequest(DcpMessageId messageId, DcpPeripheral peripheral,
                                    const QByteArray &payload)
{
    // 0 is reserved for events
    if (++tnxIdCounter == 0) ++tnxIdCounter;

    if (!serial.isOpen()) return tnxIdCounter;

    DcpFrame frame;
    frame.type = DcpMessageType::Request;
    frame.peripheral = peripheral;
    frame.messageId = messageId;
    frame.tnxId = tnxIdCounter;
    frame.payload = payload;

    const QByteArray raw = dcpEncode(frame);
    serial.write(raw);
    logDcpFrame(true, raw);

    return tnxIdCounter;
}

QSerialPort::Parity MainWindow::parityFromString(QStringView p) const
{
    if (p == PARITY_EVEN)
        return QSerialPort::EvenParity;
    if (p == PARITY_ODD)
        return QSerialPort::OddParity;
    return QSerialPort::NoParity;
}

void MainWindow::updateConnectionStatus(ConnectionState state)
{
    ui->adapterStatusLabel->setText(connectionStateText(state));
}

QString MainWindow::connectionStateText(ConnectionState state)
{
    switch (state) {
    case ConnectionState::Connected:
        return "🟢 Connected";
    case ConnectionState::Connecting:
        return "🟡 Connecting...";
    case ConnectionState::Disconnected:
        return "🔴 Disconnected";
    case ConnectionState::Error:
        return "❌ Error";
    default:
        return {};
    }
}

void MainWindow::setConnectionState(ConnectionState state)
{
    if (connectionState.has_value() && connectionState == state)
        return;

    connectionState = state;
    emit connectionStatusChanged(state);

    if (state == ConnectionState::Connected) {
        lastRxTimer.restart();
        heartbeatTimer->start();
    } else {
        heartbeatTimer->stop();
    }
}


void MainWindow::onSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError)
        return;

    qWarning() << serial.errorString();

    if (error == QSerialPort::ResourceError ||
        error == QSerialPort::DeviceNotFoundError ||
        error == QSerialPort::PermissionError)
    {
        serial.close();
        setConnectionState(ConnectionState::Disconnected);
    } else {
        setConnectionState(ConnectionState::Error);
    }
}

void MainWindow::checkConnectionHealth()
{
    if (connectionState != ConnectionState::Connected)
        return;

    if (lastRxTimer.elapsed() > MainWindow::HEARTBEAT_TIMEOUT) {
        qWarning() << "Connection lost (heartbeat timeout)";
        QMessageBox::warning(this, "Error", "Connection lost");
        serial.close();
        setConnectionState(ConnectionState::Disconnected);
    }
}
