#pragma once

#include "WheatOmicsTypes.h"

#include <QColor>
#include <QHash>
#include <QImage>
#include <QPair>
#include <QPoint>
#include <QProxyStyle>
#include <QRectF>
#include <QScrollArea>
#include <QSet>
#include <QSize>
#include <QStringList>
#include <QVector>
#include <QWidget>
#include <functional>

class ModernControlStyle : public QProxyStyle {
    Q_OBJECT
public:
    ModernControlStyle();

    void polish(QWidget *widget) override;
    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const override;
    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex *opt, SubControl sc, const QWidget *widget) const override;
    SubControl hitTestComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, const QPoint &pt, const QWidget *widget) const override;
    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *painter, const QWidget *widget) const override;
};

class CanvasScrollArea : public QScrollArea {
    Q_OBJECT
public:
    explicit CanvasScrollArea(QWidget *parent = nullptr);

    void setCanvasWidget(QWidget *canvas, std::function<QSize()> desiredSizeFn);
    void syncCanvasGeometry();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QWidget *m_canvas = nullptr;
    std::function<QSize()> m_desiredSizeFn;
};

class GenomicIntervalTrackWidget : public QWidget {
    Q_OBJECT
public:
    explicit GenomicIntervalTrackWidget(QWidget *parent = nullptr);

    void setData(bool hasSpec, const IntervalSpec &spec, const QList<GeneRecord> &genes, const QString &selectedGeneId = QString());
    void setSelectedGene(const QString &geneId);
    void updateGeneRecord(const GeneRecord &gene);
    static QString buildGeneTooltipHtml(const GeneRecord &gene);

signals:
    void geneClicked(const QString &geneId);
    void geneHovered(const QString &geneId);
    void geneDoubleClicked(const QString &geneId);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    bool m_hasSpec = false;
    IntervalSpec m_spec;
    QList<GeneRecord> m_genes;
    QString m_selectedGeneId;
    QString m_hoveredGeneId;
    QPoint m_lastHoverGlobalPos;
    QList<QPair<QRectF, GeneRecord>> m_hitBoxes;
};

class ExpressionBarChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit ExpressionBarChartWidget(QWidget *parent = nullptr);

    void setLoading(const QString &geneId);
    void setExpression(const QString &geneId, bool hasResult, const GeneExpressionResult &result);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    QString m_geneId;
    QList<ExpressionPoint> m_points;
    bool m_found = false;
    bool m_loading = false;
    int m_hoveredIdx = -1;
    QList<QRectF> m_barHitRects;
};

enum class HeatmapTransform {
    Log2Plus1 = 0,
    Log10Plus1 = 1,
    RawValue = 2,
    RowZScore = 3,
    RowMinMax = 4
};

enum class HeatmapSortMode {
    ByPosition = 0,
    ByMaxDesc = 1,
    ByMeanDesc = 2,
    HierarchicalCluster = 3,
    ManualOrder = 4
};

enum class HeatmapLabelFormat {
    IdAndRemark = 0,
    RemarkOrId = 1,
    IdOnly = 2
};

enum class HeatmapLabelSide {
    Left = 0,
    Right = 1
};

struct HeatmapConfig {
    bool hideUnexpressed = false;
    double filterMaxThreshold = 0.0;

    HeatmapTransform transform = HeatmapTransform::Log2Plus1;
    bool customRange = false;
    double rangeMin = 0.0;
    double rangeMax = 10.0;

    QColor colorLow = QColor(0xF8, 0xFA, 0xFC);
    QColor colorMid = QColor(0xFB, 0x92, 0x3C);
    QColor colorHigh = QColor(0xB9, 0x1C, 0x1C);
    QColor colorMissing = QColor(0xF1, 0xF5, 0xF9);
    bool reversePalette = false;

    QColor gridColor = QColor(0xE2, 0xE8, 0xF0);
    QString title;
    HeatmapSortMode sortMode = HeatmapSortMode::ByPosition;
    HeatmapLabelFormat labelFormat = HeatmapLabelFormat::IdAndRemark;
    HeatmapLabelSide labelSide = HeatmapLabelSide::Left;

