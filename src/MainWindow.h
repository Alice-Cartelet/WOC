#pragma once

#include "WheatOmicsClient.h"
#include "WheatOmicsTypes.h"
#include "Widgets.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <functional>

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(bool autoLoad = true, QWidget *parent = nullptr);

    WheatOmicsClient *apiClient() const { return m_client; }
    GenomicIntervalTrackWidget *trackWidget() const { return m_trackWidget; }
    ExpressionBarChartWidget *barChartWidget() const { return m_barChart; }
    ExpressionHeatmapWidget *heatmapWidget() const { return m_heatmapWidget; }
    CanvasScrollArea *heatmapScrollArea() const { return m_scrollHeatmap; }
    QTableWidget *genesTable() const { return m_tableGenes; }
    QTableWidget *singleExprTable() const { return m_tableSingleExpr; }
    QDoubleSpinBox *expandSpinBox() const { return m_spinExpand; }
    QComboBox *chromComboBox() const { return m_comboChrom; }
    QProgressBar *downloadProgressBar() const { return m_dlProgressBar; }
    QProgressBar *statusProgressBar() const { return m_progressBar; }
    QString currentProjectId() const;
    static QString buildJBrowseUrlForGene(const GeneRecord &gene);
    void applyTestState(
        const IntervalSpec &spec,
        const QList<GeneRecord> &genes,
        const QList<ExpressionProject> &projects,
        const QHash<QString, GeneExpressionResult> &exprMap
    );

public slots:
    void onSearchClicked();
    void selectGeneById(const QString &geneId);
    void openGeneInJBrowse(const QString &geneId);
    void onDownloadAllExpressions();
    void onOpenHeatmapPage();

