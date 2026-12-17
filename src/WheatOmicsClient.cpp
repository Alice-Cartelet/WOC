#include "WheatOmicsClient.h"

#include <QJsonArray>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>
#include <memory>

WheatOmicsClient::WheatOmicsClient(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
    m_nam->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    m_baseUrls = {
        QStringLiteral("https://wheatomics.sdau.edu.cn"),
        QStringLiteral("http://wheatomics.sdau.edu.cn"),
        QStringLiteral("http://202.194.139.32")
    };
}

void WheatOmicsClient::getJsonWithFallback(
    const QString &path,
    const QList<QPair<QString, QString>> &queryItems,
    int baseIdx,
    std::function<void(const QJsonObject &)> onSuccess,
    std::function<void(const QString &)> onError
) {
    if (baseIdx >= m_baseUrls.size()) {
        if (onError) onError(QStringLiteral("无法连接 WheatOmics 服务器，请检查网络。"));
        return;
    }

    QUrl url(m_baseUrls.at(baseIdx) + path);
    if (!queryItems.isEmpty()) {
        QUrlQuery q;
        q.setQueryItems(queryItems);
        url.setQuery(q);
    }

    QNetworkRequest req(url);
    req.setRawHeader(
        "User-Agent",
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
        "(KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36"
    );
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(20000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, path, queryItems, baseIdx, onSuccess, onError]() {
        reply->deleteLater();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();

        if (reply->error() != QNetworkReply::NoError) {
            if (httpStatus >= 400 && httpStatus < 500) {
                QString detailMsg;
                const QJsonDocument errDoc = QJsonDocument::fromJson(raw);
                if (errDoc.isObject()) {
                    const QJsonObject eo = errDoc.object();
                    detailMsg = eo.value(QStringLiteral("detail")).toString();
                    if (detailMsg.isEmpty()) detailMsg = eo.value(QStringLiteral("message")).toString();
                }
                if (detailMsg.isEmpty()) {
                    detailMsg = QStringLiteral("请求参数超出限制 (HTTP %1)").arg(httpStatus);
                }
                if (onError) onError(detailMsg);
                return;
            }

            if (baseIdx + 1 < m_baseUrls.size()) {
                getJsonWithFallback(path, queryItems, baseIdx + 1, onSuccess, onError);
            } else if (onError) {
                onError(QStringLiteral("网络请求失败 (%1)").arg(path));
            }
            return;
        }

        QJsonParseError perr;
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &perr);
        if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (baseIdx + 1 < m_baseUrls.size()) {
                getJsonWithFallback(path, queryItems, baseIdx + 1, onSuccess, onError);
            } else if (onError) {
                onError(QStringLiteral("响应解析失败 (%1)").arg(path));
            }
            return;
        }

        if (onSuccess) onSuccess(doc.object());
    });
}

void WheatOmicsClient::fetchExpressionProjects(
    std::function<void(const QList<ExpressionProject> &)> onSuccess,
    std::function<void(const QString &)> onError
) {
    if (m_hasProjectsCache) {
        if (onSuccess) onSuccess(m_projectsCache);
        return;
    }

    getJsonWithFallback(
        QStringLiteral("/api/expression/projects"),
        {},
        0,
        [this, onSuccess](const QJsonObject &obj) {
            const QJsonArray arr = obj.value(QStringLiteral("data")).toObject().value(QStringLiteral("projects")).toArray();
            QList<ExpressionProject> list;
            list.reserve(arr.size());

            for (const QJsonValue &v : arr) {
                const QJsonObject po = v.toObject();
                const QString pid = po.value(QStringLiteral("id")).toString().trimmed();
                if (pid.isEmpty()) continue;

                ExpressionProject p;
                p.id = pid;
                p.description = po.value(QStringLiteral("description")).toString().trimmed();
                p.group = po.value(QStringLiteral("group")).toString().trimmed();
                p.subgroup = po.value(QStringLiteral("subgroup")).toString().trimmed();
                p.citation = po.value(QStringLiteral("citation")).toString().trimmed();
                for (const QJsonValue &cv : po.value(QStringLiteral("categories")).toArray()) {
                    p.categories.append(cv.toString());
                }
                list.append(p);
            }

            std::sort(list.begin(), list.end(), [](const ExpressionProject &a, const ExpressionProject &b) {
                auto rank = [](const ExpressionProject &x) -> int {
                    if (x.id == defaultProjectId()) return 0;
                    if (x.description.contains(QStringLiteral("Chinese Spring"), Qt::CaseInsensitive) &&
                        x.group.contains(QStringLiteral("developmental"), Qt::CaseInsensitive)) return 1;
                    if (x.group.contains(QStringLiteral("developmental"), Qt::CaseInsensitive)) return 2;
                    return 3;
                };
                const int ra = rank(a);
                const int rb = rank(b);
                if (ra != rb) return ra < rb;
                if (a.group != b.group) return a.group < b.group;
                return a.id < b.id;
            });

            m_projectsCache = list;
            m_hasProjectsCache = true;
            if (onSuccess) onSuccess(m_projectsCache);
        },
        onError
    );
}

