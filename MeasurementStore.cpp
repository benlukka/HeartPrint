//
// Created by ben domnick on 5/5/26.
//

#include "MeasurementStore.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTextStream>

MeasurementStore::MeasurementStore(QObject *parent) : QObject(parent)
{
    QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dataDir.isEmpty())
        dataDir = QDir::homePath() + "/.heartprint";
    QDir().mkpath(dataDir);
    dbPath = dataDir + "/measurements.db";
    logPath = dataDir + "/measurements.txt";
}

bool MeasurementStore::open()
{
    db = QSqlDatabase::addDatabase("QSQLITE", "heartprint");
    db.setDatabaseName(dbPath);
    if (!db.open()) {
        qWarning() << "Cannot open SQLite db:" << db.lastError().text();
        return false;
    }

    QSqlQuery q(db);
    const char *ddl =
        "CREATE TABLE IF NOT EXISTS measurements ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  measured_at TEXT NOT NULL,"
        "  systolic REAL,"
        "  diastolic REAL,"
        "  mean_arterial REAL,"
        "  pulse REAL,"
        "  user_id INTEGER,"
        "  status INTEGER,"
        "  unit TEXT,"
        "  raw BLOB,"
        "  UNIQUE(measured_at, systolic, diastolic, pulse)"
        ")";
    if (!q.exec(ddl)) {
        qWarning() << "DDL failed:" << q.lastError().text();
        return false;
    }
    q.exec("CREATE INDEX IF NOT EXISTS idx_measurements_date "
           "ON measurements(date(measured_at))");
    return true;
}

bool MeasurementStore::insert(const BpMeasurement &m)
{
    QSqlQuery q(db);
    q.prepare(
        "INSERT OR IGNORE INTO measurements"
        " (measured_at, systolic, diastolic, mean_arterial, pulse,"
        "  user_id, status, unit, raw)"
        " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(m.measuredAt.toString(Qt::ISODate));
    q.addBindValue(m.systolic);
    q.addBindValue(m.diastolic);
    q.addBindValue(m.meanArterial);
    q.addBindValue(m.hasPulse ? QVariant(m.pulse) : QVariant());
    q.addBindValue(m.userId >= 0 ? QVariant(m.userId) : QVariant());
    q.addBindValue(m.status >= 0 ? QVariant(m.status) : QVariant());
    q.addBindValue(m.unit);
    q.addBindValue(m.raw);
    if (!q.exec()) {
        qWarning() << "Insert failed:" << q.lastError().text();
        return false;
    }
    return q.numRowsAffected() > 0;
}

QList<BpMeasurement> MeasurementStore::loadAll()
{
    QList<BpMeasurement> out;
    QSqlQuery q(db);
    if (!q.exec("SELECT measured_at, systolic, diastolic, mean_arterial,"
                " pulse, user_id, status, unit"
                " FROM measurements ORDER BY measured_at ASC")) {
        qWarning() << "Load failed:" << q.lastError().text();
        return out;
    }
    while (q.next()) {
        BpMeasurement m;
        m.measuredAt = QDateTime::fromString(q.value(0).toString(), Qt::ISODate);
        m.systolic = q.value(1).toDouble();
        m.diastolic = q.value(2).toDouble();
        m.meanArterial = q.value(3).toDouble();
        m.hasPulse = !q.value(4).isNull();
        m.pulse = q.value(4).toDouble();
        m.userId = q.value(5).isNull() ? -1 : q.value(5).toInt();
        m.status = q.value(6).isNull() ? -1 : q.value(6).toInt();
        m.unit = q.value(7).toString();
        out.append(m);
    }
    return out;
}

QString MeasurementStore::reportPath() const
{
    return QFileInfo(dbPath).absolutePath() + "/report.pdf";
}

void MeasurementStore::appendToLog(const QString &line)
{
    QFile f(logPath);
    if (!f.open(QIODevice::Append | QIODevice::Text)) {
        qWarning() << "Cannot open" << logPath << ":" << f.errorString();
        return;
    }
    QTextStream(&f) << line << '\n';
}