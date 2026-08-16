#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QDateTime>
#include <QScrollBar>
#include <QTextCursor>
#include <QMessageBox>
#include <QTimer>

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

QString dcpHexByte(uint8_t b)
{
    return QStringLiteral("0x%1").arg(b, 2, 16, QChar('0')).toUpper();
}

// Fields are parsed straight out of the wire bytes (rather than the decoded
// DcpFrame) so the log reflects exactly what was sent/received, including
// frames the parser rejected before it could fill in a DcpFrame.
struct DcpFieldView {
    bool hasVer = false;
    uint8_t ver = 0;
    bool hasCmd = false;
    uint8_t cmd = 0;
    bool hasIface = false;
    uint8_t iface = 0;
    bool hasTxn = false;
    uint8_t txn = 0;
    bool hasLen = false;
    uint16_t len = 0;
    bool hasPayload = false;
    QByteArray payload;
    bool hasCrc = false;
    uint8_t crc = 0;
    uint8_t crcExpected = 0;
    bool crcOk = false;
};

DcpFieldView dcpParseRawFields(const QByteArray &raw)
{
    DcpFieldView v;

    if (raw.size() >= 2) { v.hasVer = true;   v.ver = uint8_t(raw.at(1)); }
    if (raw.size() >= 3) { v.hasCmd = true;   v.cmd = uint8_t(raw.at(2)); }
    if (raw.size() >= 4) { v.hasIface = true; v.iface = uint8_t(raw.at(3)); }
    if (raw.size() >= 5) { v.hasTxn = true;   v.txn = uint8_t(raw.at(4)); }
    if (raw.size() >= 7) {
        v.hasLen = true;
        v.len = uint16_t((uint16_t(uint8_t(raw.at(5))) << 8) | uint8_t(raw.at(6)));
    }

    if (v.hasLen && raw.size() >= 7 + int(v.len) + 1) {
        v.hasPayload = true;
        v.payload = raw.mid(7, v.len);
        v.hasCrc = true;
        v.crc = uint8_t(raw.at(7 + v.len));

        const QByteArray body = raw.mid(1, raw.size() - 2);
        v.crcExpected = dcpCrc8(reinterpret_cast<const uint8_t *>(body.constData()),
                                body.size());
        v.crcOk = (v.crc == v.crcExpected);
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
    connect(ui->brsSave, &QPushButton::clicked,
            this, &MainWindow::saveBaudRate);
    connect(ui->dtsSend, &QPushButton::clicked,
            this, &MainWindow::saveDataBits);
    connect(ui->spsSave, &QPushButton::clicked,
            this, &MainWindow::saveStopBits);

    connect(ui->pbsEven, &QRadioButton::clicked,
            this, &MainWindow::saveParity);
    connect(ui->pbsOdd, &QRadioButton::clicked,
            this, &MainWindow::saveParity);
    connect(ui->pbsNone, &QRadioButton::clicked,
            this, &MainWindow::saveParity);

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

void MainWindow::saveBaudRate()
{
    settings.setValue(KEY_BAUDRATE,
                      ui->brsInput->toPlainText().toInt());
    sendUartCfgFrame();
}

void MainWindow::saveDataBits()
{
    settings.setValue(KEY_DATABITS,
                      ui->dtsInput->toPlainText().toInt());
    sendUartCfgFrame();
}

void MainWindow::saveStopBits()
{
    settings.setValue(KEY_STOPBITS,
                      ui->spsInput->toPlainText().toInt());
    sendUartCfgFrame();
}

void MainWindow::saveParity()
{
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
    uint32_t baud = uint32_t(settings.value(KEY_BAUDRATE).toInt());
    uint8_t dataBits = uint8_t(settings.value(KEY_DATABITS).toInt());
    uint8_t stopBits = uint8_t(settings.value(KEY_STOPBITS).toInt());

    const QString parityStr = settings.value(KEY_PARITY).toString();
    uint8_t parity = 0;
    if (parityStr == PARITY_EVEN)
        parity = 1;
    else if (parityStr == PARITY_ODD)
        parity = 2;

    QByteArray payload;
    payload.append(char(uint8_t(baud >> 24)));
    payload.append(char(uint8_t(baud >> 16)));
    payload.append(char(uint8_t(baud >> 8)));
    payload.append(char(uint8_t(baud)));
    payload.append(char(dataBits));
    payload.append(char(stopBits));
    payload.append(char(parity));

    sendDcpFrame(DcpCmd::SetCfg, DcpInterface::Uart, nextTxnId(), payload);
}

void MainWindow::reconnect()
{
    if (serial.isOpen())
        serial.close();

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
}

void MainWindow::onSerialDataReady()
{
    lastRxTimer.restart();
    dcpParser.feed(serial.readAll());

    DcpFrame frame;
    DcpError err;
    DcpPopResult r;
    QByteArray raw;
    while ((r = dcpParser.popFrame(frame, err, raw)) != DcpPopResult::None) {
        if (r == DcpPopResult::ProtocolError) {
            qWarning() << "DCP protocol error:" << dcpErrorToString(err);
            logDcpFrame(false, raw, true, err);
            continue;
        }

        logDcpFrame(false, raw);
        handleDcpFrame(frame);
    }
}

void MainWindow::handleDcpFrame(const DcpFrame &frame)
{
    if (frame.txnId == 0) {
        if (frame.cmd == DcpCmd::Data && frame.interface == DcpInterface::Uart)
            appendRx(frame.payload);

        return;
    }

    switch (frame.cmd) {
    case DcpCmd::Data:
        if (frame.interface == DcpInterface::Uart)
            appendRx(frame.payload);
        break;

    case DcpCmd::Err: {
        DcpError code = frame.payload.isEmpty()
                            ? DcpError::MalformedFrame
                            : static_cast<DcpError>(uint8_t(frame.payload.at(0)));
        appendRx(QByteArrayLiteral("ERR ") + dcpErrorToString(code).toUtf8());
        break;
    }

    default:
        break;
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

    sendDcpFrame(DcpCmd::Run, DcpInterface::Uart, nextTxnId(), data);
    appendTx(data);
    ui->smInput->clear();
}

void MainWindow::appendTx(const QByteArray &data)
{
    appendMessage(data, QLatin1StringView{"TX"}, Qt::magenta);
}

void MainWindow::logDcpFrame(bool isTx, const QByteArray &raw,
                             bool isError, DcpError errCode)
{
    DcpLogEntry entry;
    entry.timestamp = QDateTime::currentDateTime();
    entry.isTx = isTx;
    entry.raw = raw;
    entry.isError = isError;
    entry.errCode = errCode;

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
    QTextCharFormat cmdFmt;   cmdFmt.setForeground(QColor(170, 0, 170));
    QTextCharFormat metaFmt;  metaFmt.setForeground(QColor(160, 130, 0));
    QTextCharFormat labelFmt; labelFmt.setForeground(Qt::gray);
    QTextCharFormat hexFmt;   hexFmt.setForeground(QColor(0, 140, 140));
    QTextCharFormat valueFmt; valueFmt.setForeground(Qt::black);
    QTextCharFormat okFmt;    okFmt.setForeground(QColor(0, 150, 0));
    QTextCharFormat errFmt;   errFmt.setForeground(Qt::red);

    const DcpFieldView v = dcpParseRawFields(entry.raw);

    // Summary line: always visible regardless of the hex/parsed toggles.
    cursor.insertText(entry.timestamp.toString("[hh:mm:ss.zzz] "), timeFmt);
    cursor.insertText(entry.isTx ? QStringLiteral(">> TX ") : QStringLiteral("<< RX "),
                      dirFmt);

    if (entry.isError) {
        cursor.insertText(QStringLiteral("PROTOCOL ERROR "), errFmt);
        cursor.insertText(dcpErrorToString(entry.errCode), errFmt);
    } else if (v.hasCmd) {
        cursor.insertText(dcpCmdToString(static_cast<DcpCmd>(v.cmd)), cmdFmt);
    } else {
        cursor.insertText(QStringLiteral("(incomplete frame)"), errFmt);
    }

    if (v.hasIface)
        cursor.insertText(QStringLiteral("  %1")
                              .arg(dcpInterfaceToString(static_cast<DcpInterface>(v.iface))),
                          metaFmt);
    if (v.hasTxn)
        cursor.insertText(QStringLiteral("  txn=%1").arg(v.txn), metaFmt);
    if (v.hasLen)
        cursor.insertText(QStringLiteral("  len=%1").arg(v.len), metaFmt);
    cursor.insertText("\n");

    if (ui->cbDcpHex->isChecked()) {
        cursor.insertText(QStringLiteral("    ") + QStringLiteral("hex:").leftJustified(12),
                          labelFmt);
        cursor.insertText(QString::fromLatin1(entry.raw.toHex(' ').toUpper()), hexFmt);
        cursor.insertText("\n");
    }

    if (ui->cbDcpParsed->isChecked()) {
        auto field = [&](const QString &label, const QString &value,
                         const QTextCharFormat &fmt) {
            cursor.insertText(QStringLiteral("    ") + label.leftJustified(12), labelFmt);
            cursor.insertText(value, fmt);
            cursor.insertText("\n");
        };

        field(QStringLiteral("sof:"), dcpHexByte(uint8_t(entry.raw.at(0))), valueFmt);

        if (v.hasVer) {
            QString text = dcpHexByte(v.ver);
            if (v.ver != kDcpVersion)
                text += QStringLiteral(" (expected %1)").arg(dcpHexByte(kDcpVersion));
            field(QStringLiteral("ver:"), text, v.ver == kDcpVersion ? valueFmt : errFmt);
        }
        if (v.hasCmd)
            field(QStringLiteral("cmd:"),
                 QStringLiteral("%1 (%2)").arg(dcpHexByte(v.cmd),
                                               dcpCmdToString(static_cast<DcpCmd>(v.cmd))),
                 valueFmt);
        if (v.hasIface)
            field(QStringLiteral("iface:"),
                 QStringLiteral("%1 (%2)").arg(
                     dcpHexByte(v.iface),
                     dcpInterfaceToString(static_cast<DcpInterface>(v.iface))),
                 valueFmt);
        if (v.hasTxn)
            field(QStringLiteral("txn id:"), QString::number(v.txn), valueFmt);
        if (v.hasLen) {
            QString text = QString::number(v.len);
            const bool tooLarge = v.len > kDcpMaxPayload;
            if (tooLarge)
                text += QStringLiteral(" (exceeds max %1)").arg(kDcpMaxPayload);
            field(QStringLiteral("length:"), text, tooLarge ? errFmt : valueFmt);
        }
        if (v.hasCrc) {
            QString text = dcpHexByte(v.crc);
            text += v.crcOk ? QStringLiteral(" (ok)")
                            : QStringLiteral(" (FAIL, expected %1)").arg(dcpHexByte(v.crcExpected));
            field(QStringLiteral("crc8:"), text, v.crcOk ? okFmt : errFmt);
        }
        if (v.hasPayload)
            field(QStringLiteral("payload:"),
                 v.payload.isEmpty() ? QStringLiteral("(empty)") : dcpPayloadPreview(v.payload),
                 valueFmt);
    }

    cursor.insertText("\n");

    if (atBottom)
        ui->dcpLog->verticalScrollBar()->setValue(
            ui->dcpLog->verticalScrollBar()->maximum());
}

uint8_t MainWindow::nextTxnId()
{
    do {
        txnIdCounter++;
    } while (txnIdCounter == 0);
    return txnIdCounter;
}

void MainWindow::sendDcpFrame(DcpCmd cmd, DcpInterface iface, uint8_t txnId,
                              const QByteArray &payload)
{
    if (!serial.isOpen()) return;

    const QByteArray raw = dcpEncode(cmd, iface, txnId, payload);
    serial.write(raw);
    logDcpFrame(true, raw);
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