private:
    void onTrackGeneHovered(const QString &geneId);
    void syncGeneDetailEverywhere(const GeneRecord &updatedGene);
    void buildUi();
    QWidget *buildMainQueryPage();
    QWidget *buildHeatmapEditorPage();
    void installWheelGuard(QWidget *w);

    void normalizeCoordBoxes();
    bool buildSpecFromInputs(IntervalSpec &outSpec) const;

    void seedDefaultProject();
    void loadProjectsAsync();
    void filterProjectCombo();
    bool currentProject(ExpressionProject &outProj) const;
    void onProjectChanged();

    void refreshGeneTable();
    void onTableGeneSelected();
    void updateGeneInfoCard(const GeneRecord &gene);
    void loadSingleGeneExpression(const GeneRecord &gene);
    void populateSingleExprTable(bool hasRes, const GeneExpressionResult &res);

    void runBatchExpressionFetch(
        const QList<GeneRecord> &genes,
        const ExpressionProject &project,
        std::function<void(const QHash<QString, GeneExpressionResult> &)> afterCb
    );
    void updateBatchProgressUi(int done, int total, bool finished);

    void syncHeatmapConfigFromControls();
    void applyHeatmapPreset(int presetIdx);
    void pickHeatmapColor(QColor &targetColor, QPushButton *btn, bool markCustom);
    static void updateColorButtonSwatch(QPushButton *btn, const QColor &c);

    void refreshHeatmapGeneAndSampleControls();
    void refreshHeatmapStatsLabel();
    QString selectedHeatmapGeneId() const;
    void deleteSelectedHeatmapGenes();
    void moveSelectedHeatmapGene(int delta);
    void toggleSelectedHeatmapStar();
    void onHeatmapGeneTableItemChanged(QTableWidgetItem *item);
    void onHeatmapSampleItemChanged(QListWidgetItem *item);
    void exportHeatmapTable();

    void copyGeneIds();
    void exportSingleGeneCsv();
    void saveBarChartPng();
    void saveHeatmapPng();
    void openGeneLink(bool isJbrowse);
    void showError(const QString &msg);

    WheatOmicsClient *m_client = nullptr;
    QObject *m_wheelGuard = nullptr;

    bool m_hasCurrentSpec = false;
    IntervalSpec m_currentSpec;
    QList<GeneRecord> m_allGenes;
    QList<GeneRecord> m_filteredGenes;
    bool m_hasSelectedGene = false;
    GeneRecord m_selectedGene;

    QList<ExpressionProject> m_allProjects;
    QList<ExpressionProject> m_visibleProjects;
    QHash<QString, GeneExpressionResult> m_batchExprCache;
    QString m_batchExprProjectId;

    // 顶层双页面标签：区间表达 | 热图
    QTabWidget *m_mainPages = nullptr;

    // 页面 1：区间查询与单基因表达
    QComboBox *m_comboChrom = nullptr;
    QLineEdit *m_editStart = nullptr;
    QLineEdit *m_editEnd = nullptr;
    QDoubleSpinBox *m_spinExpand = nullptr;
    QPushButton *m_btnSearch = nullptr;

    GenomicIntervalTrackWidget *m_trackWidget = nullptr;

    QLineEdit *m_editGeneFilter = nullptr;
    QLabel *m_lblGeneCount = nullptr;
    QTableWidget *m_tableGenes = nullptr;

    QComboBox *m_comboProjGroup = nullptr;
    QLineEdit *m_editProjSearch = nullptr;
    QComboBox *m_comboProject = nullptr;

    QPushButton *m_btnDownloadAll = nullptr;
    QPushButton *m_btnGotoHeatmap = nullptr;
    QProgressBar *m_dlProgressBar = nullptr;
    QProgressBar *m_progressBar = nullptr;
    int m_progressToken = 0;

    QFrame *m_frameGeneInfo = nullptr;
    QLabel *m_lblSelGeneTitle = nullptr;
    QLabel *m_lblSelGeneDesc = nullptr;
    QPushButton *m_btnOpenJbrowse = nullptr;
    QPushButton *m_btnOpenEnsembl = nullptr;

    QTabWidget *m_tabsSingleExpr = nullptr;
    ExpressionBarChartWidget *m_barChart = nullptr;
    QTableWidget *m_tableSingleExpr = nullptr;

    // 页面 2：热图编辑器（工具栏 + 基因与备注页 + 外观与配色页）
    HeatmapConfig m_heatCfg;
    QPushButton *m_btnRefreshHeatmap = nullptr;
    QPushButton *m_btnRestoreHeat = nullptr;
    QLabel *m_lblHeatmapStats = nullptr;

    // 基因与备注页
    QLineEdit *m_editHeatGeneSearch = nullptr;
    QTableWidget *m_tableHeatGenes = nullptr;
    QComboBox *m_comboHeatSort = nullptr;
    QListWidget *m_listHeatSamples = nullptr;
    bool m_syncingHeatLists = false;

    // 外观与配色页
    QCheckBox *m_chkHideUnexpressed = nullptr;
    QDoubleSpinBox *m_spinFilterThreshold = nullptr;
    QComboBox *m_comboHeatTransform = nullptr;

    QCheckBox *m_chkCustomRange = nullptr;
    QDoubleSpinBox *m_spinRangeMin = nullptr;
    QDoubleSpinBox *m_spinRangeMax = nullptr;

    QComboBox *m_comboPalette = nullptr;
    QCheckBox *m_chkReversePalette = nullptr;
    QPushButton *m_btnColorLow = nullptr;
    QPushButton *m_btnColorMid = nullptr;
    QPushButton *m_btnColorHigh = nullptr;
    QPushButton *m_btnColorMissing = nullptr;

    QLineEdit *m_editHeatTitle = nullptr;
    QComboBox *m_comboHeatLabelFmt = nullptr;
    QComboBox *m_comboHeatLabelSide = nullptr;
    QCheckBox *m_chkShowValues = nullptr;
    QSpinBox *m_spinDecimals = nullptr;
    QCheckBox *m_chkShowGrid = nullptr;
    QPushButton *m_btnGridColor = nullptr;
    QCheckBox *m_chkShowLegend = nullptr;
    QSpinBox *m_spinCellW = nullptr;
    QSpinBox *m_spinCellH = nullptr;
    QSpinBox *m_spinFontSize = nullptr;
    QSpinBox *m_spinLabelAngle = nullptr;

    CanvasScrollArea *m_scrollHeatmap = nullptr;
    ExpressionHeatmapWidget *m_heatmapWidget = nullptr;
};