void WheatOmicsClient::fetchIntervalGenes(
    const IntervalSpec &spec,
    std::function<void(const QList<GeneRecord> &)> onSuccess,
    std::function<void(const QString &)> onError
) {
    // WheatOmics 服务端单次区间上限为 30 Mb；超过 25 Mb 时自动分段请求并合并去重
    constexpr qint64 kChunkSpanBp = 25000000;
    constexpr qint64 kMaxTotalSpanBp = 900000000;

    const qint64 clampedStart = std::max<qint64>(1, spec.expStartBp);
    const qint64 clampedEnd = std::max<qint64>(clampedStart, std::min<qint64>(spec.expEndBp, clampedStart + kMaxTotalSpanBp));

    struct IntervalChunkState {
        QList<QPair<qint64, qint64>> ranges;
        int idx = 0;
        QHash<QString, GeneRecord> byId;
    };

    auto state = std::make_shared<IntervalChunkState>();
    for (qint64 cur = clampedStart; cur <= clampedEnd; cur += kChunkSpanBp) {
        const qint64 segEnd = std::min<qint64>(clampedEnd, cur + kChunkSpanBp - 1);
        state->ranges.append({cur, segEnd});
        if (segEnd == clampedEnd) break;
    }

    auto fetchNextSegment = std::make_shared<std::function<void()>>();
    *fetchNextSegment = [this, spec, state, onSuccess, onError, fetchNextSegment]() {
        if (state->idx >= state->ranges.size()) {
            QList<GeneRecord> sorted = state->byId.values();
            std::sort(sorted.begin(), sorted.end(), [](const GeneRecord &a, const GeneRecord &b) {
                if (a.startBp != b.startBp) return a.startBp < b.startBp;
                return a.geneId < b.geneId;
            });
            if (onSuccess) onSuccess(sorted);
            return;
        }

        const auto seg = state->ranges.at(state->idx++);
        const QString regionStr = QStringLiteral("%1:%2..%3").arg(spec.apiChrom).arg(seg.first).arg(seg.second);
        const QList<QPair<QString, QString>> params = {
            {QStringLiteral("ID"), regionStr},
            {QStringLiteral("table"), spec.tableName}
        };

        getJsonWithFallback(
            QStringLiteral("/api/genes/functions/interval"),
            params,
            0,
            [this, spec, state, onError, fetchNextSegment](const QJsonObject &obj) {
                if (!obj.value(QStringLiteral("success")).toBool(false)) {
                    if (onError) onError(obj.value(QStringLiteral("message")).toString(QStringLiteral("区间查询失败")));
                    return;
                }

                const QJsonArray records = obj.value(QStringLiteral("data")).toObject().value(QStringLiteral("records")).toArray();
                for (const QJsonValue &rv : records) {
                    const QJsonObject r = rv.toObject();
                    const QString rawId = r.value(QStringLiteral("gene_primary")).toString().trimmed();
                    if (rawId.isEmpty()) continue;

                    const QString baseId = rawId.section(QLatin1Char('.'), 0, 0);
                    if (state->byId.contains(baseId)) continue;

                    const double startMb = r.value(QStringLiteral("start_mb")).toDouble();
                    const double endMb = r.value(QStringLiteral("end_mb")).toDouble();
                    qint64 sBp = static_cast<qint64>(std::llround(startMb * 1000000.0));
                    qint64 eBp = static_cast<qint64>(std::llround(endMb * 1000000.0));
                    if (sBp > eBp) std::swap(sBp, eBp);

                    QString g02 = r.value(QStringLiteral("chinese_spring_02g")).toString().trimmed();
                    if (g02.isEmpty()) {
                        g02 = r.value(QStringLiteral("gene_secondary")).toString().trimmed();
                    }
                    g02 = g02.section(QLatin1Char('.'), 0, 0);

                    GeneRecord g;
                    g.geneId = baseId;
                    g.gene02g = g02;
                    g.chrom = spec.chrom;
                    g.startBp = sBp;
                    g.endBp = eBp;
                    g.startMb = startMb;
                    g.endMb = endMb;
                    g.strand = r.value(QStringLiteral("strand")).toString(QStringLiteral("+")).trimmed();
                    if (g.strand.isEmpty()) g.strand = QStringLiteral("+");
                    g.confidence = baseId.endsWith(QStringLiteral("LC"), Qt::CaseInsensitive)
                                       ? QStringLiteral("LC")
                                       : QStringLiteral("HC");

                    if (eBp < spec.coreStartBp) {
                        g.regionTag = QStringLiteral("上游扩展区");
                        g.distanceToCoreBp = eBp - spec.coreStartBp;
                    } else if (sBp > spec.coreEndBp) {
                        g.regionTag = QStringLiteral("下游扩展区");
                        g.distanceToCoreBp = sBp - spec.coreEndBp;
                    } else {
                        g.regionTag = QStringLiteral("核心区间");
                        g.distanceToCoreBp = 0;
                    }

                    if (!r.value(QStringLiteral("description")).isNull()) {
                        g.description = r.value(QStringLiteral("description")).toString().trimmed();
                    }
                    if (!r.value(QStringLiteral("domain")).isNull()) {
                        g.domain = r.value(QStringLiteral("domain")).toString().trimmed();
                    }

                    if (m_detailCache.contains(baseId)) {
                        applyDetailJson(g, m_detailCache.value(baseId));
                    }

                    state->byId.insert(baseId, g);
                }

                (*fetchNextSegment)();
            },
            onError
        );
    };

    (*fetchNextSegment)();
}

