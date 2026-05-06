//
// Created by ben domnick on 5/5/26.
//

#include "BluetoothHandler.h"

#include "MeasurementStore.h"
#include "PdfReport.h"

#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothUuid>
#include <QDebug>
#include <QDesktopServices>
#include <QLowEnergyDescriptor>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QUrl>
#include <QtEndian>

#include <cmath>
#include <iostream>
#include <limits>
#include <unistd.h>

#include "StatusWindow.h"

namespace {

constexpr auto kBpService = QBluetoothUuid::ServiceClassUuid::BloodPressure;
constexpr auto kBpMeasurement = QBluetoothUuid::CharacteristicType::BloodPressureMeasurement;

// IEEE 11073 16-bit SFLOAT: 4-bit signed exponent + 12-bit signed mantissa.
double sfloat(uint16_t raw)
{
    constexpr uint16_t kNaN = 0x07FF;
    constexpr uint16_t kNRes = 0x0800;
    constexpr uint16_t kPosInf = 0x07FE;
    constexpr uint16_t kNegInf = 0x0802;
    constexpr uint16_t kReserved = 0x0801;

    if (raw == kNaN || raw == kNRes || raw == kReserved)
        return std::nan("");
    if (raw == kPosInf) return std::numeric_limits<double>::infinity();
    if (raw == kNegInf) return -std::numeric_limits<double>::infinity();

    int exponent = (raw >> 12) & 0x0F;
    int mantissa = raw & 0x0FFF;
    if (exponent & 0x08) exponent -= 0x10;
    if (mantissa & 0x0800) mantissa -= 0x1000;
    return mantissa * std::pow(10.0, exponent);
}

}

BluetoothHandler::BluetoothHandler(QObject *parent, StatusWindow *statusWindow)
    : QObject(parent)
{
    store = new MeasurementStore(this);
    status_window = statusWindow;
    if (store->open()) {
        qInfo().noquote() << "Storing measurements in" << store->databasePath();
        qInfo().noquote() << "Text log at" << store->textLogPath();
    }
    QTimer::singleShot(0, this, [this]() {
        emit measurementCountChanged(int(store->loadAll().size()));
    });
    localDevice = new QBluetoothLocalDevice(this);
    connect(localDevice, &QBluetoothLocalDevice::pairingFinished,
            this, &BluetoothHandler::onPairingFinished);
    // Qt 6 dropped pairingDisplayPinCode / pairingDisplayConfirmation. On
    // macOS the OS shows its own pairing/PIN dialog when an encrypted
    // attribute is accessed; we just need to read after connecting.

    stdinNotifier = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    stdinNotifier->setEnabled(false);
    connect(stdinNotifier, &QSocketNotifier::activated,
            this, &BluetoothHandler::onStdinReady);
}

void BluetoothHandler::start_discover()
{
    discoveryAgent = new QBluetoothDeviceDiscoveryAgent(this);
    connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered,
            this, &BluetoothHandler::onDeviceDiscovered);
    connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::errorOccurred,
            this, [](QBluetoothDeviceDiscoveryAgent::Error e) {
                qWarning() << "Discovery error:" << e;
            });
    connect(discoveryAgent, &QBluetoothDeviceDiscoveryAgent::finished,
            this, &BluetoothHandler::onDiscoveryFinished);

    qInfo() << "Scanning for BLE devices…";
    emit statusChanged("Scanning for nearby devices…",
                       "Looking for a Bluetooth Low Energy blood-pressure monitor.");
    discoveryAgent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
}

void BluetoothHandler::onDeviceDiscovered(const QBluetoothDeviceInfo &device)
{
    qDebug() << "Found:" << device.name() << '(' << device.address().toString() << ')';

    if (offered) return;
    if (!device.serviceUuids().contains(QBluetoothUuid(kBpService)))
        return;

    offered = true;
    targetDevice = device;
    discoveryAgent->stop();

    const QString name = device.name().isEmpty()
                             ? device.address().toString()
                             : device.name();

    QMessageBox box;
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle("HeartPrint");
    box.setText(QStringLiteral("Connect to %1?").arg(name));
    box.setInformativeText(QStringLiteral(
        "This device advertises a Blood Pressure service.\n"
        "Address: %1").arg(device.address().toString()));
    QPushButton *connectBtn = box.addButton("Connect", QMessageBox::AcceptRole);
    connectBtn->setDefault(true);
    box.addButton("Skip", QMessageBox::RejectRole);
    box.exec();

    if (box.clickedButton() == connectBtn) {
        qInfo() << "Requesting pairing with" << targetDevice.address().toString();
        connecting = true;
        emit statusChanged(QStringLiteral("Pairing with %1…").arg(name),
                           targetDevice.address().toString());
        localDevice->requestPairing(targetDevice.address(),
                                    QBluetoothLocalDevice::AuthorizedPaired);
        QTimer::singleShot(0, this, &BluetoothHandler::connectToTarget);
    } else {
        qInfo() << "Skipping; resuming scan.";
        emit statusChanged("Scanning for nearby devices…",
                           "Skipped " + name + ". Looking for another monitor…");
        offered = false;
        discoveryAgent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    }
}

