//
// Created by ben domnick on 5/6/26.
//

#ifndef HEARTPRINT_PDFREPORT_H
#define HEARTPRINT_PDFREPORT_H

#include <QList>
#include <QString>

#include "MeasurementStore.h"

class PdfReport
{
public:
    static bool generate(const QList<BpMeasurement> &measurements,
                         const QString &outPath);
};

#endif //HEARTPRINT_PDFREPORT_H