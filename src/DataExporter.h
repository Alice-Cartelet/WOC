#pragma once

#include "WheatOmicsTypes.h"

#include <QHash>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

class DataExporter {
public:
    static bool exportExpressionData(
        const QString &filepath,
        const IntervalSpec &spec,
        const QList<GeneRecord> &genes,
        const QHash<QString, GeneExpressionResult> &exprMap,
        QString *errorOut = nullptr
    );

    static bool exportHeatmapTable(
        const QString &filepath,
        const QString &sheetTitle,
        const QStringList &sampleLabels,
        const QList<QPair<QString, QString>> &geneIdAndRemarks,
        const QList<QVector<double>> &matrixValues,
        const QList<QVector<bool>> &matrixHasVal,
        QString *errorOut = nullptr
    );
};
