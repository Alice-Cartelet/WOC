#pragma once

#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <algorithm>
#include <cmath>

struct IntervalSpec {
    QString chrom;          // e.g. "5A"
    QString apiChrom;       // e.g. "chr5A"
    qint64 coreStartBp = 1;
    qint64 coreEndBp = 1;
    qint64 expStartBp = 1;
    qint64 expEndBp = 1;
    QString expandMode;     // "both_pct" | "total_pct" | "fixed_kb"
    double expandValue = 0.0;
    QString tableName = QStringLiteral("Genefunc_CS_IWGSC03G_table");

    qint64 coreLengthBp() const { return std::max<qint64>(0, coreEndBp - coreStartBp); }
    qint64 expLengthBp() const { return std::max<qint64>(0, expEndBp - expStartBp); }
    QString apiRegionStr() const {
        return QStringLiteral("%1:%2..%3").arg(apiChrom).arg(expStartBp).arg(expEndBp);
    }
};

struct GeneRecord {
    QString geneId;
    QString gene02g;
    QString chrom;
    qint64 startBp = 0;
    qint64 endBp = 0;
    double startMb = 0.0;
    double endMb = 0.0;
    QString strand = QStringLiteral("+");
    QString confidence = QStringLiteral("HC");   // "HC" or "LC"
    QString regionTag;                           // "核心区间" | "上游扩展区" | "下游扩展区"
    qint64 distanceToCoreBp = 0;                 // 0 inside core, <0 upstream, >0 downstream
    QString description;
    QString domain;
    QString pfam;
    QString interpro;
    QString goTerms;
    QString proteinLength;
    QString jbrowseUrl;
    QString ensemblUrl;
    QString uniprotUrl;
    bool detailLoaded = false;
};

struct ExpressionPoint {
    QString label;
    double value = 0.0;
    double std = 0.0;
    double errorLow = 0.0;
    double errorHigh = 0.0;
};

struct GeneExpressionResult {
    QString queryGeneId;
    QString matchedGeneId;
    QString projectId;
    bool found = false;
    QList<ExpressionPoint> points;

    double maxValue() const {
        double m = 0.0;
        for (const auto &p : points) {
            if (p.value > m) m = p.value;
        }
        return m;
    }

    double meanValue() const {
        if (points.isEmpty()) return 0.0;
        double s = 0.0;
        for (const auto &p : points) s += p.value;
        return s / points.size();
    }
};

struct ExpressionProject {
    QString id;
    QString description;
    QString group;
    QString subgroup;
    QStringList categories;
    QString citation;

    QString displayTitle() const {
        if (description.isEmpty()) return id;
        return QStringLiteral("%1 | %2").arg(id, description);
    }
};

inline QStringList wheatChromosomes() {
    return {
        QStringLiteral("1A"), QStringLiteral("1B"), QStringLiteral("1D"),
        QStringLiteral("2A"), QStringLiteral("2B"), QStringLiteral("2D"),
        QStringLiteral("3A"), QStringLiteral("3B"), QStringLiteral("3D"),
        QStringLiteral("4A"), QStringLiteral("4B"), QStringLiteral("4D"),
        QStringLiteral("5A"), QStringLiteral("5B"), QStringLiteral("5D"),
        QStringLiteral("6A"), QStringLiteral("6B"), QStringLiteral("6D"),
        QStringLiteral("7A"), QStringLiteral("7B"), QStringLiteral("7D"),
        QStringLiteral("Un")
    };
}

inline QList<QPair<QString, QString>> wheatGenomeTables() {
    return {
        {QStringLiteral("中国春 IWGSC RefSeq v2.1 (03G, 推荐)"), QStringLiteral("Genefunc_CS_IWGSC03G_table")},
        {QStringLiteral("中国春 IWGSC RefSeq v1.0/v1.1 (01G/02G)"), QStringLiteral("Genefunc_CS_IWGSCv1.0_table")}
    };
}