void WheatOmicsClient::applyDetailJson(GeneRecord &gene, const QJsonObject &detail) {
    auto cleanStr = [&detail](const QString &key) -> QString {
        if (detail.value(key).isNull()) return {};
        const QString s = detail.value(key).toString().trimmed();
        return (s.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0) ? QString() : s;
    };

    const QString desc = cleanStr(QStringLiteral("description"));
    if (!desc.isEmpty()) gene.description = desc;

    const QString pfam = cleanStr(QStringLiteral("pfam"));
    if (!pfam.isEmpty()) {
        gene.pfam = pfam;
        if (gene.domain.isEmpty()) gene.domain = pfam;
    }

    const QString ipr = cleanStr(QStringLiteral("interpro"));
    if (!ipr.isEmpty()) gene.interpro = ipr;

    const QString go = cleanStr(QStringLiteral("go_terms"));
    if (!go.isEmpty()) gene.goTerms = go;

    const QString plen = cleanStr(QStringLiteral("protein_length"));
    if (!plen.isEmpty()) gene.proteinLength = plen;

    const QJsonObject jb = detail.value(QStringLiteral("jbrowse_links")).toObject();
    gene.jbrowseUrl = jb.value(QStringLiteral("structure_center")).toString().trimmed();

    const QJsonObject ext = detail.value(QStringLiteral("external_links")).toObject();
    gene.ensemblUrl = ext.value(QStringLiteral("ensembl")).toString().trimmed();
    gene.uniprotUrl = ext.value(QStringLiteral("uniprot")).toString().trimmed();
    gene.detailLoaded = true;
}

void WheatOmicsClient::fetchGeneDetail(
    const GeneRecord &gene,
    std::function<void(const GeneRecord &)> onDone
) {
    GeneRecord copy = gene;
    if (m_detailCache.contains(copy.geneId)) {
        applyDetailJson(copy, m_detailCache.value(copy.geneId));
        if (onDone) onDone(copy);
        return;
    }

    getJsonWithFallback(
        QStringLiteral("/api/genes/detail/") + copy.geneId,
        {},
        0,
        [this, copy, onDone](const QJsonObject &obj) mutable {
            if (obj.value(QStringLiteral("success")).toBool() && obj.value(QStringLiteral("data")).isObject()) {
                const QJsonObject detail = obj.value(QStringLiteral("data")).toObject();
                m_detailCache.insert(copy.geneId, detail);
                applyDetailJson(copy, detail);
            } else {
                copy.detailLoaded = true;
            }
            if (onDone) onDone(copy);
        },
        [copy, onDone](const QString &) mutable {
            copy.detailLoaded = true;
            if (onDone) onDone(copy);
        }
    );
}

