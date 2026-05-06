#include <QApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QtCore/QPermissions>
#include <QtCore/qDebug.h>
#include "BluetoothHandler.h"
#include "StatusWindow.h"

int main(int argc, char* argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName("ben");
    QCoreApplication::setApplicationName("HeartPrint");
    QApplication::setQuitOnLastWindowClosed(true);

    auto* status = new StatusWindow();
    status->show();
    status->setStatus("Checking Bluetooth permission…");

    auto* handler = new BluetoothHandler(&a, status);
    QObject::connect(handler, &BluetoothHandler::statusChanged,
                     status, &StatusWindow::setStatus);
    QObject::connect(handler, &BluetoothHandler::measurementCountChanged,
                     status, &StatusWindow::setMeasurementCount);
    QObject::connect(handler, &BluetoothHandler::measurementReceived,
                     status, [status](const QString &s) {
                         status->appendLog("Measurement: " + s);
                     });
    QObject::connect(handler, &BluetoothHandler::reportReady,
                     status, &StatusWindow::setReportPath);
    QObject::connect(status, &StatusWindow::openReportRequested,
                     [](const QString &path) {
                         QDesktopServices::openUrl(QUrl::fromLocalFile(path));
                     });

    QBluetoothPermission permission;
    permission.setCommunicationModes(QBluetoothPermission::Access);

    auto onGranted = [handler, status]() {
        qDebug() << "Bluetooth permission granted";
        status->setStatus("Bluetooth permission granted.");
        handler->start_discover();
    };

    switch (qApp->checkPermission(permission)) {
        case Qt::PermissionStatus::Granted:
            onGranted();
            break;
        case Qt::PermissionStatus::Denied:
            qDebug() << "Bluetooth permission denied (reset with: tccutil reset Bluetooth com.ben.HeartPrint)";
            status->setStatus("Bluetooth permission denied.",
                              "Reset with: tccutil reset Bluetooth com.ben.HeartPrint");
            return 1;
        case Qt::PermissionStatus::Undetermined:
            status->setStatus("Requesting Bluetooth permission…");
            qApp->requestPermission(permission, qApp, [onGranted, status](const QPermission& p) {
                if (p.status() == Qt::PermissionStatus::Granted) {
                    onGranted();
                } else {
                    qDebug() << "Bluetooth permission not granted, exiting";
                    status->setStatus("Bluetooth permission not granted.", "Exiting.");
                    qApp->quit();
                }
            });
            break;
    }

    return QCoreApplication::exec();
}