inline QPair<QString, QString> normalizeChrom(const QString &raw) {
    QString s = raw.trimmed();
    if (s.startsWith(QStringLiteral("chr"), Qt::CaseInsensitive)) {
        s = s.mid(3);
    }
    if (s.compare(QStringLiteral("un"), Qt::CaseInsensitive) == 0) {
        return {QStringLiteral("Un"), QStringLiteral("chrUn")};
    }
    s = s.toUpper();
    return {s, QStringLiteral("chr") + s};
}

struct ParsedQuickRegion {
    bool valid = false;
    QString chrom;
    double startVal = 0.0;
    double endVal = 0.0;
};

inline ParsedQuickRegion parseQuickRegionText(const QString &text) {
    QString cleaned = text.trimmed();
    cleaned.replace(QLatin1Char(','), QString());
    cleaned.replace(QStringLiteral("，"), QStringLiteral(" "));
    if (cleaned.isEmpty()) return {};

    static const QRegularExpression re(
        QStringLiteral("^(?:(chr[1-7][ABDabd]|chrUn|[1-7][ABDabd]|Un)[\\s:\\-]+)?"
                       "(\\d+(?:\\.\\d+)?)\\s*(?:\\.\\.|\\-|~|\\s+|至|到)\\s*(\\d+(?:\\.\\d+)?)$"),
        QRegularExpression::CaseInsensitiveOption
    );
    const QRegularExpressionMatch m = re.match(cleaned);
    if (!m.hasMatch()) return {};

    ParsedQuickRegion out;
    out.valid = true;
    const QString chPart = m.captured(1);
    if (!chPart.isEmpty()) {
        out.chrom = normalizeChrom(chPart).first;
    }
    const double v1 = m.captured(2).toDouble();
    const double v2 = m.captured(3).toDouble();
    out.startVal = std::min(v1, v2);
    out.endVal = std::max(v1, v2);
    return out;
}

inline IntervalSpec computeInterval(
    const QString &chrom,
    double startVal,
    double endVal,
    const QString &unit = QStringLiteral("bp"),
    const QString &expandMode = QStringLiteral("both_pct"),
    double expandValue = 0.0,
    const QString &tableName = QStringLiteral("Genefunc_CS_IWGSC03G_table")
) {
    double mult = 1.0;
    if (unit == QStringLiteral("kb")) mult = 1000.0;
    else if (unit == QStringLiteral("Mb")) mult = 1000000.0;

    qint64 sBp = static_cast<qint64>(std::llround(startVal * mult));
    qint64 eBp = static_cast<qint64>(std::llround(endVal * mult));
    if (sBp > eBp) std::swap(sBp, eBp);
    sBp = std::max<qint64>(1, sBp);
    eBp = std::max<qint64>(sBp, eBp);

    const qint64 len = eBp - sBp;
    qint64 pad = 0;
    const double ev = std::max(0.0, expandValue);
    if (expandMode == QStringLiteral("both_pct")) {
        pad = static_cast<qint64>(std::llround(static_cast<double>(len) * (ev / 100.0)));
    } else if (expandMode == QStringLiteral("total_pct")) {
        pad = static_cast<qint64>(std::llround(static_cast<double>(len) * (ev / 200.0)));
    } else if (expandMode == QStringLiteral("fixed_kb")) {
        pad = static_cast<qint64>(std::llround(ev * 1000.0));
    }

    const auto norm = normalizeChrom(chrom);
    IntervalSpec spec;
    spec.chrom = norm.first;
    spec.apiChrom = norm.second;
    spec.coreStartBp = sBp;
    spec.coreEndBp = eBp;
    spec.expStartBp = std::max<qint64>(1, sBp - pad);
    spec.expEndBp = eBp + pad;
    spec.expandMode = expandMode;
    spec.expandValue = expandValue;
    spec.tableName = tableName;
    return spec;
}