void WheatOmicsClient::fetchBatchExpressions(
    const QList<GeneRecord> &genes,
    const QString &projectId,
    std::function<void(int done, int total)> onProgress,
    std::function<void(const QHash<QString, GeneExpressionResult> &)> onSuccess,
    std::function<void(const QString &)> onError
) {
    struct BatchState {
        QList<GeneRecord> toQuery;
        QHash<QString, GeneExpressionResult> results;
        int total = 0;
        int done = 0;
        int nextIdx = 0;
        int batchSize = 30;
    };

    auto state = std::make_shared<BatchState>();
    state->total = genes.size();

    for (const GeneRecord &g : genes) {
        const QString ckey = projectId + QLatin1Char('|') + g.geneId;
        if (m_exprCache.contains(ckey)) {
            state->results.insert(g.geneId, m_exprCache.value(ckey));
            state->done++;
        } else {
            state->toQuery.append(g);
        }
    }

    if (onProgress) onProgress(state->done, state->total);

    if (state->toQuery.isEmpty()) {
        if (onSuccess) onSuccess(state->results);
        return;
    }

    auto fetchNextChunk = std::make_shared<std::function<void()>>();
    *fetchNextChunk = [this, state, projectId, onProgress, onSuccess, onError, fetchNextChunk]() {
        if (state->nextIdx >= state->toQuery.size()) {
            if (onSuccess) onSuccess(state->results);
            return;
        }

        const int endIdx = std::min<int>(state->nextIdx + state->batchSize, state->toQuery.size());
        QStringList queryIds;
        QHash<QString, QList<GeneRecord>> idToGenes;

        // 与 WheatOmics 官方网页 (/expression/index.html) 完全一致：直接传 CS2.1 03G 基因 ID
        for (int i = state->nextIdx; i < endIdx; ++i) {
            const GeneRecord &g = state->toQuery.at(i);
            const QString qid = g.geneId;
            if (!idToGenes.contains(qid)) {
                queryIds.append(qid);
            }
            idToGenes[qid].append(g);
        }

        const int chunkCount = endIdx - state->nextIdx;
        state->nextIdx = endIdx;

        const QList<QPair<QString, QString>> params = {
            {QStringLiteral("gene_ids"), queryIds.join(QLatin1Char(','))},
            {QStringLiteral("project"), projectId}
        };

        getJsonWithFallback(
            QStringLiteral("/api/expression/query"),
            params,
            0,
            [this, state, projectId, idToGenes, chunkCount, onProgress, fetchNextChunk](const QJsonObject &obj) {
                const QJsonObject data = obj.value(QStringLiteral("data")).toObject();
                const QJsonObject convertedObj = data.value(QStringLiteral("genes_converted")).toObject();
                const QJsonArray resultsArr = data.value(QStringLiteral("results")).toArray();

                QHash<QString, QList<ExpressionPoint>> pointsByRetId;
                for (const QJsonValue &rv : resultsArr) {
                    const QJsonObject item = rv.toObject();
                    const QString retId = item.value(QStringLiteral("gene_id")).toString().trimmed();
                    QList<ExpressionPoint> pts;
                    const QJsonArray ptsArr = item.value(QStringLiteral("points")).toArray();
                    pts.reserve(ptsArr.size());
                    for (const QJsonValue &pv : ptsArr) {
                        const QJsonObject po = pv.toObject();
                        ExpressionPoint pt;
                        pt.label = po.value(QStringLiteral("label")).toString();
                        pt.value = po.value(QStringLiteral("value")).toDouble();
                        pt.std = po.value(QStringLiteral("std")).toDouble();
                        const QJsonArray eb = po.value(QStringLiteral("error_bar")).toArray();
                        pt.errorLow = eb.size() >= 1 ? eb.at(0).toDouble() : std::max(0.0, pt.value - pt.std);
                        pt.errorHigh = eb.size() >= 2 ? eb.at(1).toDouble() : (pt.value + pt.std);
                        pts.append(pt);
                    }
                    pointsByRetId.insert(retId, pts);
                }

                for (auto it = idToGenes.constBegin(); it != idToGenes.constEnd(); ++it) {
                    const QString &qid = it.key();
                    const QString targetId = convertedObj.contains(qid)
                                                 ? convertedObj.value(qid).toString()
                                                 : qid;
                    const bool primaryHasPts = pointsByRetId.contains(targetId) && !pointsByRetId.value(targetId).isEmpty();

                    for (const GeneRecord &g : it.value()) {
                        QString matchedId = targetId;
                        bool hasPts = primaryHasPts;
                        QList<ExpressionPoint> pts = hasPts ? pointsByRetId.value(targetId) : QList<ExpressionPoint>{};

                        if (!hasPts && !g.gene02g.isEmpty() &&
                            pointsByRetId.contains(g.gene02g) && !pointsByRetId.value(g.gene02g).isEmpty()) {
                            matchedId = g.gene02g;
                            hasPts = true;
                            pts = pointsByRetId.value(g.gene02g);
                        }

                        GeneExpressionResult res;
                        res.queryGeneId = g.geneId;
                        res.matchedGeneId = matchedId;
                        res.projectId = projectId;
                        res.found = hasPts;
                        res.points = pts;

                        m_exprCache.insert(projectId + QLatin1Char('|') + g.geneId, res);
                        state->results.insert(g.geneId, res);
                    }
                }

                state->done += chunkCount;
                if (onProgress) onProgress(state->done, state->total);
                (*fetchNextChunk)();
            },
            onError
        );
    };

    (*fetchNextChunk)();
}