void BluetoothHandler::onDiscoveryFinished()
{
    qInfo() << "Discovery finished.";
    if (!offered) {
        qInfo() << "No Blood Pressure devices found.";
        emit statusChanged("No blood-pressure devices found.",
                           "Make sure the monitor is powered on and in pairing mode.");
    }
}

void BluetoothHandler::onPairingFinished(const QBluetoothAddress &address,
                                         QBluetoothLocalDevice::Pairing pairing)
{
    if (address != targetDevice.address()) return;
    qInfo() << "Pairing status for" << address.toString() << ":" << pairing;
}

void BluetoothHandler::connectToTarget()
{
    if (controller) return;
    controller = QLowEnergyController::createCentral(targetDevice, this);
    connect(controller, &QLowEnergyController::connected,
            this, &BluetoothHandler::onControllerConnected);
    connect(controller, &QLowEnergyController::disconnected,
            this, &BluetoothHandler::onControllerDisconnected);
    connect(controller, &QLowEnergyController::serviceDiscovered,
            this, &BluetoothHandler::onServiceDiscovered);
    connect(controller, &QLowEnergyController::discoveryFinished,
            this, &BluetoothHandler::onServiceDiscoveryFinished);
    connect(controller, &QLowEnergyController::errorOccurred,
            this, [](QLowEnergyController::Error e) {
                qWarning() << "Controller error:" << e;
            });

    qInfo() << "Connecting to" << targetDevice.name();
    emit statusChanged(QStringLiteral("Connecting to %1…").arg(targetDevice.name()));
    controller->connectToDevice();
}

void BluetoothHandler::onControllerConnected()
{
    qInfo() << "Connected. Discovering services…";
    emit statusChanged("Connected. Discovering services…");
    controller->discoverServices();
}

void BluetoothHandler::onControllerDisconnected()
{
    qInfo() << "Disconnected.";
    emit statusChanged("Disconnected. Generating PDF report…");
    const QString pdf = store->reportPath();
    if (PdfReport::generate(store->loadAll(), pdf)) {
        qInfo().noquote() << "PDF report written to" << pdf;
        emit statusChanged("Report ready.", pdf);
        emit reportReady(pdf);
        status_window->setBusy(false);
        QDesktopServices::openUrl(QUrl::fromLocalFile(pdf));
    } else {
        qWarning().noquote() << "Failed to write PDF report at" << pdf;
        emit statusChanged("Failed to write PDF report.", pdf);
    }
}

void BluetoothHandler::onServiceDiscovered(const QBluetoothUuid &uuid)
{
    qDebug() << "  service:" << uuid.toString();
}

void BluetoothHandler::onServiceDiscoveryFinished()
{
    const QBluetoothUuid bpUuid(kBpService);
    if (!controller->services().contains(bpUuid)) {
        qWarning() << "Blood Pressure service not present after discovery.";
        return;
    }

    bpService = controller->createServiceObject(bpUuid, this);
    if (!bpService) {
        qWarning() << "Failed to create BP service object.";
        return;
    }
    connect(bpService, &QLowEnergyService::stateChanged,
            this, &BluetoothHandler::onBpServiceStateChanged);
    connect(bpService, &QLowEnergyService::characteristicChanged,
            this, &BluetoothHandler::onCharacteristicChanged);
    connect(bpService, &QLowEnergyService::errorOccurred,
            this, [](QLowEnergyService::ServiceError e) {
                qWarning() << "Service error:" << e;
            });

    bpService->discoverDetails();
}

void BluetoothHandler::onBpServiceStateChanged(QLowEnergyService::ServiceState s)
{
    if (s != QLowEnergyService::RemoteServiceDiscovered)
        return;

    auto ch = bpService->characteristic(QBluetoothUuid(kBpMeasurement));
    if (!ch.isValid()) {
        qWarning() << "Blood Pressure Measurement characteristic missing.";
        return;
    }

    auto cccd = ch.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
    if (!cccd.isValid()) {
        qWarning() << "CCCD missing on BP Measurement; cannot subscribe.";
        return;
    }

    qInfo() << "Subscribing to indications on Blood Pressure Measurement. "
               "Take a measurement on the device — readings will be saved to"
            << store->databasePath();
    emit statusChanged("Ready. Take a measurement on the device.",
                       "When you disconnect the monitor, a PDF report will be generated.");
    // 0x0002 = indications enabled.
    bpService->writeDescriptor(cccd, QByteArray::fromHex("0200"));
}