    bool showValues = false;
    int valueDecimals = 2;
    bool showGrid = true;
    bool showLegend = true;

    int cellWidth = 36;
    int cellHeight = 24;
    int fontSize = 9;
    int labelAngle = 45;
};

class ExpressionHeatmapWidget : public QWidget {
    Q_OBJECT
public:
    explicit ExpressionHeatmapWidget(QWidget *parent = nullptr);

    void setConfig(const HeatmapConfig &cfg);
    const HeatmapConfig &config() const { return m_cfg; }

    void setMatrix(
        const QList<GeneRecord> &genes,
        const QHash<QString, GeneExpressionResult> &exprMap,
        bool resetExcludedGenes = false
    );

    void setGeneRemark(const QString &geneId, const QString &remark);
    QString geneRemark(const QString &geneId) const;
    const QHash<QString, QString> &allGeneRemarks() const { return m_geneRemarks; }
    void clearAllRemarks();

    void setGeneExcluded(const QString &geneId, bool excluded);
    bool isGeneExcluded(const QString &geneId) const;
    void removeGenes(const QStringList &geneIds);
    void restoreAllExcluded();

    void setSampleExcluded(const QString &sample, bool excluded);
    bool isSampleExcluded(const QString &sample) const;
    void setAllSamplesExcluded(bool excluded);
    void invertSampleSelection();
    QStringList allSampleLabels() const { return m_allLabels; }

    void toggleGeneStarred(const QString &geneId);
    bool isGeneStarred(const QString &geneId) const;

    void moveGeneRow(const QString &geneId, int delta);
    void setSelectedGene(const QString &geneId);
    QString selectedGeneId() const { return m_selectedGeneId; }

    int visibleRowCount() const { return m_rows.size(); }
    int totalGeneCount() const { return m_rawGenes.size(); }
    int visibleColCount() const { return m_labels.size(); }
    int totalColCount() const { return m_allLabels.size(); }
    bool hasExclusions() const { return !m_excludedGenes.isEmpty() || !m_excludedSamples.isEmpty(); }
    const QList<GeneRecord> &rawGenes() const { return m_rawGenes; }

    void extractVisibleTable(
        QStringList &outSamples,
        QList<QPair<QString, QString>> &outGeneAndRemarks,
        QList<QVector<double>> &outVals,
        QList<QVector<bool>> &outHas
    ) const;

    QPair<double, double> autoDataRange() const { return {m_autoMin, m_autoMax}; }
    QSize desiredCanvasSize() const { return m_desiredSize; }
    QImage renderToImage(double scale = 2.0);

signals:
    void geneClicked(const QString &geneId);
    void autoRangeChanged(double minVal, double maxVal);
    void desiredSizeChanged();
    void editStateChanged();
    void exportImageRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void rebuildComputedMatrix();
    void drawHeatmap(QPainter &p, const QSize &canvasSize);
    QColor mapColor(double norm) const;
    QString formatRowLabel(const GeneRecord &g) const;

    struct RowData {
        GeneRecord gene;
        double maxRaw = 0.0;
        double meanRaw = 0.0;
        QVector<bool> hasVal;
        QVector<double> rawVal;
        QVector<double> dispVal;
    };

    HeatmapConfig m_cfg;
    QList<GeneRecord> m_rawGenes;
    QHash<QString, GeneExpressionResult> m_exprMap;

    QSet<QString> m_excludedGenes;
    QSet<QString> m_excludedSamples;
    QHash<QString, QString> m_geneRemarks;
    QSet<QString> m_starredGenes;
    QStringList m_manualGeneOrder;
    QString m_selectedGeneId;

    QStringList m_allLabels;
    QStringList m_labels;
    QList<RowData> m_rows;
    double m_autoMin = 0.0;
    double m_autoMax = 1.0;
    int m_leftMargin = 185;
    int m_topMargin = 96;
    int m_titleH = 0;
    int m_legendBandH = 36;
    QSize m_desiredSize{380, 240};
    QList<QPair<QRectF, GeneRecord>> m_rowRects;
};
