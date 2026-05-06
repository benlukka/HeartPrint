//
// Created by ben domnick on 5/5/26.
//

#ifndef HEARTPRINT_BLUETOOTHHANDLER_H
#define HEARTPRINT_BLUETOOTHHANDLER_H

#include <QObject>
#include <QBluetoothDeviceInfo>
#include <QBluetoothLocalDevice>
#include <QLowEnergyController>
#include <QLowEnergyService>
#include <QPointer>
#include <QSocketNotifier>
#include <functional>

#include "StatusWindow.h"

class QBluetoothDeviceDiscoveryAgent;

class BluetoothHandler : public QObject
{
    Q_OBJECT
public:
    explicit BluetoothHandler(QObject *parent = nullptr, StatusWindow *statusWindow = nullptr);
    void start_discover();

signals:
    void statusChanged(const QString &status, const QString &detail = {});
    void measurementCountChanged(int count);
    void measurementReceived(const QString &summary);
    void reportReady(const QString &path);

private slots:
    void onDeviceDiscovered(const QBluetoothDeviceInfo &device);
    void onDiscoveryFinished();

    void onPairingFinished(const QBluetoothAddress &address,
                           QBluetoothLocalDevice::Pairing pairing);

    void onControllerConnected();
    void onControllerDisconnected();
    void onServiceDiscovered(const QBluetoothUuid &uuid);
    void onServiceDiscoveryFinished();
    void onBpServiceStateChanged(QLowEnergyService::ServiceState s);
    void onCharacteristicChanged(const QLowEnergyCharacteristic &c, const QByteArray &value);

    void onStdinReady();

private:
    void promptUser(const QString &prompt, std::function<void(QString)> cb);
    void connectToTarget();
    void writeMeasurement(const QByteArray &value);

    QBluetoothDeviceDiscoveryAgent *discoveryAgent = nullptr;
    QBluetoothLocalDevice *localDevice = nullptr;
    QPointer<QLowEnergyController> controller;
    QPointer<QLowEnergyService> bpService;
    QBluetoothDeviceInfo targetDevice;
    bool offered = false;
    bool connecting = false;

    QSocketNotifier *stdinNotifier = nullptr;
    std::function<void(QString)> pendingInputCb;
    class MeasurementStore *store = nullptr;
    StatusWindow *status_window;
};

#endif //HEARTPRINT_BLUETOOTHHANDLER_H