void BluetoothHandler::onCharacteristicChanged(const QLowEnergyCharacteristic &c,
                                               const QByteArray &value)
{
    if (c.uuid() != QBluetoothUuid(kBpMeasurement))
        return;
    writeMeasurement(value);
}

void BluetoothHandler::writeMeasurement(const QByteArray &value)
{
    if (value.size() < 7) {
        qWarning() << "Short BP measurement payload:" << value.toHex();
        return;
    }

    const auto *p = reinterpret_cast<const uint8_t *>(value.constData());
    const uint8_t flags = p[0];
    const bool kPa = flags & 0x01;
    const bool hasTimestamp = flags & 0x02;
    const bool hasPulse = flags & 0x04;
    const bool hasUserId = flags & 0x08;
    const bool hasStatus = flags & 0x10;

    auto rd16 = [&](int off) {
        return qFromLittleEndian<uint16_t>(p + off);
    };

    const double systolic = sfloat(rd16(1));
    const double diastolic = sfloat(rd16(3));
    const double map = sfloat(rd16(5));
    const char *unit = kPa ? "kPa" : "mmHg";

    int off = 7;
    QString timestamp;
    if (hasTimestamp && value.size() >= off + 7) {
        const uint16_t year = rd16(off);
        const QDateTime dt(QDate(year, p[off + 2], p[off + 3]),
                           QTime(p[off + 4], p[off + 5], p[off + 6]));
        timestamp = dt.toString(Qt::ISODate);
        off += 7;
    } else {
        timestamp = QDateTime::currentDateTime().toString(Qt::ISODate) + " (host)";
    }

    double pulse = std::nan("");
    if (hasPulse && value.size() >= off + 2) {
        pulse = sfloat(rd16(off));
        off += 2;
    }

    int userId = -1;
    if (hasUserId && value.size() >= off + 1) {
        userId = p[off];
        off += 1;
    }

    uint16_t status = 0;
    if (hasStatus && value.size() >= off + 2) {
        status = rd16(off);
        off += 2;
    }

    QString line = QStringLiteral("%1  %2/%3 %4 (MAP %5)")
                       .arg(timestamp)
                       .arg(systolic, 0, 'f', 1)
                       .arg(diastolic, 0, 'f', 1)
                       .arg(unit)
                       .arg(map, 0, 'f', 1);
    if (hasPulse) line += QStringLiteral("  pulse %1 bpm").arg(pulse, 0, 'f', 0);
    if (hasUserId) line += QStringLiteral("  user %1").arg(userId);
    if (hasStatus) line += QStringLiteral("  status 0x%1").arg(status, 4, 16, QChar('0'));

    qInfo().noquote() << "Measurement:" << line;
    emit measurementReceived(line);

    BpMeasurement m;
    if (hasTimestamp && value.size() >= 14) {
        m.measuredAt = QDateTime(QDate(rd16(7), p[9], p[10]),
                                 QTime(p[11], p[12], p[13]));
    } else {
        m.measuredAt = QDateTime::currentDateTime();
    }
    m.systolic = systolic;
    m.diastolic = diastolic;
    m.meanArterial = map;
    m.pulse = pulse;
    m.hasPulse = hasPulse;
    m.userId = userId;
    m.status = hasStatus ? int(status) : -1;
    m.unit = QString::fromLatin1(unit);
    m.raw = value;

    const bool inserted = store->insert(m);
    if (!inserted)
        qInfo() << "  (already in database)";
    store->appendToLog(line);
    emit measurementCountChanged(int(store->loadAll().size()));
}

void BluetoothHandler::promptUser(const QString &prompt, std::function<void(QString)> cb)
{
    std::cout << prompt.toStdString() << std::flush;
    pendingInputCb = std::move(cb);
    stdinNotifier->setEnabled(true);
}

void BluetoothHandler::onStdinReady()
{
    std::string line;
    if (!std::getline(std::cin, line)) {
        stdinNotifier->setEnabled(false);
        return;
    }
    stdinNotifier->setEnabled(false);
    auto cb = std::move(pendingInputCb);
    pendingInputCb = nullptr;
    if (cb) cb(QString::fromStdString(line));
}