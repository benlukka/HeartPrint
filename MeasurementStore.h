//
// Created by ben domnick on 5/5/26.
//

#ifndef HEARTPRINT_MEASUREMENTSTORE_H
#define HEARTPRINT_MEASUREMENTSTORE_H

#include <QDateTime>
#include <QObject>
#include <QSqlDatabase>
#include <QString>

struct BpMeasurement
{
    QDateTime measuredAt;
    double systolic = 0;
    double diastolic = 0;
    double meanArterial = 0;
    double pulse = 0;
    bool hasPulse = false;
    int userId = -1;
    int status = -1;
    QString unit;
    QByteArray raw;
};

class MeasurementStore : public QObject
{
    Q_OBJECT
public:
    explicit MeasurementStore(QObject *parent = nullptr);

    bool open();
    QString databasePath() const { return dbPath; }
    QString textLogPath() const { return logPath; }

    // Returns true if a new row was inserted (false if it was a duplicate).
    bool insert(const BpMeasurement &m);

    void appendToLog(const QString &line);

    // All stored measurements, oldest first.
    QList<BpMeasurement> loadAll();

    QString reportPath() const;

private:
    QString dbPath;
    QString logPath;
    QSqlDatabase db;
};

#endif //HEARTPRINT_MEASUREMENTSTORE_H