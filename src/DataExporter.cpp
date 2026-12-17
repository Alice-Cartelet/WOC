#include "DataExporter.h"

#include <QByteArray>
#include <QFile>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

uint32_t computeCrc32(const QByteArray &data) {
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int j = 0; j < 8; ++j) {
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        initialized = true;
    }
    uint32_t crc = 0xFFFFFFFFu;
    const auto *bytes = reinterpret_cast<const uint8_t *>(data.constData());
    for (qsizetype i = 0; i < data.size(); ++i) {
        crc = table[(crc ^ bytes[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

void appendLe16(QByteArray &buf, uint16_t v) {
    buf.append(static_cast<char>(v & 0xFF));
    buf.append(static_cast<char>((v >> 8) & 0xFF));
}

void appendLe32(QByteArray &buf, uint32_t v) {
    buf.append(static_cast<char>(v & 0xFF));
    buf.append(static_cast<char>((v >> 8) & 0xFF));
    buf.append(static_cast<char>((v >> 16) & 0xFF));
    buf.append(static_cast<char>((v >> 24) & 0xFF));
}

struct ZipEntry {
    QByteArray nameUtf8;
    QByteArray content;
    uint32_t crc32 = 0;
    uint32_t localHeaderOffset = 0;
};

bool writeStoredZip(const QString &filepath, QList<ZipEntry> &entries, QString *errorOut) {
    QByteArray out;
    for (ZipEntry &e : entries) {
        e.crc32 = computeCrc32(e.content);
        e.localHeaderOffset = static_cast<uint32_t>(out.size());

        appendLe32(out, 0x04034B50u);
        appendLe16(out, 20);
        appendLe16(out, 0x0800);
        appendLe16(out, 0);
        appendLe16(out, 0);
        appendLe16(out, 0x0021);
        appendLe32(out, e.crc32);
        appendLe32(out, static_cast<uint32_t>(e.content.size()));
        appendLe32(out, static_cast<uint32_t>(e.content.size()));
        appendLe16(out, static_cast<uint16_t>(e.nameUtf8.size()));
        appendLe16(out, 0);
        out.append(e.nameUtf8);
        out.append(e.content);
    }

    const uint32_t cdStart = static_cast<uint32_t>(out.size());
    for (const ZipEntry &e : entries) {
        appendLe32(out, 0x02014B50u);
        appendLe16(out, 20);
        appendLe16(out, 20);
        appendLe16(out, 0x0800);
        appendLe16(out, 0);
        appendLe16(out, 0);
        appendLe16(out, 0x0021);
        appendLe32(out, e.crc32);
        appendLe32(out, static_cast<uint32_t>(e.content.size()));
        appendLe32(out, static_cast<uint32_t>(e.content.size()));
        appendLe16(out, static_cast<uint16_t>(e.nameUtf8.size()));
        appendLe16(out, 0);
        appendLe16(out, 0);
        appendLe16(out, 0);
        appendLe16(out, 0);
        appendLe32(out, 0);
        appendLe32(out, e.localHeaderOffset);
        out.append(e.nameUtf8);
    }
    const uint32_t cdSize = static_cast<uint32_t>(out.size()) - cdStart;

    appendLe32(out, 0x06054B50u);
    appendLe16(out, 0);
    appendLe16(out, 0);
    appendLe16(out, static_cast<uint16_t>(entries.size()));
    appendLe16(out, static_cast<uint16_t>(entries.size()));
    appendLe32(out, cdSize);
    appendLe32(out, cdStart);
    appendLe16(out, 0);

    QFile f(filepath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = f.errorString();
        return false;
    }
    f.write(out);
    f.close();
    return true;
}

QString xmlEscape(const QString &s) {
    QString out;
    out.reserve(s.size() + 16);
    for (QChar ch : s) {
        const ushort u = ch.unicode();
        if (u < 0x20 && u != 0x09 && u != 0x0A && u != 0x0D) continue;
        switch (u) {
            case '&': out += QStringLiteral("&amp;"); break;
            case '<': out += QStringLiteral("&lt;"); break;
            case '>': out += QStringLiteral("&gt;"); break;
            case '"': out += QStringLiteral("&quot;"); break;
            case '\'': out += QStringLiteral("&apos;"); break;
            default: out += ch; break;
        }
    }
    return out;
}

QString sanitizeSheetName(const QString &raw) {
    QString s = raw.trimmed();
    for (QChar bad : {QLatin1Char(':'), QLatin1Char('\\'), QLatin1Char('/'),
                      QLatin1Char('?'), QLatin1Char('*'), QLatin1Char('['), QLatin1Char(']')}) {
        s.replace(bad, QLatin1Char('_'));
    }
    if (s.isEmpty()) s = QStringLiteral("Sheet1");
    if (s.size() > 31) s = s.left(31);
    return s;
}

QString excelColName(int col1Based) {
    QString name;
    int n = col1Based;
    while (n > 0) {
        int rem = (n - 1) % 26;
        name.prepend(QChar('A' + rem));
        n = (n - 1) / 26;
    }
    return name;
}

struct XlsxCell {
    bool isNumber = false;
    bool isEmpty = true;
    double numVal = 0.0;
    QString strVal;

    static XlsxCell text(const QString &s) {
        XlsxCell c;
        c.isEmpty = false;
        c.isNumber = false;
        c.strVal = s;
        return c;
    }

    static XlsxCell number(double v) {
        if (!std::isfinite(v)) return empty();
        XlsxCell c;
        c.isEmpty = false;
        c.isNumber = true;
        c.numVal = v;
        return c;
    }

    static XlsxCell empty() {
        return XlsxCell{};
    }
};

QByteArray buildWorksheetXml(const QList<QList<XlsxCell>> &rows) {
    QString xml;
    xml.reserve(rows.size() * 256 + 1024);
    xml += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
                          "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">");

    int maxCols = 0;
    for (const auto &r : rows) {
        if (r.size() > maxCols) maxCols = r.size();
    }
    if (maxCols > 0) {
        xml += QStringLiteral("<cols>");
        for (int c = 0; c < maxCols; ++c) {
            const int width = (c == 0) ? 24 : 15;
            xml += QStringLiteral("<col min=\"%1\" max=\"%1\" width=\"%2\" customWidth=\"1\"/>")
                       .arg(c + 1)
                       .arg(width);
        }
        xml += QStringLiteral("</cols>");
    }

    xml += QStringLiteral("<sheetData>");
    for (int rIdx = 0; rIdx < rows.size(); ++rIdx) {
        const int rowNum = rIdx + 1;
        xml += QStringLiteral("<row r=\"%1\">").arg(rowNum);
        const auto &row = rows[rIdx];
        for (int cIdx = 0; cIdx < row.size(); ++cIdx) {
            const XlsxCell &cell = row[cIdx];
            if (cell.isEmpty) continue;
            const QString ref = excelColName(cIdx + 1) + QString::number(rowNum);
            if (cell.isNumber) {
                xml += QStringLiteral("<c r=\"%1\"><v>%2</v></c>")
                           .arg(ref, QString::number(cell.numVal, 'g', 6));
            } else {
                xml += QStringLiteral("<c r=\"%1\" t=\"inlineStr\"><is><t>%2</t></is></c>")
                           .arg(ref, xmlEscape(cell.strVal));
            }
        }
        xml += QStringLiteral("</row>");
    }
    xml += QStringLiteral("</sheetData></worksheet>");
    return xml.toUtf8();
}

QString csvEscapeField(const QString &s) {
    if (s.contains(QLatin1Char(',')) || s.contains(QLatin1Char('"')) ||
        s.contains(QLatin1Char('\n')) || s.contains(QLatin1Char('\r'))) {
        QString q = s;
        q.replace(QStringLiteral("\""), QStringLiteral("\"\""));
        return QStringLiteral("\"%1\"").arg(q);
    }
    return s;
}

bool isGeneExpressed(const GeneRecord &g, const QHash<QString, GeneExpressionResult> &exprMap) {
    if (!exprMap.contains(g.geneId)) return false;
    const GeneExpressionResult &res = exprMap.value(g.geneId);
    if (!res.found || res.points.isEmpty()) return false;
    return res.maxValue() > 0.0;
}

bool exportCsvTargetFormat(
    const QString &filepath,
    const QList<GeneRecord> &genes,
    const QHash<QString, GeneExpressionResult> &exprMap,
    const QStringList &conditionLabels,
    QString *errorOut
) {
    QFile f(filepath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = f.errorString();
        return false;
    }
    f.write("\xEF\xBB\xBF");

    auto writeRow = [&f](const QStringList &cols) {
        QStringList esc;
        esc.reserve(cols.size());
        for (const QString &c : cols) esc.append(csvEscapeField(c));
        f.write((esc.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8());
    };

    QStringList headers;
    headers.append(QStringLiteral("基因"));
    for (const QString &lbl : conditionLabels) headers.append(lbl);
    for (const QString &lbl : conditionLabels) headers.append(lbl + QStringLiteral(" (SD)"));
    writeRow(headers);

    const int totalDataCols = conditionLabels.size() * 2;

    for (const GeneRecord &g : genes) {
        QStringList row;
        row.append(g.geneId);

        if (isGeneExpressed(g, exprMap)) {
            const GeneExpressionResult &res = exprMap.value(g.geneId);
            QHash<QString, ExpressionPoint> ptMap;
            for (const ExpressionPoint &pt : res.points) ptMap.insert(pt.label, pt);

            for (const QString &lbl : conditionLabels) {
                row.append(ptMap.contains(lbl) ? QString::number(ptMap.value(lbl).value, 'g', 6) : QString());
            }
            for (const QString &lbl : conditionLabels) {
                row.append(ptMap.contains(lbl) ? QString::number(ptMap.value(lbl).std, 'g', 6) : QString());
            }
        } else {
            row.append(QStringLiteral("--"));
            for (int k = 1; k < totalDataCols; ++k) {
                row.append(QString());
            }
        }
        writeRow(row);
    }

    f.close();
    return true;
}

bool exportXlsxTargetFormat(
    const QString &filepath,
    const IntervalSpec &spec,
    const QList<GeneRecord> &genes,
    const QHash<QString, GeneExpressionResult> &exprMap,
    const QStringList &conditionLabels,
    QString *errorOut
) {
    QList<QList<XlsxCell>> sheetRows;

    // Row 1: 基因 | cond1..condN | cond1 (SD)..condN (SD)
    QList<XlsxCell> headerRow;
    headerRow.append(XlsxCell::text(QStringLiteral("基因")));
    for (const QString &lbl : conditionLabels) {
        headerRow.append(XlsxCell::text(lbl));
    }
    for (const QString &lbl : conditionLabels) {
        headerRow.append(XlsxCell::text(lbl + QStringLiteral(" (SD)")));
    }
    sheetRows.append(headerRow);

    for (const GeneRecord &g : genes) {
        QList<XlsxCell> row;
        row.append(XlsxCell::text(g.geneId));

        if (isGeneExpressed(g, exprMap)) {
            const GeneExpressionResult &res = exprMap.value(g.geneId);
            QHash<QString, ExpressionPoint> ptMap;
            for (const ExpressionPoint &pt : res.points) ptMap.insert(pt.label, pt);

            for (const QString &lbl : conditionLabels) {
                row.append(ptMap.contains(lbl) ? XlsxCell::number(ptMap.value(lbl).value) : XlsxCell::empty());
            }
            for (const QString &lbl : conditionLabels) {
                row.append(ptMap.contains(lbl) ? XlsxCell::number(ptMap.value(lbl).std) : XlsxCell::empty());
            }
        } else {
            // 与参考表格完全一致：第 B 列填 "--"，后续列留空
            row.append(XlsxCell::text(QStringLiteral("--")));
        }
        sheetRows.append(row);
    }

    const QString sheetTitle = sanitizeSheetName(
        QStringLiteral("%1_%2-%3").arg(spec.chrom).arg(spec.expStartBp).arg(spec.expEndBp)
    );

    const QByteArray contentTypesXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "</Types>";

    const QByteArray rootRelsXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "</Relationships>";

    const QByteArray workbookXml = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets>"
        "<sheet name=\"%1\" sheetId=\"1\" r:id=\"rId1\"/>"
        "</sheets></workbook>"
    ).arg(xmlEscape(sheetTitle)).toUtf8();

    const QByteArray workbookRelsXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "</Relationships>";

    const QByteArray stylesXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<fonts count=\"1\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
        "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill></fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/></cellXfs>"
        "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
        "</styleSheet>";

    QList<ZipEntry> entries = {
        {"[Content_Types].xml", contentTypesXml},
        {"_rels/.rels", rootRelsXml},
        {"xl/workbook.xml", workbookXml},
        {"xl/_rels/workbook.xml.rels", workbookRelsXml},
        {"xl/styles.xml", stylesXml},
        {"xl/worksheets/sheet1.xml", buildWorksheetXml(sheetRows)}
    };

    return writeStoredZip(filepath, entries, errorOut);
}

} // namespace

bool DataExporter::exportExpressionData(
    const QString &filepath,
    const IntervalSpec &spec,
    const QList<GeneRecord> &genes,
    const QHash<QString, GeneExpressionResult> &exprMap,
    QString *errorOut
) {
    QStringList conditionLabels;
    QSet<QString> seen;
    for (const GeneRecord &g : genes) {
        if (!exprMap.contains(g.geneId)) continue;
        const GeneExpressionResult &res = exprMap.value(g.geneId);
        for (const ExpressionPoint &pt : res.points) {
            if (!seen.contains(pt.label)) {
                seen.insert(pt.label);
                conditionLabels.append(pt.label);
            }
        }
    }

    if (filepath.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)) {
        return exportCsvTargetFormat(filepath, genes, exprMap, conditionLabels, errorOut);
    }
    return exportXlsxTargetFormat(filepath, spec, genes, exprMap, conditionLabels, errorOut);
}

bool DataExporter::exportHeatmapTable(
    const QString &filepath,
    const QString &sheetTitle,
    const QStringList &sampleLabels,
    const QList<QPair<QString, QString>> &geneIdAndRemarks,
    const QList<QVector<double>> &matrixValues,
    const QList<QVector<bool>> &matrixHasVal,
    QString *errorOut
) {
    if (filepath.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)) {
        QFile f(filepath);
        if (!f.open(QIODevice::WriteOnly)) {
            if (errorOut) *errorOut = f.errorString();
            return false;
        }
        f.write("\xEF\xBB\xBF");

        auto writeRow = [&f](const QStringList &cols) {
            QStringList esc;
            esc.reserve(cols.size());
            for (const QString &c : cols) esc.append(csvEscapeField(c));
            f.write((esc.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8());
        };

        QStringList headers = {QStringLiteral("基因"), QStringLiteral("备注")};
        headers.append(sampleLabels);
        writeRow(headers);

        for (int r = 0; r < geneIdAndRemarks.size(); ++r) {
            QStringList row = {geneIdAndRemarks[r].first, geneIdAndRemarks[r].second};
            const QVector<double> &vals = (r < matrixValues.size()) ? matrixValues[r] : QVector<double>{};
            const QVector<bool> &has = (r < matrixHasVal.size()) ? matrixHasVal[r] : QVector<bool>{};
            for (int c = 0; c < sampleLabels.size(); ++c) {
                if (c < has.size() && has[c]) {
                    row.append(QString::number(vals[c], 'g', 6));
                } else {
                    row.append(QString());
                }
            }
            writeRow(row);
        }
        f.close();
        return true;
    }

    QList<QList<XlsxCell>> sheetRows;
    QList<XlsxCell> headerRow = {
        XlsxCell::text(QStringLiteral("基因")),
        XlsxCell::text(QStringLiteral("备注"))
    };
    for (const QString &lbl : sampleLabels) {
        headerRow.append(XlsxCell::text(lbl));
    }
    sheetRows.append(headerRow);

    for (int r = 0; r < geneIdAndRemarks.size(); ++r) {
        QList<XlsxCell> row = {
            XlsxCell::text(geneIdAndRemarks[r].first),
            geneIdAndRemarks[r].second.isEmpty() ? XlsxCell::empty() : XlsxCell::text(geneIdAndRemarks[r].second)
        };
        const QVector<double> &vals = (r < matrixValues.size()) ? matrixValues[r] : QVector<double>{};
        const QVector<bool> &has = (r < matrixHasVal.size()) ? matrixHasVal[r] : QVector<bool>{};
        for (int c = 0; c < sampleLabels.size(); ++c) {
            if (c < has.size() && has[c]) {
                row.append(XlsxCell::number(vals[c]));
            } else {
                row.append(XlsxCell::empty());
            }
        }
        sheetRows.append(row);
    }

    const QString safeTitle = sanitizeSheetName(sheetTitle);
    const QByteArray contentTypesXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-package.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-package.spreadsheetml.styles+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-package.spreadsheetml.worksheet+xml\"/>"
        "</Types>";
    const QByteArray rootRelsXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
        "</Relationships>";
    const QByteArray workbookXml = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets>"
        "<sheet name=\"%1\" sheetId=\"1\" r:id=\"rId1\"/>"
        "</sheets></workbook>"
    ).arg(xmlEscape(safeTitle)).toUtf8();
    const QByteArray workbookRelsXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "</Relationships>";
    const QByteArray stylesXml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<fonts count=\"1\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
        "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill></fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/></cellXfs>"
        "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
        "</styleSheet>";

    QList<ZipEntry> entries = {
        {"[Content_Types].xml", contentTypesXml},
        {"_rels/.rels", rootRelsXml},
        {"xl/workbook.xml", workbookXml},
        {"xl/_rels/workbook.xml.rels", workbookRelsXml},
        {"xl/styles.xml", stylesXml},
        {"xl/worksheets/sheet1.xml", buildWorksheetXml(sheetRows)}
    };

    return writeStoredZip(filepath, entries, errorOut);
}
