#pragma once

#include "WheatOmicsTypes.h"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <functional>

class WheatOmicsClient : public QObject {
    Q_OBJECT
public:
    static QString defaultProjectId() { return QStringLiteral("PRJEB5314_paired_tbl"); }

    explicit WheatOmicsClient(QObject *parent = nullptr);

    void fetchExpressionProjects(
        std::function<void(const QList<ExpressionProject> &)> onSuccess,
        std::function<void(const QString &)> onError
    );

    void fetchIntervalGenes(
        const IntervalSpec &spec,
        std::function<void(const QList<GeneRecord> &)> onSuccess,
        std::function<void(const QString &)> onError
    );

    void fetchGeneDetail(
        const GeneRecord &gene,
        std::function<void(const GeneRecord &)> onDone
    );

    void fetchBatchExpressions(
        const QList<GeneRecord> &genes,
        const QString &projectId,
        std::function<void(int done, int total)> onProgress,
        std::function<void(const QHash<QString, GeneExpressionResult> &)> onSuccess,
        std::function<void(const QString &)> onError
    );

private:
    void getJsonWithFallback(
        const QString &path,
        const QList<QPair<QString, QString>> &queryItems,
        int baseIdx,
        std::function<void(const QJsonObject &)> onSuccess,
        std::function<void(const QString &)> onError
    );

    static void applyDetailJson(GeneRecord &gene, const QJsonObject &detail);

    QNetworkAccessManager *m_nam = nullptr;
    QStringList m_baseUrls;

    bool m_hasProjectsCache = false;
    QList<ExpressionProject> m_projectsCache;
    QHash<QString, QJsonObject> m_detailCache;
    QHash<QString, GeneExpressionResult> m_exprCache; // key: projectId + "|" + geneId
};
