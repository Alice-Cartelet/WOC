#include "MainWindow.h"
#include "DataExporter.h"
#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QColorDialog>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QMessageBox>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSizePolicy>
#include <QSplitter>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
namespace {
class WheelGuardFilter : public QObject {
public:
    explicit WheelGuardFilter(QObject *parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Wheel) {
            if (auto *w = qobject_cast<QWidget *>(watched)) {
                if (!w->hasFocus()) {
                    event->ignore();
                    return true;
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

class NumericTableItem : public QTableWidgetItem {
public:
    NumericTableItem(const QString &text, double sortVal)
        : QTableWidgetItem(text)
        , m_sortVal(sortVal)
    {}

    bool operator<(const QTableWidgetItem &other) const override {
        const auto *numOther = dynamic_cast<const NumericTableItem *>(&other);
        if (numOther) {
            return m_sortVal < numOther->m_sortVal;
        }
        return QTableWidgetItem::operator<(other);
    }

private:
    double m_sortVal = 0.0;
};

QString appStyleSheet() {
    return QStringLiteral(R"(
QMainWindow, QWidget {
    font-family: "Microsoft YaHei", "Segoe UI", sans-serif;
    font-size: 13px;
    color: #1E293B;
}
QGroupBox {
    font-weight: bold;
    border: 1px solid #CBD5E1;
    border-radius: 5px;
    margin-top: 8px;
    padding-top: 8px;
    background-color: #F8FAFC;
}
QGroupBox::title {
    subcontrol-origin: margin;
    left: 10px;
    padding: 0 4px;
    color: #0F172A;
}
QLineEdit {
    border: 1px solid #CBD5E1;
    border-radius: 4px;
    padding: 3px 7px;
    background-color: #FFFFFF;
    min-height: 22px;
}
QLineEdit:focus {
    border: 1.5px solid #2563EB;
}
QAbstractSpinBox QLineEdit {
    border: none;
    background: transparent;
    padding: 0px 2px;
    min-height: 0px;
}
QComboBox QAbstractItemView {
    border: 1px solid #CBD5E1;
    border-radius: 4px;
    background-color: #FFFFFF;
    selection-background-color: #DBEAFE;
    selection-color: #1D4ED8;
    outline: 0px;
    padding: 2px;
}
QPushButton {
    border: 1px solid #CBD5E1;
    border-radius: 4px;
    padding: 4px 10px;
    background-color: #FFFFFF;
    color: #1E293B;
    min-height: 22px;
}
QPushButton:hover {
    background-color: #F1F5F9;
    border-color: #94A3B8;
}
QPushButton:pressed {
    background-color: #E2E8F0;
}
QPushButton#primaryBtn {
    background-color: #2563EB;
    border-color: #1D4ED8;
    color: #FFFFFF;
    font-weight: bold;
    padding: 4px 14px;
}
QPushButton#primaryBtn:hover {
    background-color: #1D4ED8;
}
QPushButton#primaryBtn:pressed {
    background-color: #1E40AF;
}
QPushButton#primaryBtn:disabled {
    background-color: #93C5FD;
    border-color: #93C5FD;
}
QPushButton#exportBtn {
    background-color: #16A34A;
    border-color: #15803D;
    color: #FFFFFF;
    font-weight: bold;
    padding: 4px 14px;
}
QPushButton#exportBtn:hover {
    background-color: #15803D;
}
QPushButton#exportBtn:pressed {
    background-color: #166534;
}
QPushButton#exportBtn:disabled {
    background-color: #86EFAC;
    border-color: #86EFAC;
}
QPushButton#dangerBtn {
    background-color: #FEF2F2;
    border-color: #FCA5A5;
    color: #B91C1C;
}
QPushButton#dangerBtn:hover {
    background-color: #FEE2E2;
}
QPushButton#dangerBtn:pressed {
    background-color: #FECACA;
}
QTableWidget, QListWidget {
    border: 1px solid #CBD5E1;
    border-radius: 4px;
    background-color: #FFFFFF;
    gridline-color: #E2E8F0;
    selection-background-color: #DBEAFE;
    selection-color: #0F172A;
}
QHeaderView::section {
    background-color: #F1F5F9;
    color: #334155;
    font-weight: bold;
    padding: 4px 6px;
    border: none;
    border-right: 1px solid #E2E8F0;
    border-bottom: 1px solid #CBD5E1;
}
QTabWidget::pane {
    border: 1px solid #CBD5E1;
    border-radius: 4px;
    background-color: #FFFFFF;
}
QTabBar::tab {
    background-color: #F1F5F9;
    border: 1px solid #CBD5E1;
    border-bottom: none;
    padding: 6px 14px;
    margin-right: 2px;
    border-top-left-radius: 4px;
    border-top-right-radius: 4px;
}
QTabBar::tab:selected {
    background-color: #FFFFFF;
    color: #2563EB;
    font-weight: bold;
}
QProgressBar {
    border: 1px solid #93C5FD;
    border-radius: 4px;
    background-color: #EFF6FF;
    color: #0F172A;
    text-align: center;
    font-size: 12px;
    font-weight: bold;
    min-height: 18px;
}
QProgressBar::chunk {
    background-color: #60A5FA;
    border-radius: 3px;
}
)");
}

} // namespace

MainWindow::MainWindow(bool autoLoad, QWidget *parent)
    : QMainWindow(parent)
    , m_client(new WheatOmicsClient(this))
    , m_wheelGuard(new WheelGuardFilter(this))
{
    setWindowTitle(QStringLiteral("WOC基因表达批量查询工具-By Alicecartelet"));
    setStyleSheet(appStyleSheet());
    setMinimumSize(780, 480);

    buildUi();
    seedDefaultProject();

    const QRect avail = QGuiApplication::primaryScreen()
                            ? QGuiApplication::primaryScreen()->availableGeometry()
                            : QRect(0, 0, 1280, 744);
    const int initW = std::clamp(avail.width() - 80, 780, 1220);
    const int initH = std::clamp(avail.height() - 56, 480, 760);
    resize(initW, initH);
    move(avail.x() + (avail.width() - initW) / 2, avail.y() + (avail.height() - initH) / 2);

    if (autoLoad) {
        loadProjectsAsync();
    }
}

void MainWindow::installWheelGuard(QWidget *w) {
    if (!w) return;
    w->setFocusPolicy(Qt::StrongFocus);
    w->installEventFilter(m_wheelGuard);
}

void MainWindow::seedDefaultProject() {
    ExpressionProject defProj;
    defProj.id = WheatOmicsClient::defaultProjectId();
    defProj.description = QStringLiteral("Chinese Spring - developmental transcriptome - root, stem, leaf, spike and grain (paired)");
    defProj.group = QStringLiteral("wheat developmental tissues");
    m_allProjects = {defProj};
    filterProjectCombo();
}

QString MainWindow::currentProjectId() const {
    ExpressionProject p;
    return currentProject(p) ? p.id : QString();
}

void MainWindow::buildUi() {
    m_mainPages = new QTabWidget(this);
    m_mainPages->setDocumentMode(false);
    setCentralWidget(m_mainPages);

    m_mainPages->addTab(buildMainQueryPage(), QStringLiteral("区间表达"));
    m_mainPages->addTab(buildHeatmapEditorPage(), QStringLiteral("热图"));

    connect(m_mainPages, &QTabWidget::currentChanged, this, [this](int idx) {
        if (idx == 1 && !m_allGenes.isEmpty()) {
            ExpressionProject proj;
            if (currentProject(proj) && (m_batchExprCache.isEmpty() || m_batchExprProjectId != proj.id)) {
                runBatchExpressionFetch(m_allGenes, proj, nullptr);
            }
        }
    });

    m_progressBar = new QProgressBar(this);
    m_progressBar->setFixedWidth(220);
    m_progressBar->setFixedHeight(18);
    m_progressBar->setTextVisible(true);
    m_progressBar->setVisible(false);
    statusBar()->addPermanentWidget(m_progressBar);
    statusBar()->showMessage(QStringLiteral("就绪"));
}

QWidget *MainWindow::buildMainQueryPage() {
    auto *page = new QWidget();
    auto *rootLayout = new QVBoxLayout(page);
    rootLayout->setContentsMargins(8, 8, 8, 8);
    rootLayout->setSpacing(6);

    auto *topFrame = new QFrame(page);
    topFrame->setStyleSheet(QStringLiteral(
        "QFrame { background-color: #F8FAFC; border: 1px solid #CBD5E1; border-radius: 5px; }"
        "QLabel { border: none; font-weight: bold; }"
    ));
    auto *topBar = new QHBoxLayout(topFrame);
    topBar->setContentsMargins(10, 6, 10, 6);
    topBar->setSpacing(8);

    topBar->addWidget(new QLabel(QStringLiteral("染色体:")));
    m_comboChrom = new QComboBox();
    for (const QString &ch : wheatChromosomes()) {
        m_comboChrom->addItem(ch, ch);
    }
    m_comboChrom->setCurrentText(QStringLiteral("5A"));
    installWheelGuard(m_comboChrom);
    topBar->addWidget(m_comboChrom);

    topBar->addWidget(new QLabel(QStringLiteral("起始 (bp):")));
    m_editStart = new QLineEdit(QStringLiteral("12422220"));
    connect(m_editStart, &QLineEdit::editingFinished, this, &MainWindow::normalizeCoordBoxes);
    connect(m_editStart, &QLineEdit::returnPressed, this, &MainWindow::onSearchClicked);
    topBar->addWidget(m_editStart);

    topBar->addWidget(new QLabel(QStringLiteral("终止 (bp):")));
    m_editEnd = new QLineEdit(QStringLiteral("12900000"));
    connect(m_editEnd, &QLineEdit::returnPressed, this, &MainWindow::onSearchClicked);
    topBar->addWidget(m_editEnd);

    topBar->addWidget(new QLabel(QStringLiteral("扩展 (%):")));
    m_spinExpand = new QDoubleSpinBox();
    m_spinExpand->setRange(0.0, 5000.0);
    m_spinExpand->setDecimals(1);
    m_spinExpand->setSingleStep(1.0);
    m_spinExpand->setValue(0.0);
    m_spinExpand->setSuffix(QStringLiteral(" %"));
    m_spinExpand->setMinimumWidth(88);
    installWheelGuard(m_spinExpand);
    topBar->addWidget(m_spinExpand);

    m_btnSearch = new QPushButton(QStringLiteral("查询"));
    m_btnSearch->setObjectName(QStringLiteral("primaryBtn"));
    m_btnSearch->setCursor(Qt::PointingHandCursor);
    connect(m_btnSearch, &QPushButton::clicked, this, &MainWindow::onSearchClicked);
    topBar->addWidget(m_btnSearch);

    topBar->addStretch(1);
    rootLayout->addWidget(topFrame);

    m_trackWidget = new GenomicIntervalTrackWidget(page);
    connect(m_trackWidget, &GenomicIntervalTrackWidget::geneClicked, this, &MainWindow::selectGeneById);
    connect(m_trackWidget, &GenomicIntervalTrackWidget::geneHovered, this, &MainWindow::onTrackGeneHovered);
    connect(m_trackWidget, &GenomicIntervalTrackWidget::geneDoubleClicked, this, &MainWindow::openGeneInJBrowse);
    rootLayout->addWidget(m_trackWidget);

    auto *splitter = new QSplitter(Qt::Horizontal, page);
    splitter->setChildrenCollapsible(false);

    // 左侧：基因 + 位置（加宽以便完整显示基因 ID 与 bp 区间及滚动条）
    auto *leftBox = new QGroupBox(QStringLiteral("区间基因"), splitter);
    leftBox->setMinimumWidth(385);
    auto *leftLayout = new QVBoxLayout(leftBox);
    leftLayout->setContentsMargins(8, 10, 8, 8);
    leftLayout->setSpacing(6);

    auto *filterRow = new QHBoxLayout();
    m_editGeneFilter = new QLineEdit();
    m_editGeneFilter->setPlaceholderText(QStringLiteral("搜索基因..."));
    connect(m_editGeneFilter, &QLineEdit::textChanged, this, [this]() { refreshGeneTable(); });
    filterRow->addWidget(m_editGeneFilter, 1);

    m_lblGeneCount = new QLabel(QStringLiteral("0"));
    m_lblGeneCount->setStyleSheet(QStringLiteral("color: #475569; font-weight: bold;"));
    filterRow->addWidget(m_lblGeneCount);
    leftLayout->addLayout(filterRow);

    m_tableGenes = new QTableWidget(0, 2);
    m_tableGenes->setHorizontalHeaderLabels({QStringLiteral("基因"), QStringLiteral("位置")});
    m_tableGenes->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableGenes->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableGenes->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableGenes->setAlternatingRowColors(true);
    m_tableGenes->setSortingEnabled(true);
    m_tableGenes->verticalHeader()->setVisible(false);
    auto *gh = m_tableGenes->horizontalHeader();
    gh->setSectionResizeMode(0, QHeaderView::Interactive);
    m_tableGenes->setColumnWidth(0, 192);
    gh->setSectionResizeMode(1, QHeaderView::Stretch);
    connect(m_tableGenes, &QTableWidget::itemSelectionChanged, this, &MainWindow::onTableGeneSelected);
    leftLayout->addWidget(m_tableGenes, 1);

    auto *leftBtnRow = new QHBoxLayout();
    auto *btnCopyIds = new QPushButton(QStringLiteral("复制基因 ID"));
    connect(btnCopyIds, &QPushButton::clicked, this, &MainWindow::copyGeneIds);
    leftBtnRow->addWidget(btnCopyIds);
    leftBtnRow->addStretch(1);
    leftLayout->addLayout(leftBtnRow);

    splitter->addWidget(leftBox);

    // 右侧：表达查看与下载
    auto *rightBox = new QGroupBox(QStringLiteral("基因表达"), splitter);
    rightBox->setMinimumWidth(420);
    auto *rightLayout = new QVBoxLayout(rightBox);
    rightLayout->setContentsMargins(8, 10, 8, 8);
    rightLayout->setSpacing(6);

    auto *projFilterRow = new QHBoxLayout();
    projFilterRow->addWidget(new QLabel(QStringLiteral("分类:")));
    m_comboProjGroup = new QComboBox();
    m_comboProjGroup->addItem(QStringLiteral("全部"), QStringLiteral(""));
    m_comboProjGroup->addItem(QStringLiteral("组织发育"), QStringLiteral("wheat developmental tissues"));
    m_comboProjGroup->addItem(QStringLiteral("非生物胁迫"), QStringLiteral("wheat abiotic stresses"));
    m_comboProjGroup->addItem(QStringLiteral("生物胁迫"), QStringLiteral("wheat biotic interaction"));
    m_comboProjGroup->addItem(QStringLiteral("遗传材料"), QStringLiteral("wheat genetic material"));
    m_comboProjGroup->addItem(QStringLiteral("群体转录组"), QStringLiteral("wheat population"));
    installWheelGuard(m_comboProjGroup);
    connect(m_comboProjGroup, &QComboBox::currentIndexChanged, this, [this]() { filterProjectCombo(); });
    projFilterRow->addWidget(m_comboProjGroup);

    m_editProjSearch = new QLineEdit();
    m_editProjSearch->setPlaceholderText(QStringLiteral("搜索数据集..."));
    connect(m_editProjSearch, &QLineEdit::textChanged, this, [this]() { filterProjectCombo(); });
    projFilterRow->addWidget(m_editProjSearch, 1);
    rightLayout->addLayout(projFilterRow);

    auto *projSelRow = new QHBoxLayout();
    projSelRow->addWidget(new QLabel(QStringLiteral("数据集:")));
    m_comboProject = new QComboBox();
    m_comboProject->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_comboProject->setMinimumContentsLength(20);
    m_comboProject->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    installWheelGuard(m_comboProject);
    connect(m_comboProject, &QComboBox::currentIndexChanged, this, [this]() { onProjectChanged(); });
    projSelRow->addWidget(m_comboProject, 1);

    m_btnDownloadAll = new QPushButton(QStringLiteral("下载区间表达"));
    m_btnDownloadAll->setObjectName(QStringLiteral("exportBtn"));
    m_btnDownloadAll->setCursor(Qt::PointingHandCursor);
    connect(m_btnDownloadAll, &QPushButton::clicked, this, &MainWindow::onDownloadAllExpressions);
    projSelRow->addWidget(m_btnDownloadAll);

    m_btnGotoHeatmap = new QPushButton(QStringLiteral("热图"));
    m_btnGotoHeatmap->setCursor(Qt::PointingHandCursor);
    connect(m_btnGotoHeatmap, &QPushButton::clicked, this, &MainWindow::onOpenHeatmapPage);
    projSelRow->addWidget(m_btnGotoHeatmap);
    rightLayout->addLayout(projSelRow);

    m_dlProgressBar = new QProgressBar(rightBox);
    m_dlProgressBar->setFixedHeight(20);
    m_dlProgressBar->setTextVisible(true);
    m_dlProgressBar->setVisible(false);
    rightLayout->addWidget(m_dlProgressBar);

    m_frameGeneInfo = new QFrame();
    m_frameGeneInfo->setFixedHeight(52);
    m_frameGeneInfo->setStyleSheet(QStringLiteral(
        "QFrame { background-color: #F1F5F9; border: 1px solid #CBD5E1; border-radius: 4px; }"
    ));
    auto *infoLayout = new QVBoxLayout(m_frameGeneInfo);
    infoLayout->setContentsMargins(8, 4, 8, 4);
    infoLayout->setSpacing(2);

    auto *infoTop = new QHBoxLayout();
    m_lblSelGeneTitle = new QLabel(QStringLiteral("-"));
    m_lblSelGeneTitle->setMinimumWidth(0);
    m_lblSelGeneTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_lblSelGeneTitle->setStyleSheet(QStringLiteral("font-weight: bold; color: #0F172A; border: none;"));
    m_lblSelGeneTitle->setTextInteractionFlags(Qt::TextSelectableByMouse);
    infoTop->addWidget(m_lblSelGeneTitle, 1);

    m_btnOpenJbrowse = new QPushButton(QStringLiteral("JBrowse"));
    m_btnOpenJbrowse->setEnabled(false);
    connect(m_btnOpenJbrowse, &QPushButton::clicked, this, [this]() { openGeneLink(true); });
    infoTop->addWidget(m_btnOpenJbrowse);

    m_btnOpenEnsembl = new QPushButton(QStringLiteral("Ensembl"));
    m_btnOpenEnsembl->setEnabled(false);
    connect(m_btnOpenEnsembl, &QPushButton::clicked, this, [this]() { openGeneLink(false); });
    infoTop->addWidget(m_btnOpenEnsembl);
    infoLayout->addLayout(infoTop);

    m_lblSelGeneDesc = new QLabel();
    m_lblSelGeneDesc->setMinimumWidth(0);
    m_lblSelGeneDesc->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_lblSelGeneDesc->setWordWrap(false);
    m_lblSelGeneDesc->setStyleSheet(QStringLiteral("color: #334155; font-size: 12px; border: none;"));
    m_lblSelGeneDesc->setTextInteractionFlags(Qt::TextSelectableByMouse);
    infoLayout->addWidget(m_lblSelGeneDesc);
    rightLayout->addWidget(m_frameGeneInfo);

    m_tabsSingleExpr = new QTabWidget();

    // 柱状图：直接随页面拉伸，禁止上下滑动，无底部冗余空白
    auto *tabBar = new QWidget();
    auto *tabBarLayout = new QVBoxLayout(tabBar);
    tabBarLayout->setContentsMargins(6, 4, 6, 4);
    m_barChart = new ExpressionBarChartWidget();
    tabBarLayout->addWidget(m_barChart, 1);
    m_tabsSingleExpr->addTab(tabBar, QStringLiteral("柱状图"));

    // 数据表：横向排列（行为 均值 / SD，列为样本）
    auto *tabTbl = new QWidget();
    auto *tabTblLayout = new QVBoxLayout(tabTbl);
    tabTblLayout->setContentsMargins(6, 6, 6, 6);
    m_tableSingleExpr = new QTableWidget(0, 0);
    m_tableSingleExpr->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableSingleExpr->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_tableSingleExpr->setAlternatingRowColors(true);
    m_tableSingleExpr->setSortingEnabled(false);
    m_tableSingleExpr->verticalHeader()->setVisible(true);
    m_tableSingleExpr->verticalHeader()->setDefaultSectionSize(32);
    auto *eh = m_tableSingleExpr->horizontalHeader();
    eh->setSectionResizeMode(QHeaderView::ResizeToContents);
    eh->setMinimumSectionSize(76);
    tabTblLayout->addWidget(m_tableSingleExpr, 1);
    m_tabsSingleExpr->addTab(tabTbl, QStringLiteral("数据表"));

    // 将保存图片 / 导出 CSV 放到标签栏右上角，腾出全部纵向高度给柱状图和数据表
    auto *cornerWrap = new QWidget(m_tabsSingleExpr);
    auto *cornerLayout = new QHBoxLayout(cornerWrap);
    cornerLayout->setContentsMargins(0, 0, 4, 2);
    cornerLayout->setSpacing(4);
    auto *btnSaveBarPng = new QPushButton(QStringLiteral("保存图片"));
    btnSaveBarPng->setMinimumHeight(22);
    btnSaveBarPng->setStyleSheet(QStringLiteral("padding: 2px 10px; min-height: 20px;"));
    connect(btnSaveBarPng, &QPushButton::clicked, this, &MainWindow::saveBarChartPng);

    auto *btnExportSingle = new QPushButton(QStringLiteral("导出 CSV"));
    btnExportSingle->setMinimumHeight(22);
    btnExportSingle->setStyleSheet(QStringLiteral("padding: 2px 10px; min-height: 20px;"));
    connect(btnExportSingle, &QPushButton::clicked, this, &MainWindow::exportSingleGeneCsv);
    btnExportSingle->setVisible(false);

    cornerLayout->addWidget(btnSaveBarPng);
    cornerLayout->addWidget(btnExportSingle);
    m_tabsSingleExpr->setCornerWidget(cornerWrap, Qt::TopRightCorner);
    connect(m_tabsSingleExpr, &QTabWidget::currentChanged, this, [btnSaveBarPng, btnExportSingle](int idx) {
        btnSaveBarPng->setVisible(idx == 0);
        btnExportSingle->setVisible(idx == 1);
    });

    rightLayout->addWidget(m_tabsSingleExpr, 1);
    splitter->addWidget(rightBox);

    splitter->setStretchFactor(0, 9);
    splitter->setStretchFactor(1, 13);
    splitter->setSizes({440, 740});
    rootLayout->addWidget(splitter, 1);

    return page;
}

QWidget *MainWindow::buildHeatmapEditorPage() {
    auto *page = new QWidget();
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(8, 8, 8, 8);
    pageLayout->setSpacing(6);

    // 1. 顶部操作工具栏（固定完整显示，不被挤压裁剪）
    auto *topToolbar = new QFrame(page);
    topToolbar->setStyleSheet(QStringLiteral(
        "QFrame { background-color: #F8FAFC; border: 1px solid #CBD5E1; border-radius: 5px; }"
        "QLabel { border: none; color: #475569; font-weight: bold; }"
    ));
    auto *tbLayout = new QHBoxLayout(topToolbar);
    tbLayout->setContentsMargins(10, 5, 10, 5);
    tbLayout->setSpacing(8);

    m_btnRefreshHeatmap = new QPushButton(QStringLiteral("刷新数据"));
    connect(m_btnRefreshHeatmap, &QPushButton::clicked, this, [this]() {
        if (m_allGenes.isEmpty()) return;
        ExpressionProject proj;
        if (currentProject(proj)) {
            runBatchExpressionFetch(m_allGenes, proj, nullptr);
        }
    });
    tbLayout->addWidget(m_btnRefreshHeatmap);

    m_btnRestoreHeat = new QPushButton(QStringLiteral("恢复全部"));
    m_btnRestoreHeat->setEnabled(false);
    connect(m_btnRestoreHeat, &QPushButton::clicked, this, [this]() {
        m_heatmapWidget->restoreAllExcluded();
        refreshHeatmapGeneAndSampleControls();
    });
    tbLayout->addWidget(m_btnRestoreHeat);

    auto *btnExportHeatImg = new QPushButton(QStringLiteral("导出图片"));
    btnExportHeatImg->setObjectName(QStringLiteral("primaryBtn"));
    connect(btnExportHeatImg, &QPushButton::clicked, this, &MainWindow::saveHeatmapPng);
    tbLayout->addWidget(btnExportHeatImg);

    auto *btnExportHeatTbl = new QPushButton(QStringLiteral("导出表格"));
    btnExportHeatTbl->setObjectName(QStringLiteral("exportBtn"));
    connect(btnExportHeatTbl, &QPushButton::clicked, this, &MainWindow::exportHeatmapTable);
    tbLayout->addWidget(btnExportHeatTbl);

    tbLayout->addStretch(1);
    m_lblHeatmapStats = new QLabel(QStringLiteral("0 / 0 基因 | 0 样本"));
    tbLayout->addWidget(m_lblHeatmapStats);
    pageLayout->addWidget(topToolbar);

    // 2. 主体左右可拖拽分栏（杜绝左侧功能裁剪）
    auto *heatSplitter = new QSplitter(Qt::Horizontal, page);
    heatSplitter->setChildrenCollapsible(false);

    auto *editTabs = new QTabWidget(heatSplitter);
    editTabs->setMinimumWidth(320);
    editTabs->setMaximumWidth(560);

    // ---------- 编辑页 A：基因行管理、备注、排序与样本列 ----------
    auto *tabGenes = new QWidget();
    auto *tgLayout = new QVBoxLayout(tabGenes);
    tgLayout->setContentsMargins(8, 8, 8, 8);
    tgLayout->setSpacing(6);

    m_editHeatGeneSearch = new QLineEdit();
    m_editHeatGeneSearch->setPlaceholderText(QStringLiteral("搜索基因或备注..."));
    connect(m_editHeatGeneSearch, &QLineEdit::textChanged, this, [this]() { refreshHeatmapGeneAndSampleControls(); });
    tgLayout->addWidget(m_editHeatGeneSearch);

    m_tableHeatGenes = new QTableWidget(0, 3);
    m_tableHeatGenes->setHorizontalHeaderLabels({
        QStringLiteral("显示"), QStringLiteral("基因"), QStringLiteral("备注")
    });
    m_tableHeatGenes->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableHeatGenes->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tableHeatGenes->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_tableHeatGenes->setAlternatingRowColors(true);
    m_tableHeatGenes->verticalHeader()->setVisible(false);
    auto *hgh = m_tableHeatGenes->horizontalHeader();
    hgh->setSectionResizeMode(0, QHeaderView::Fixed);
    m_tableHeatGenes->setColumnWidth(0, 42);
    hgh->setSectionResizeMode(1, QHeaderView::Interactive);
    m_tableHeatGenes->setColumnWidth(1, 152);
    hgh->setSectionResizeMode(2, QHeaderView::Stretch);
    connect(m_tableHeatGenes, &QTableWidget::itemChanged, this, &MainWindow::onHeatmapGeneTableItemChanged);
    connect(m_tableHeatGenes, &QTableWidget::itemSelectionChanged, this, [this]() {
        const QString gid = selectedHeatmapGeneId();
        if (!gid.isEmpty()) m_heatmapWidget->setSelectedGene(gid);
    });
    auto *delKey = new QShortcut(QKeySequence(Qt::Key_Delete), m_tableHeatGenes);
    connect(delKey, &QShortcut::activated, this, &MainWindow::deleteSelectedHeatmapGenes);
    tgLayout->addWidget(m_tableHeatGenes, 1);

    // 基因行操作按钮（两排紧凑分布，绝对显示完全）
    auto *rowAct1 = new QHBoxLayout();
    rowAct1->setSpacing(4);
    auto *btnDelRow = new QPushButton(QStringLiteral("删除选中"));
    btnDelRow->setObjectName(QStringLiteral("dangerBtn"));
    connect(btnDelRow, &QPushButton::clicked, this, &MainWindow::deleteSelectedHeatmapGenes);
    rowAct1->addWidget(btnDelRow);

    auto *btnStarRow = new QPushButton(QStringLiteral("★ 重点"));
    connect(btnStarRow, &QPushButton::clicked, this, &MainWindow::toggleSelectedHeatmapStar);
    rowAct1->addWidget(btnStarRow);

    auto *btnUpRow = new QPushButton(QStringLiteral("↑ 上移"));
    connect(btnUpRow, &QPushButton::clicked, this, [this]() { moveSelectedHeatmapGene(-1); });
    rowAct1->addWidget(btnUpRow);

    auto *btnDownRow = new QPushButton(QStringLiteral("↓ 下移"));
    connect(btnDownRow, &QPushButton::clicked, this, [this]() { moveSelectedHeatmapGene(1); });
    rowAct1->addWidget(btnDownRow);
    tgLayout->addLayout(rowAct1);

    auto *rowAct2 = new QHBoxLayout();
    rowAct2->setSpacing(6);
    rowAct2->addWidget(new QLabel(QStringLiteral("排序:")));
    m_comboHeatSort = new QComboBox();
    m_comboHeatSort->addItem(QStringLiteral("位置顺序"), static_cast<int>(HeatmapSortMode::ByPosition));
    m_comboHeatSort->addItem(QStringLiteral("最高值降序"), static_cast<int>(HeatmapSortMode::ByMaxDesc));
    m_comboHeatSort->addItem(QStringLiteral("均值降序"), static_cast<int>(HeatmapSortMode::ByMeanDesc));
    m_comboHeatSort->addItem(QStringLiteral("表达聚类"), static_cast<int>(HeatmapSortMode::HierarchicalCluster));
    m_comboHeatSort->addItem(QStringLiteral("手动顺序"), static_cast<int>(HeatmapSortMode::ManualOrder));
    installWheelGuard(m_comboHeatSort);
    rowAct2->addWidget(m_comboHeatSort, 1);

    auto *btnClearRemarks = new QPushButton(QStringLiteral("清空备注"));
    connect(btnClearRemarks, &QPushButton::clicked, this, [this]() {
        m_heatmapWidget->clearAllRemarks();
        refreshHeatmapGeneAndSampleControls();
    });
    rowAct2->addWidget(btnClearRemarks);
    tgLayout->addLayout(rowAct2);

    // 样本列筛选框
    auto *grpSamples = new QGroupBox(QStringLiteral("样本列"), tabGenes);
    auto *sampLayout = new QVBoxLayout(grpSamples);
    sampLayout->setContentsMargins(6, 8, 6, 6);
    sampLayout->setSpacing(4);

    auto *sampBtnRow = new QHBoxLayout();
    auto *btnAllSamp = new QPushButton(QStringLiteral("全选"));
    connect(btnAllSamp, &QPushButton::clicked, this, [this]() {
        m_heatmapWidget->setAllSamplesExcluded(false);
        refreshHeatmapGeneAndSampleControls();
    });
    sampBtnRow->addWidget(btnAllSamp);

    auto *btnInvSamp = new QPushButton(QStringLiteral("反选"));
    connect(btnInvSamp, &QPushButton::clicked, this, [this]() {
        m_heatmapWidget->invertSampleSelection();
        refreshHeatmapGeneAndSampleControls();
    });
    sampBtnRow->addWidget(btnInvSamp);
    sampBtnRow->addStretch(1);
    sampLayout->addLayout(sampBtnRow);

    m_listHeatSamples = new QListWidget();
    m_listHeatSamples->setMaximumHeight(125);
    connect(m_listHeatSamples, &QListWidget::itemChanged, this, &MainWindow::onHeatmapSampleItemChanged);
    sampLayout->addWidget(m_listHeatSamples);
    tgLayout->addWidget(grpSamples);

    editTabs->addTab(tabGenes, QStringLiteral("基因与备注"));

    // ---------- 编辑页 B：外观与配色 ----------
    auto *ctrlScroll = new QScrollArea();
    ctrlScroll->setWidgetResizable(true);
    ctrlScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ctrlScroll->setFrameShape(QFrame::NoFrame);

    auto *ctrlPanel = new QWidget();
    auto *ctrlLayout = new QVBoxLayout(ctrlPanel);
    // 右侧留足 16px，确保垂直滚动条绝不遮挡按钮或调节框
    ctrlLayout->setContentsMargins(6, 6, 16, 10);
    ctrlLayout->setSpacing(8);

    // 1. 过滤与变换
    auto *grpFilter = new QGroupBox(QStringLiteral("过滤与变换"), ctrlPanel);
    auto *formFilter = new QFormLayout(grpFilter);
    formFilter->setContentsMargins(8, 8, 8, 8);
    formFilter->setSpacing(6);

    m_chkHideUnexpressed = new QCheckBox();
    formFilter->addRow(QStringLiteral("不显示不表达:"), m_chkHideUnexpressed);

    m_spinFilterThreshold = new QDoubleSpinBox();
    m_spinFilterThreshold->setRange(0.0, 100000.0);
    m_spinFilterThreshold->setDecimals(2);
    m_spinFilterThreshold->setSingleStep(0.5);
    installWheelGuard(m_spinFilterThreshold);
    formFilter->addRow(QStringLiteral("表达阈值:"), m_spinFilterThreshold);

    m_comboHeatTransform = new QComboBox();
    m_comboHeatTransform->addItem(QStringLiteral("log2(x+1)"), static_cast<int>(HeatmapTransform::Log2Plus1));
    m_comboHeatTransform->addItem(QStringLiteral("log10(x+1)"), static_cast<int>(HeatmapTransform::Log10Plus1));
    m_comboHeatTransform->addItem(QStringLiteral("原始值"), static_cast<int>(HeatmapTransform::RawValue));
    m_comboHeatTransform->addItem(QStringLiteral("Z-score"), static_cast<int>(HeatmapTransform::RowZScore));
    m_comboHeatTransform->addItem(QStringLiteral("0-1 归一化"), static_cast<int>(HeatmapTransform::RowMinMax));
    installWheelGuard(m_comboHeatTransform);
    formFilter->addRow(QStringLiteral("数值:"), m_comboHeatTransform);
    ctrlLayout->addWidget(grpFilter);

    // 2. 色阶阈值
    auto *grpRange = new QGroupBox(QStringLiteral("色阶阈值"), ctrlPanel);
    auto *formRange = new QFormLayout(grpRange);
    formRange->setContentsMargins(8, 8, 8, 8);
    formRange->setSpacing(6);

    m_chkCustomRange = new QCheckBox();
    formRange->addRow(QStringLiteral("自定义阈值:"), m_chkCustomRange);

    m_spinRangeMin = new QDoubleSpinBox();
    m_spinRangeMin->setRange(-10000.0, 100000.0);
    m_spinRangeMin->setDecimals(2);
    m_spinRangeMin->setSingleStep(0.5);
    m_spinRangeMin->setValue(0.0);
    m_spinRangeMin->setEnabled(false);
    installWheelGuard(m_spinRangeMin);
    formRange->addRow(QStringLiteral("下限:"), m_spinRangeMin);

    m_spinRangeMax = new QDoubleSpinBox();
    m_spinRangeMax->setRange(-10000.0, 100000.0);
    m_spinRangeMax->setDecimals(2);
    m_spinRangeMax->setSingleStep(0.5);
    m_spinRangeMax->setValue(10.0);
    m_spinRangeMax->setEnabled(false);
    installWheelGuard(m_spinRangeMax);
    formRange->addRow(QStringLiteral("上限:"), m_spinRangeMax);
    ctrlLayout->addWidget(grpRange);

    // 3. 颜色
    auto *grpColor = new QGroupBox(QStringLiteral("颜色"), ctrlPanel);
    auto *colorVBox = new QVBoxLayout(grpColor);
    colorVBox->setContentsMargins(8, 8, 8, 8);
    colorVBox->setSpacing(6);

    auto *colorForm = new QFormLayout();
    colorForm->setSpacing(6);
    m_comboPalette = new QComboBox();
    m_comboPalette->addItems({
        QStringLiteral("白-橙-红"),
        QStringLiteral("蓝-白-红"),
        QStringLiteral("黄-绿-蓝"),
        QStringLiteral("紫-青-黄"),
        QStringLiteral("白-深蓝"),
        QStringLiteral("绿-黑-红"),
        QStringLiteral("自定义")
    });
    installWheelGuard(m_comboPalette);
    colorForm->addRow(QStringLiteral("预设:"), m_comboPalette);

    m_chkReversePalette = new QCheckBox();
    colorForm->addRow(QStringLiteral("反转色阶:"), m_chkReversePalette);
    colorVBox->addLayout(colorForm);

    auto *swatchGrid = new QGridLayout();
    swatchGrid->setSpacing(6);
    m_btnColorLow = new QPushButton();
    m_btnColorMid = new QPushButton();
    m_btnColorHigh = new QPushButton();
    m_btnColorMissing = new QPushButton();
    updateColorButtonSwatch(m_btnColorLow, m_heatCfg.colorLow);
    updateColorButtonSwatch(m_btnColorMid, m_heatCfg.colorMid);
    updateColorButtonSwatch(m_btnColorHigh, m_heatCfg.colorHigh);
    updateColorButtonSwatch(m_btnColorMissing, m_heatCfg.colorMissing);

    swatchGrid->addWidget(new QLabel(QStringLiteral("低值:")), 0, 0);
    swatchGrid->addWidget(m_btnColorLow, 0, 1);
    swatchGrid->addWidget(new QLabel(QStringLiteral("中值:")), 0, 2);
    swatchGrid->addWidget(m_btnColorMid, 0, 3);
    swatchGrid->addWidget(new QLabel(QStringLiteral("高值:")), 1, 0);
    swatchGrid->addWidget(m_btnColorHigh, 1, 1);
    swatchGrid->addWidget(new QLabel(QStringLiteral("无数据:")), 1, 2);
    swatchGrid->addWidget(m_btnColorMissing, 1, 3);
    colorVBox->addLayout(swatchGrid);
    ctrlLayout->addWidget(grpColor);

    // 4. 排版与样式
    auto *grpStyle = new QGroupBox(QStringLiteral("排版与样式"), ctrlPanel);
    auto *styleVBox = new QVBoxLayout(grpStyle);
    styleVBox->setContentsMargins(8, 8, 8, 8);
    styleVBox->setSpacing(6);

    auto *styleForm = new QFormLayout();
    styleForm->setSpacing(6);
    m_editHeatTitle = new QLineEdit();
    m_editHeatTitle->setPlaceholderText(QStringLiteral("输入热图标题..."));
    styleForm->addRow(QStringLiteral("标题:"), m_editHeatTitle);

    m_comboHeatLabelFmt = new QComboBox();
    m_comboHeatLabelFmt->addItem(QStringLiteral("基因 + 备注"), static_cast<int>(HeatmapLabelFormat::IdAndRemark));
    m_comboHeatLabelFmt->addItem(QStringLiteral("优先显示备注"), static_cast<int>(HeatmapLabelFormat::RemarkOrId));
    m_comboHeatLabelFmt->addItem(QStringLiteral("仅显示基因"), static_cast<int>(HeatmapLabelFormat::IdOnly));
    installWheelGuard(m_comboHeatLabelFmt);
    styleForm->addRow(QStringLiteral("标签内容:"), m_comboHeatLabelFmt);

    m_comboHeatLabelSide = new QComboBox();
    m_comboHeatLabelSide->addItem(QStringLiteral("左侧"), static_cast<int>(HeatmapLabelSide::Left));
    m_comboHeatLabelSide->addItem(QStringLiteral("右侧"), static_cast<int>(HeatmapLabelSide::Right));
    installWheelGuard(m_comboHeatLabelSide);
    styleForm->addRow(QStringLiteral("标签位置:"), m_comboHeatLabelSide);
    styleVBox->addLayout(styleForm);

    auto *styleGrid = new QGridLayout();
    styleGrid->setSpacing(6);

    m_chkShowValues = new QCheckBox(QStringLiteral("显示数值"));
    m_spinDecimals = new QSpinBox();
    m_spinDecimals->setRange(0, 4);
    m_spinDecimals->setValue(2);
    installWheelGuard(m_spinDecimals);
    styleGrid->addWidget(m_chkShowValues, 0, 0, 1, 2);
    styleGrid->addWidget(new QLabel(QStringLiteral("小数:")), 0, 2);
    styleGrid->addWidget(m_spinDecimals, 0, 3);

    m_chkShowGrid = new QCheckBox(QStringLiteral("网格线"));
    m_chkShowGrid->setChecked(true);
    m_btnGridColor = new QPushButton();
    updateColorButtonSwatch(m_btnGridColor, m_heatCfg.gridColor);
    styleGrid->addWidget(m_chkShowGrid, 1, 0, 1, 2);
    styleGrid->addWidget(new QLabel(QStringLiteral("网色:")), 1, 2);
    styleGrid->addWidget(m_btnGridColor, 1, 3);

    m_chkShowLegend = new QCheckBox(QStringLiteral("显示色标"));
    m_chkShowLegend->setChecked(true);
    styleGrid->addWidget(m_chkShowLegend, 2, 0, 1, 4);

    m_spinCellW = new QSpinBox();
    m_spinCellW->setRange(16, 160);
    m_spinCellW->setValue(36);
    installWheelGuard(m_spinCellW);

    m_spinCellH = new QSpinBox();
    m_spinCellH->setRange(14, 100);
    m_spinCellH->setValue(24);
    installWheelGuard(m_spinCellH);

    styleGrid->addWidget(new QLabel(QStringLiteral("格宽:")), 3, 0);
    styleGrid->addWidget(m_spinCellW, 3, 1);
    styleGrid->addWidget(new QLabel(QStringLiteral("格高:")), 3, 2);
    styleGrid->addWidget(m_spinCellH, 3, 3);

    m_spinFontSize = new QSpinBox();
    m_spinFontSize->setRange(6, 22);
    m_spinFontSize->setValue(9);
    installWheelGuard(m_spinFontSize);

    m_spinLabelAngle = new QSpinBox();
    m_spinLabelAngle->setRange(0, 90);
    m_spinLabelAngle->setValue(45);
    installWheelGuard(m_spinLabelAngle);

    styleGrid->addWidget(new QLabel(QStringLiteral("字号:")), 4, 0);
    styleGrid->addWidget(m_spinFontSize, 4, 1);
    styleGrid->addWidget(new QLabel(QStringLiteral("角度:")), 4, 2);
    styleGrid->addWidget(m_spinLabelAngle, 4, 3);

    styleVBox->addLayout(styleGrid);
    ctrlLayout->addWidget(grpStyle);
    ctrlLayout->addStretch(1);

    ctrlScroll->setWidget(ctrlPanel);
    editTabs->addTab(ctrlScroll, QStringLiteral("外观与配色"));

    heatSplitter->addWidget(editTabs);

    // 右侧：独立热图画布视口
    m_scrollHeatmap = new CanvasScrollArea(heatSplitter);
    m_heatmapWidget = new ExpressionHeatmapWidget();
    m_scrollHeatmap->setCanvasWidget(m_heatmapWidget, [this]() { return m_heatmapWidget->desiredCanvasSize(); });
    connect(m_heatmapWidget, &ExpressionHeatmapWidget::desiredSizeChanged, m_scrollHeatmap, &CanvasScrollArea::syncCanvasGeometry);
    heatSplitter->addWidget(m_scrollHeatmap);

    heatSplitter->setStretchFactor(0, 0);
    heatSplitter->setStretchFactor(1, 1);
    heatSplitter->setSizes({345, 840});
    pageLayout->addWidget(heatSplitter, 1);

    // 信号绑定
    connect(m_heatmapWidget, &ExpressionHeatmapWidget::autoRangeChanged, this, [this](double mn, double mx) {
        if (!m_chkCustomRange->isChecked()) {
            m_spinRangeMin->blockSignals(true);
            m_spinRangeMax->blockSignals(true);
            m_spinRangeMin->setValue(mn);
            m_spinRangeMax->setValue(mx);
            m_spinRangeMin->blockSignals(false);
            m_spinRangeMax->blockSignals(false);
        }
    });
    connect(m_heatmapWidget, &ExpressionHeatmapWidget::geneClicked, this, [this](const QString &gid) {
        selectGeneById(gid);
        // 同步选中左侧热图编辑表对应行
        for (int r = 0; r < m_tableHeatGenes->rowCount(); ++r) {
            if (QTableWidgetItem *it = m_tableHeatGenes->item(r, 1)) {
                if (it->data(Qt::UserRole).toString() == gid) {
                    m_tableHeatGenes->blockSignals(true);
                    m_tableHeatGenes->selectRow(r);
                    m_tableHeatGenes->scrollToItem(it);
                    m_tableHeatGenes->blockSignals(false);
                    break;
                }
            }
        }
    });
    connect(m_heatmapWidget, &ExpressionHeatmapWidget::editStateChanged, this, [this]() {
        m_comboHeatSort->blockSignals(true);
        const int sIdx = m_comboHeatSort->findData(static_cast<int>(m_heatmapWidget->config().sortMode));
        if (sIdx >= 0) m_comboHeatSort->setCurrentIndex(sIdx);
        m_comboHeatSort->blockSignals(false);
        refreshHeatmapGeneAndSampleControls();
    });
    connect(m_heatmapWidget, &ExpressionHeatmapWidget::exportImageRequested, this, &MainWindow::saveHeatmapPng);

    auto syncSlot = [this]() { syncHeatmapConfigFromControls(); };
    connect(m_chkHideUnexpressed, &QCheckBox::toggled, this, syncSlot);
    connect(m_spinFilterThreshold, &QDoubleSpinBox::valueChanged, this, syncSlot);
    connect(m_comboHeatTransform, &QComboBox::currentIndexChanged, this, syncSlot);
    connect(m_comboHeatSort, &QComboBox::currentIndexChanged, this, syncSlot);
    connect(m_chkCustomRange, &QCheckBox::toggled, this, [this](bool on) {
        m_spinRangeMin->setEnabled(on);
        m_spinRangeMax->setEnabled(on);
        if (!on) {
            const auto rg = m_heatmapWidget->autoDataRange();
            m_spinRangeMin->blockSignals(true);
            m_spinRangeMax->blockSignals(true);
            m_spinRangeMin->setValue(rg.first);
            m_spinRangeMax->setValue(rg.second);
            m_spinRangeMin->blockSignals(false);
            m_spinRangeMax->blockSignals(false);
        }
        syncHeatmapConfigFromControls();
    });
    connect(m_spinRangeMin, &QDoubleSpinBox::valueChanged, this, syncSlot);
    connect(m_spinRangeMax, &QDoubleSpinBox::valueChanged, this, syncSlot);

    connect(m_comboPalette, &QComboBox::currentIndexChanged, this, &MainWindow::applyHeatmapPreset);
    connect(m_chkReversePalette, &QCheckBox::toggled, this, syncSlot);
    connect(m_btnColorLow, &QPushButton::clicked, this, [this]() {
        pickHeatmapColor(m_heatCfg.colorLow, m_btnColorLow, true);
    });
    connect(m_btnColorMid, &QPushButton::clicked, this, [this]() {
        pickHeatmapColor(m_heatCfg.colorMid, m_btnColorMid, true);
    });
    connect(m_btnColorHigh, &QPushButton::clicked, this, [this]() {
        pickHeatmapColor(m_heatCfg.colorHigh, m_btnColorHigh, true);
    });
    connect(m_btnColorMissing, &QPushButton::clicked, this, [this]() {
        pickHeatmapColor(m_heatCfg.colorMissing, m_btnColorMissing, false);
    });
    connect(m_btnGridColor, &QPushButton::clicked, this, [this]() {
        pickHeatmapColor(m_heatCfg.gridColor, m_btnGridColor, false);
    });

    connect(m_editHeatTitle, &QLineEdit::textChanged, this, syncSlot);
    connect(m_comboHeatLabelFmt, &QComboBox::currentIndexChanged, this, syncSlot);
    connect(m_comboHeatLabelSide, &QComboBox::currentIndexChanged, this, syncSlot);
    connect(m_chkShowValues, &QCheckBox::toggled, this, syncSlot);
    connect(m_spinDecimals, &QSpinBox::valueChanged, this, syncSlot);
    connect(m_chkShowGrid, &QCheckBox::toggled, this, syncSlot);
    connect(m_chkShowLegend, &QCheckBox::toggled, this, syncSlot);
    connect(m_spinCellW, &QSpinBox::valueChanged, this, syncSlot);
    connect(m_spinCellH, &QSpinBox::valueChanged, this, syncSlot);
    connect(m_spinFontSize, &QSpinBox::valueChanged, this, syncSlot);
    connect(m_spinLabelAngle, &QSpinBox::valueChanged, this, syncSlot);

    return page;
}

void MainWindow::updateColorButtonSwatch(QPushButton *btn, const QColor &c) {
    btn->setText(c.name().toUpper());
    const int lum = (c.red() * 299 + c.green() * 587 + c.blue() * 114) / 1000;
    const QString fg = (lum < 135) ? QStringLiteral("#FFFFFF") : QStringLiteral("#0F172A");
    btn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; color: %2; border: 1px solid #94A3B8; font-family: Consolas; font-size: 11px; }"
    ).arg(c.name(), fg));
}

void MainWindow::applyHeatmapPreset(int presetIdx) {
    if (presetIdx == 0) { // 白-橙-红
        m_heatCfg.colorLow = QColor(0xF8, 0xFA, 0xFC);
        m_heatCfg.colorMid = QColor(0xFB, 0x92, 0x3C);
        m_heatCfg.colorHigh = QColor(0xB9, 0x1C, 0x1C);
    } else if (presetIdx == 1) { // 蓝-白-红
        m_heatCfg.colorLow = QColor(0x1D, 0x4E, 0xD8);
        m_heatCfg.colorMid = QColor(0xFF, 0xFF, 0xFF);
        m_heatCfg.colorHigh = QColor(0xDC, 0x26, 0x26);
    } else if (presetIdx == 2) { // 黄-绿-蓝
        m_heatCfg.colorLow = QColor(0xFE, 0xFC, 0xE8);
        m_heatCfg.colorMid = QColor(0x22, 0xC5, 0x5E);
        m_heatCfg.colorHigh = QColor(0x1E, 0x3A, 0x8A);
    } else if (presetIdx == 3) { // 紫-青-黄
        m_heatCfg.colorLow = QColor(0x44, 0x01, 0x54);
        m_heatCfg.colorMid = QColor(0x21, 0x91, 0x8C);
        m_heatCfg.colorHigh = QColor(0xFD, 0xE7, 0x25);
    } else if (presetIdx == 4) { // 白-深蓝
        m_heatCfg.colorLow = QColor(0xF8, 0xFA, 0xFC);
        m_heatCfg.colorMid = QColor(0x60, 0xA5, 0xFA);
        m_heatCfg.colorHigh = QColor(0x1E, 0x3A, 0x8A);
    } else if (presetIdx == 5) { // 绿-黑-红
        m_heatCfg.colorLow = QColor(0x16, 0xA3, 0x4A);
        m_heatCfg.colorMid = QColor(0x11, 0x18, 0x27);
        m_heatCfg.colorHigh = QColor(0xEF, 0x44, 0x44);
    } else {
        return;
    }
    updateColorButtonSwatch(m_btnColorLow, m_heatCfg.colorLow);
    updateColorButtonSwatch(m_btnColorMid, m_heatCfg.colorMid);
    updateColorButtonSwatch(m_btnColorHigh, m_heatCfg.colorHigh);
    syncHeatmapConfigFromControls();
}

void MainWindow::pickHeatmapColor(QColor &targetColor, QPushButton *btn, bool markCustom) {
    const QColor chosen = QColorDialog::getColor(targetColor, this);
    if (!chosen.isValid()) return;
    targetColor = chosen;
    updateColorButtonSwatch(btn, targetColor);
    if (markCustom && m_comboPalette->currentIndex() != 6) {
        m_comboPalette->blockSignals(true);
        m_comboPalette->setCurrentIndex(6);
        m_comboPalette->blockSignals(false);
    }
    syncHeatmapConfigFromControls();
}

void MainWindow::syncHeatmapConfigFromControls() {
    m_heatCfg.hideUnexpressed = m_chkHideUnexpressed->isChecked();
    m_heatCfg.filterMaxThreshold = m_spinFilterThreshold->value();
    m_heatCfg.transform = static_cast<HeatmapTransform>(m_comboHeatTransform->currentData().toInt());
    m_heatCfg.sortMode = static_cast<HeatmapSortMode>(m_comboHeatSort->currentData().toInt());
    m_heatCfg.customRange = m_chkCustomRange->isChecked();
    m_heatCfg.rangeMin = m_spinRangeMin->value();
    m_heatCfg.rangeMax = m_spinRangeMax->value();
    m_heatCfg.reversePalette = m_chkReversePalette->isChecked();
    m_heatCfg.title = m_editHeatTitle->text();
    m_heatCfg.labelFormat = static_cast<HeatmapLabelFormat>(m_comboHeatLabelFmt->currentData().toInt());
    m_heatCfg.labelSide = static_cast<HeatmapLabelSide>(m_comboHeatLabelSide->currentData().toInt());
    m_heatCfg.showValues = m_chkShowValues->isChecked();
    m_heatCfg.valueDecimals = m_spinDecimals->value();
    m_heatCfg.showGrid = m_chkShowGrid->isChecked();
    m_heatCfg.showLegend = m_chkShowLegend->isChecked();
    m_heatCfg.cellWidth = m_spinCellW->value();
    m_heatCfg.cellHeight = m_spinCellH->value();
    m_heatCfg.fontSize = m_spinFontSize->value();
    m_heatCfg.labelAngle = m_spinLabelAngle->value();

    m_heatmapWidget->setConfig(m_heatCfg);
    refreshHeatmapStatsLabel();
}

void MainWindow::refreshHeatmapStatsLabel() {
    m_lblHeatmapStats->setText(
        QStringLiteral("%1 / %2 基因 | %3 / %4 样本")
            .arg(m_heatmapWidget->visibleRowCount())
            .arg(m_heatmapWidget->totalGeneCount())
            .arg(m_heatmapWidget->visibleColCount())
            .arg(m_heatmapWidget->totalColCount())
    );
    m_btnRestoreHeat->setEnabled(m_heatmapWidget->hasExclusions());
}

void MainWindow::refreshHeatmapGeneAndSampleControls() {
    m_syncingHeatLists = true;

    const QString prevSel = selectedHeatmapGeneId();
    const QString kw = m_editHeatGeneSearch->text().trimmed().toLower();
    const QList<GeneRecord> &genes = m_heatmapWidget->rawGenes();

    QList<GeneRecord> filtered;
    for (const GeneRecord &g : genes) {
        const QString rem = m_heatmapWidget->geneRemark(g.geneId);
        if (!kw.isEmpty() && !g.geneId.toLower().contains(kw) && !rem.toLower().contains(kw)) {
            continue;
        }
        filtered.append(g);
    }

    m_tableHeatGenes->setRowCount(filtered.size());
    int rowToSel = -1;
    for (int r = 0; r < filtered.size(); ++r) {
        const GeneRecord &g = filtered.at(r);
        const bool shown = !m_heatmapWidget->isGeneExcluded(g.geneId);
        const bool starred = m_heatmapWidget->isGeneStarred(g.geneId);
        const QString rem = m_heatmapWidget->geneRemark(g.geneId);

        auto *itChk = new QTableWidgetItem();
        itChk->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        itChk->setCheckState(shown ? Qt::Checked : Qt::Unchecked);
        itChk->setData(Qt::UserRole, g.geneId);

        auto *itId = new QTableWidgetItem(starred ? (QStringLiteral("★ ") + g.geneId) : g.geneId);
        itId->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        itId->setData(Qt::UserRole, g.geneId);
        itId->setFont(QFont(QStringLiteral("Consolas"), 9));
        if (starred) itId->setForeground(QColor(0xDC, 0x26, 0x26));
        else if (!shown) itId->setForeground(QColor(0x94, 0xA3, 0xB8));

        auto *itRem = new QTableWidgetItem(rem);
        itRem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
        itRem->setData(Qt::UserRole, g.geneId);

        m_tableHeatGenes->setItem(r, 0, itChk);
        m_tableHeatGenes->setItem(r, 1, itId);
        m_tableHeatGenes->setItem(r, 2, itRem);
        if (g.geneId == prevSel) rowToSel = r;
    }
    if (rowToSel >= 0) m_tableHeatGenes->selectRow(rowToSel);

    // 样本列表
    m_listHeatSamples->clear();
    const QStringList allSamps = m_heatmapWidget->allSampleLabels();
    for (const QString &s : allSamps) {
        auto *it = new QListWidgetItem(s, m_listHeatSamples);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        it->setCheckState(m_heatmapWidget->isSampleExcluded(s) ? Qt::Unchecked : Qt::Checked);
    }

    m_syncingHeatLists = false;
    refreshHeatmapStatsLabel();
}

QString MainWindow::selectedHeatmapGeneId() const {
    const auto sel = m_tableHeatGenes->selectedItems();
    if (sel.isEmpty()) return {};
    const int r = sel.first()->row();
    if (QTableWidgetItem *it = m_tableHeatGenes->item(r, 1)) {
        return it->data(Qt::UserRole).toString();
    }
    return {};
}

void MainWindow::deleteSelectedHeatmapGenes() {
    QStringList ids;
    const auto ranges = m_tableHeatGenes->selectedRanges();
    for (const auto &rg : ranges) {
        for (int r = rg.topRow(); r <= rg.bottomRow(); ++r) {
            if (QTableWidgetItem *it = m_tableHeatGenes->item(r, 1)) {
                const QString gid = it->data(Qt::UserRole).toString();
                if (!ids.contains(gid)) ids.append(gid);
            }
        }
    }
    if (ids.isEmpty()) return;
    m_heatmapWidget->removeGenes(ids);
    refreshHeatmapGeneAndSampleControls();
}

void MainWindow::moveSelectedHeatmapGene(int delta) {
    const QString gid = selectedHeatmapGeneId();
    if (gid.isEmpty()) return;
    m_heatmapWidget->moveGeneRow(gid, delta);
    m_comboHeatSort->blockSignals(true);
    const int idx = m_comboHeatSort->findData(static_cast<int>(HeatmapSortMode::ManualOrder));
    if (idx >= 0) m_comboHeatSort->setCurrentIndex(idx);
    m_comboHeatSort->blockSignals(false);
    refreshHeatmapStatsLabel();
}

void MainWindow::toggleSelectedHeatmapStar() {
    QStringList ids;
    const auto ranges = m_tableHeatGenes->selectedRanges();
    for (const auto &rg : ranges) {
        for (int r = rg.topRow(); r <= rg.bottomRow(); ++r) {
            if (QTableWidgetItem *it = m_tableHeatGenes->item(r, 1)) {
                const QString gid = it->data(Qt::UserRole).toString();
                if (!ids.contains(gid)) ids.append(gid);
            }
        }
    }
    if (ids.isEmpty()) return;
    for (const QString &gid : ids) {
        m_heatmapWidget->toggleGeneStarred(gid);
    }
    refreshHeatmapGeneAndSampleControls();
}

void MainWindow::onHeatmapGeneTableItemChanged(QTableWidgetItem *item) {
    if (m_syncingHeatLists || !item) return;
    const int col = item->column();
    const QString gid = item->data(Qt::UserRole).toString();
    if (gid.isEmpty()) return;

    if (col == 0) {
        const bool excluded = (item->checkState() != Qt::Checked);
        m_heatmapWidget->setGeneExcluded(gid, excluded);
        if (QTableWidgetItem *idIt = m_tableHeatGenes->item(item->row(), 1)) {
            if (m_heatmapWidget->isGeneStarred(gid)) {
                idIt->setForeground(QColor(0xDC, 0x26, 0x26));
            } else {
                idIt->setForeground(excluded ? QColor(0x94, 0xA3, 0xB8) : QColor(0x0F, 0x17, 0x2A));
            }
        }
        refreshHeatmapStatsLabel();
    } else if (col == 2) {
        m_heatmapWidget->setGeneRemark(gid, item->text());
        refreshHeatmapStatsLabel();
    }
}

void MainWindow::onHeatmapSampleItemChanged(QListWidgetItem *item) {
    if (m_syncingHeatLists || !item) return;
    const QString sample = item->text();
    const bool excluded = (item->checkState() != Qt::Checked);
    m_heatmapWidget->setSampleExcluded(sample, excluded);
    refreshHeatmapStatsLabel();
}

void MainWindow::exportHeatmapTable() {
    QStringList samples;
    QList<QPair<QString, QString>> geneRemarks;
    QList<QVector<double>> vals;
    QList<QVector<bool>> has;
    m_heatmapWidget->extractVisibleTable(samples, geneRemarks, vals, has);
    if (geneRemarks.isEmpty() || samples.isEmpty()) {
        return;
    }

    const QString defaultName = m_hasCurrentSpec
                                    ? QStringLiteral("heatmap_%1_%2-%3.xlsx")
                                          .arg(m_currentSpec.chrom)
                                          .arg(m_currentSpec.expStartBp)
                                          .arg(m_currentSpec.expEndBp)
                                    : QStringLiteral("heatmap_table.xlsx");

    const QString filepath = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("导出当前热图表格"),
        QDir::current().filePath(defaultName),
        QStringLiteral("Excel (*.xlsx);;CSV (*.csv)")
    );
    if (filepath.isEmpty()) return;

    const QString title = m_hasCurrentSpec
                              ? QStringLiteral("%1_%2-%3").arg(m_currentSpec.chrom).arg(m_currentSpec.expStartBp).arg(m_currentSpec.expEndBp)
                              : QStringLiteral("Heatmap");

    QString errMsg;
    if (!DataExporter::exportHeatmapTable(filepath, title, samples, geneRemarks, vals, has, &errMsg)) {
        showError(errMsg);
        return;
    }
    statusBar()->showMessage(QStringLiteral("已保存: ") + filepath);
}

void MainWindow::normalizeCoordBoxes() {
    const ParsedQuickRegion parsed = parseQuickRegionText(m_editStart->text());
    if (!parsed.valid) return;

    m_editStart->blockSignals(true);
    m_editEnd->blockSignals(true);
    if (!parsed.chrom.isEmpty()) {
        const int idx = m_comboChrom->findText(parsed.chrom);
        if (idx >= 0) m_comboChrom->setCurrentIndex(idx);
    }
    m_editStart->setText(QString::number(static_cast<qint64>(std::llround(parsed.startVal))));
    m_editEnd->setText(QString::number(static_cast<qint64>(std::llround(parsed.endVal))));
    m_editStart->blockSignals(false);
    m_editEnd->blockSignals(false);
}

bool MainWindow::buildSpecFromInputs(IntervalSpec &outSpec) const {
    QString chromVal = m_comboChrom->currentData().toString();
    if (chromVal.isEmpty()) chromVal = m_comboChrom->currentText();

    double sv = 0.0;
    double ev = 0.0;
    const ParsedQuickRegion parsed = parseQuickRegionText(m_editStart->text());
    if (parsed.valid) {
        if (!parsed.chrom.isEmpty()) chromVal = parsed.chrom;
        sv = parsed.startVal;
        ev = parsed.endVal;
    } else {
        QString sRaw = m_editStart->text().trimmed();
        QString eRaw = m_editEnd->text().trimmed();
        sRaw.remove(QLatin1Char(','));
        eRaw.remove(QLatin1Char(','));
        bool ok1 = false;
        bool ok2 = false;
        sv = sRaw.toDouble(&ok1);
        ev = eRaw.toDouble(&ok2);
        if (!ok1 || !ok2) return false;
    }

    outSpec = computeInterval(
        chromVal,
        sv,
        ev,
        QStringLiteral("bp"),
        QStringLiteral("both_pct"),
        m_spinExpand->value(),
        QStringLiteral("Genefunc_CS_IWGSC03G_table")
    );
    return true;
}

void MainWindow::loadProjectsAsync() {
    m_client->fetchExpressionProjects(
        [this](const QList<ExpressionProject> &projects) {
            m_allProjects = projects;
            filterProjectCombo();
            statusBar()->showMessage(QStringLiteral("已加载 %1 套数据集 (默认: %2)")
                                         .arg(projects.size())
                                         .arg(WheatOmicsClient::defaultProjectId()));
            onSearchClicked();
        },
        [this](const QString &err) {
            statusBar()->showMessage(err);
        }
    );
}

void MainWindow::filterProjectCombo() {
    ExpressionProject prevProj;
    const bool hadPrev = currentProject(prevProj);
    const QString prevId = hadPrev ? prevProj.id : WheatOmicsClient::defaultProjectId();

    const QString grpFilter = m_comboProjGroup->currentData().toString();
    const QString kw = m_editProjSearch->text().trimmed().toLower();

    m_visibleProjects.clear();
    for (const ExpressionProject &p : m_allProjects) {
        if (!grpFilter.isEmpty() && p.group != grpFilter) continue;
        if (!kw.isEmpty() &&
            !p.id.toLower().contains(kw) &&
            !p.description.toLower().contains(kw) &&
            !p.group.toLower().contains(kw)) {
            continue;
        }
        m_visibleProjects.append(p);
    }

    m_comboProject->blockSignals(true);
    m_comboProject->clear();
    int prevIdx = -1;
    int defaultIdx = -1;
    for (int i = 0; i < m_visibleProjects.size(); ++i) {
        const ExpressionProject &p = m_visibleProjects.at(i);
        m_comboProject->addItem(p.displayTitle(), p.id);
        if (p.id == prevId) prevIdx = i;
        if (p.id == WheatOmicsClient::defaultProjectId()) defaultIdx = i;
    }
    if (!m_visibleProjects.isEmpty()) {
        int restoreIdx = 0;
        if (prevIdx >= 0) restoreIdx = prevIdx;
        else if (defaultIdx >= 0) restoreIdx = defaultIdx;
        m_comboProject->setCurrentIndex(restoreIdx);
    }
    m_comboProject->blockSignals(false);

    ExpressionProject newProj;
    if (currentProject(newProj) && (!hadPrev || newProj.id != prevProj.id)) {
        onProjectChanged();
    }
}

bool MainWindow::currentProject(ExpressionProject &outProj) const {
    const int idx = m_comboProject->currentIndex();
    if (idx >= 0 && idx < m_visibleProjects.size()) {
        outProj = m_visibleProjects.at(idx);
        return true;
    }
    return false;
}

void MainWindow::onSearchClicked() {
    normalizeCoordBoxes();
    IntervalSpec spec;
    if (!buildSpecFromInputs(spec)) {
        QMessageBox::warning(this, QStringLiteral("坐标错误"), QStringLiteral("请输入有效的起止 bp 坐标。"));
        return;
    }

    m_hasCurrentSpec = true;
    m_currentSpec = spec;
    m_btnSearch->setEnabled(false);
    const int searchToken = ++m_progressToken;
    m_progressBar->setRange(0, 0);
    m_progressBar->setFormat(QStringLiteral("查询中..."));
    m_progressBar->setVisible(true);
    statusBar()->showMessage(QStringLiteral("查询 %1 ...").arg(spec.apiRegionStr()));

    m_client->fetchIntervalGenes(
        spec,
        [this, spec, searchToken](const QList<GeneRecord> &genes) {
            m_btnSearch->setEnabled(true);
            if (m_progressToken == searchToken) {
                m_progressBar->setVisible(false);
            }
            m_allGenes = genes;
            m_batchExprCache.clear();
            m_batchExprProjectId.clear();
            refreshGeneTable();
            m_heatmapWidget->setMatrix({}, {}, true);
            refreshHeatmapGeneAndSampleControls();

            statusBar()->showMessage(QStringLiteral("%1 : 共 %2 个基因").arg(spec.apiRegionStr()).arg(genes.size()));
            if (!m_filteredGenes.isEmpty() && m_tableGenes->rowCount() > 0) {
                m_tableGenes->selectRow(0);
            }
            if (m_mainPages->currentIndex() == 1 && !m_allGenes.isEmpty()) {
                ExpressionProject proj;
                if (currentProject(proj)) {
                    runBatchExpressionFetch(m_allGenes, proj, nullptr);
                }
            }
        },
        [this, searchToken](const QString &err) {
            m_btnSearch->setEnabled(true);
            if (m_progressToken == searchToken) {
                m_progressBar->setVisible(false);
            }
            showError(err);
        }
    );
}

void MainWindow::refreshGeneTable() {
    const QString kw = m_editGeneFilter->text().trimmed().toLower();

    m_filteredGenes.clear();
    for (const GeneRecord &g : m_allGenes) {
        if (!kw.isEmpty() && !g.geneId.toLower().contains(kw)) {
            continue;
        }
        m_filteredGenes.append(g);
    }

    m_lblGeneCount->setText(QString::number(m_filteredGenes.size()));

    const QString prevSelId = m_hasSelectedGene ? m_selectedGene.geneId : QString();
    m_tableGenes->setSortingEnabled(false);
    m_tableGenes->blockSignals(true);
    m_tableGenes->setRowCount(m_filteredGenes.size());

    int rowToSelect = -1;
    for (int r = 0; r < m_filteredGenes.size(); ++r) {
        const GeneRecord &g = m_filteredGenes.at(r);

        auto *itemId = new QTableWidgetItem(g.geneId);
        itemId->setData(Qt::UserRole, g.geneId);
        itemId->setFont(QFont(QStringLiteral("Consolas"), 9));

        const QString posText = QStringLiteral("%1 - %2").arg(g.startBp).arg(g.endBp);
        auto *itemPos = new NumericTableItem(posText, static_cast<double>(g.startBp));
        itemPos->setFont(QFont(QStringLiteral("Consolas"), 9));

        m_tableGenes->setItem(r, 0, itemId);
        m_tableGenes->setItem(r, 1, itemPos);

        if (g.geneId == prevSelId) rowToSelect = r;
    }

    m_tableGenes->blockSignals(false);
    m_tableGenes->setSortingEnabled(true);

    m_trackWidget->setData(m_hasCurrentSpec, m_currentSpec, m_filteredGenes, prevSelId);
    if (rowToSelect >= 0) {
        m_tableGenes->selectRow(rowToSelect);
    }
}

void MainWindow::selectGeneById(const QString &geneId) {
    for (int r = 0; r < m_tableGenes->rowCount(); ++r) {
        QTableWidgetItem *it = m_tableGenes->item(r, 0);
        if (it && it->data(Qt::UserRole).toString() == geneId) {
            m_tableGenes->selectRow(r);
            m_tableGenes->scrollToItem(it);
            return;
        }
    }
}

void MainWindow::onTableGeneSelected() {
    const QList<QTableWidgetItem *> sel = m_tableGenes->selectedItems();
    if (sel.isEmpty()) return;
    const int row = sel.first()->row();
    QTableWidgetItem *idItem = m_tableGenes->item(row, 0);
    if (!idItem) return;
    const QString gid = idItem->data(Qt::UserRole).toString();

    for (const GeneRecord &g : m_allGenes) {
        if (g.geneId == gid) {
            m_hasSelectedGene = true;
            m_selectedGene = g;
            m_trackWidget->setSelectedGene(g.geneId);
            m_heatmapWidget->setSelectedGene(g.geneId);
            updateGeneInfoCard(g);
            loadSingleGeneExpression(g);
            break;
        }
    }
}

void MainWindow::onProjectChanged() {
    m_batchExprCache.clear();
    m_batchExprProjectId.clear();
    m_heatmapWidget->setMatrix({}, {}, false);
    refreshHeatmapGeneAndSampleControls();
    if (m_hasSelectedGene) {
        loadSingleGeneExpression(m_selectedGene);
    }
    if (m_mainPages->currentIndex() == 1 && !m_allGenes.isEmpty()) {
        ExpressionProject proj;
        if (currentProject(proj)) {
            runBatchExpressionFetch(m_allGenes, proj, nullptr);
        }
    }
}

void MainWindow::updateGeneInfoCard(const GeneRecord &gene) {
    m_lblSelGeneTitle->setText(
        QStringLiteral("%1   |   chr%2:%3-%4 (%5)")
            .arg(gene.geneId, gene.chrom)
            .arg(gene.startBp)
            .arg(gene.endBp)
            .arg(gene.strand)
    );

    QStringList parts;
    if (!gene.description.isEmpty()) parts.append(gene.description);
    const QString pf = gene.pfam.isEmpty() ? gene.domain : gene.pfam;
    if (!pf.isEmpty()) parts.append(pf);
    const QString descText = parts.join(QStringLiteral("  |  "));
    m_lblSelGeneDesc->setText(descText);
    m_lblSelGeneDesc->setToolTip(descText);

    m_btnOpenJbrowse->setEnabled(!gene.jbrowseUrl.isEmpty());
    m_btnOpenEnsembl->setEnabled(!gene.ensemblUrl.isEmpty());
}

void MainWindow::loadSingleGeneExpression(const GeneRecord &gene) {
    ExpressionProject proj;
    if (!currentProject(proj)) return;

    m_barChart->setLoading(gene.geneId);

    if (!gene.detailLoaded) {
        m_client->fetchGeneDetail(gene, [this](const GeneRecord &updatedGene) {
            syncGeneDetailEverywhere(updatedGene);
        });
    }

    m_client->fetchBatchExpressions(
        {gene},
        proj.id,
        nullptr,
        [this, geneId = gene.geneId](const QHash<QString, GeneExpressionResult> &resMap) {
            if (!m_hasSelectedGene || m_selectedGene.geneId != geneId) return;
            const bool has = resMap.contains(geneId);
            const GeneExpressionResult res = resMap.value(geneId);
            m_barChart->setExpression(geneId, has, res);
            populateSingleExprTable(has, res);
        },
        [this](const QString &err) { showError(err); }
    );
}

void MainWindow::populateSingleExprTable(bool hasRes, const GeneExpressionResult &res) {
    if (!hasRes || !res.found || res.points.isEmpty()) {
        m_tableSingleExpr->setRowCount(0);
        m_tableSingleExpr->setColumnCount(0);
        return;
    }

    const int n = res.points.size();
    m_tableSingleExpr->setRowCount(2);
    m_tableSingleExpr->setColumnCount(n);
    m_tableSingleExpr->setVerticalHeaderLabels({QStringLiteral("均值"), QStringLiteral("SD")});

    QStringList headers;
    headers.reserve(n);
    for (int c = 0; c < n; ++c) {
        const ExpressionPoint &pt = res.points.at(c);
        headers.append(pt.label);

        auto *itVal = new QTableWidgetItem(QString::number(pt.value, 'g', 6));
        itVal->setTextAlignment(Qt::AlignCenter);
        m_tableSingleExpr->setItem(0, c, itVal);

        auto *itStd = new QTableWidgetItem(QString::number(pt.std, 'g', 6));
        itStd->setTextAlignment(Qt::AlignCenter);
        m_tableSingleExpr->setItem(1, c, itStd);
    }
    m_tableSingleExpr->setHorizontalHeaderLabels(headers);
}

void MainWindow::onOpenHeatmapPage() {
    m_mainPages->setCurrentIndex(1);
}

void MainWindow::onDownloadAllExpressions() {
    const QList<GeneRecord> targetGenes = m_filteredGenes.isEmpty() ? m_allGenes : m_filteredGenes;
    ExpressionProject proj;
    if (targetGenes.isEmpty() || !m_hasCurrentSpec) return;
    if (!currentProject(proj)) return;

    const IntervalSpec spec = m_currentSpec;
    const QString defaultName = QStringLiteral("%1_%2-%3.xlsx")
                                    .arg(spec.chrom)
                                    .arg(spec.expStartBp)
                                    .arg(spec.expEndBp);

    const QString filepath = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("保存基因表达"),
        QDir::current().filePath(defaultName),
        QStringLiteral("Excel (*.xlsx);;CSV (*.csv)")
    );
    if (filepath.isEmpty()) return;

    runBatchExpressionFetch(targetGenes, proj, [this, filepath, spec, targetGenes](const QHash<QString, GeneExpressionResult> &exprMap) {
        QString errMsg;
        if (!DataExporter::exportExpressionData(filepath, spec, targetGenes, exprMap, &errMsg)) {
            showError(errMsg);
            return;
        }
        statusBar()->showMessage(QStringLiteral("已保存: ") + filepath);
    });
}

void MainWindow::updateBatchProgressUi(int done, int total, bool finished) {
    const int safeTotal = std::max(1, total);
    const int clampedDone = std::clamp(done, 0, safeTotal);

    auto applyBar = [&](QProgressBar *bar) {
        if (!bar) return;
        bar->setVisible(true);
        if (finished) {
            bar->setRange(0, safeTotal);
            bar->setValue(safeTotal);
            bar->setFormat(QStringLiteral("完成: %v / %m (100%)"));
        } else if (clampedDone == 0 && safeTotal <= 30) {
            bar->setRange(0, 0);
            bar->setFormat(QStringLiteral("正在获取表达 (%1 个基因)...").arg(safeTotal));
        } else {
            bar->setRange(0, safeTotal);
            bar->setValue(clampedDone);
            bar->setFormat(QStringLiteral("正在获取表达: %v / %m (%p%)"));
        }
    };

    applyBar(m_dlProgressBar);
    applyBar(m_progressBar);

    if (finished) {
        const int token = m_progressToken;
        QTimer::singleShot(1500, this, [this, token]() {
            if (m_progressToken != token) return;
            if (m_dlProgressBar) m_dlProgressBar->setVisible(false);
            if (m_progressBar) m_progressBar->setVisible(false);
        });
    } else {
        statusBar()->showMessage(
            QStringLiteral("正在获取表达数据: %1 / %2 ...").arg(clampedDone).arg(safeTotal)
        );
    }
}

void MainWindow::runBatchExpressionFetch(
    const QList<GeneRecord> &genes,
    const ExpressionProject &project,
    std::function<void(const QHash<QString, GeneExpressionResult> &)> afterCb
) {
    const int token = ++m_progressToken;
    m_btnDownloadAll->setEnabled(false);
    m_btnDownloadAll->setText(QStringLiteral("下载中..."));
    m_btnRefreshHeatmap->setEnabled(false);
    updateBatchProgressUi(0, genes.size(), false);

    m_client->fetchBatchExpressions(
        genes,
        project.id,
        [this, token](int done, int total) {
            if (m_progressToken != token) return;
            updateBatchProgressUi(done, total, false);
        },
        [this, genes, projId = project.id, afterCb, token](const QHash<QString, GeneExpressionResult> &exprMap) {
            m_btnDownloadAll->setEnabled(true);
            m_btnDownloadAll->setText(QStringLiteral("下载区间表达"));
            m_btnRefreshHeatmap->setEnabled(true);
            m_batchExprCache = exprMap;
            m_batchExprProjectId = projId;
            m_heatmapWidget->setMatrix(genes, exprMap, false);
            refreshHeatmapGeneAndSampleControls();
            if (afterCb) afterCb(exprMap);
            if (m_progressToken == token) {
                updateBatchProgressUi(genes.size(), genes.size(), true);
            }
        },
        [this, token](const QString &err) {
            m_btnDownloadAll->setEnabled(true);
            m_btnDownloadAll->setText(QStringLiteral("下载区间表达"));
            m_btnRefreshHeatmap->setEnabled(true);
            if (m_progressToken == token) {
                if (m_dlProgressBar) m_dlProgressBar->setVisible(false);
                if (m_progressBar) m_progressBar->setVisible(false);
            }
            showError(err);
        }
    );
}

void MainWindow::copyGeneIds() {
    const QList<GeneRecord> &target = m_filteredGenes.isEmpty() ? m_allGenes : m_filteredGenes;
    if (target.isEmpty()) return;
    QStringList ids;
    ids.reserve(target.size());
    for (const GeneRecord &g : target) ids.append(g.geneId);
    QApplication::clipboard()->setText(ids.join(QLatin1Char('\n')));
    statusBar()->showMessage(QStringLiteral("已复制 %1 个基因").arg(ids.size()));
}

void MainWindow::exportSingleGeneCsv() {
    if (!m_hasSelectedGene || m_tableSingleExpr->columnCount() == 0) return;
    const QString defaultName = m_selectedGene.geneId + QStringLiteral(".csv");
    const QString filepath = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出 CSV"), QDir::current().filePath(defaultName), QStringLiteral("CSV (*.csv)")
    );
    if (filepath.isEmpty()) return;

    QFile f(filepath);
    if (!f.open(QIODevice::WriteOnly)) {
        showError(f.errorString());
        return;
    }
    f.write("\xEF\xBB\xBF");

    const int cols = m_tableSingleExpr->columnCount();
    QStringList headerCols = {QStringLiteral("基因")};
    for (int c = 0; c < cols; ++c) {
        QString h = m_tableSingleExpr->horizontalHeaderItem(c)
                        ? m_tableSingleExpr->horizontalHeaderItem(c)->text()
                        : QString();
        h.replace(QStringLiteral("\""), QStringLiteral("\"\""));
        headerCols.append(QStringLiteral("\"%1\"").arg(h));
    }
    f.write((headerCols.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8());

    for (int r = 0; r < m_tableSingleExpr->rowCount(); ++r) {
        const QString rowLabel = m_tableSingleExpr->verticalHeaderItem(r)
                                     ? m_tableSingleExpr->verticalHeaderItem(r)->text()
                                     : QString();
        QStringList rowCols = {QStringLiteral("%1 (%2)").arg(m_selectedGene.geneId, rowLabel)};
        for (int c = 0; c < cols; ++c) {
            rowCols.append(m_tableSingleExpr->item(r, c) ? m_tableSingleExpr->item(r, c)->text() : QString());
        }
        f.write((rowCols.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8());
    }
    f.close();
    statusBar()->showMessage(QStringLiteral("已保存: ") + filepath);
}

void MainWindow::saveBarChartPng() {
    const QString defaultName = m_hasSelectedGene
                                    ? (m_selectedGene.geneId + QStringLiteral(".png"))
                                    : QStringLiteral("expression.png");
    const QString filepath = QFileDialog::getSaveFileName(
        this, QStringLiteral("保存图片"), QDir::current().filePath(defaultName), QStringLiteral("PNG (*.png)")
    );
    if (filepath.isEmpty()) return;
    m_barChart->grab().save(filepath, "PNG");
    statusBar()->showMessage(QStringLiteral("已保存: ") + filepath);
}

void MainWindow::saveHeatmapPng() {
    const QString defaultName = m_hasCurrentSpec
                                    ? QStringLiteral("heatmap_%1_%2-%3.png")
                                          .arg(m_currentSpec.chrom)
                                          .arg(m_currentSpec.expStartBp)
                                          .arg(m_currentSpec.expEndBp)
                                    : QStringLiteral("heatmap.png");
    const QString filepath = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出图片"), QDir::current().filePath(defaultName), QStringLiteral("PNG (*.png)")
    );
    if (filepath.isEmpty()) return;
    m_heatmapWidget->renderToImage(2.0).save(filepath, "PNG");
    statusBar()->showMessage(QStringLiteral("已保存: ") + filepath);
}

QString MainWindow::buildJBrowseUrlForGene(const GeneRecord &gene) {
    if (!gene.jbrowseUrl.isEmpty()) {
        QUrl u(gene.jbrowseUrl);
        QUrlQuery q(u);
        q.removeAllQueryItems(QStringLiteral("tracklist"));
        q.removeAllQueryItems(QStringLiteral("nav"));
        q.removeAllQueryItems(QStringLiteral("overview"));
        q.removeAllQueryItems(QStringLiteral("fullviewlink"));
        u.setQuery(q);
        return u.toString();
    }
    const qint64 s = std::max<qint64>(1, gene.startBp - 500);
    const qint64 e = std::max<qint64>(s, gene.endBp + 500);
    return QStringLiteral("https://wheatomics.sdau.edu.cn/jbrowse-1.12.3-release/?data=Chinese_Spring2.1&loc=chr%1:%2..%3")
        .arg(gene.chrom)
        .arg(s)
        .arg(e);
}

void MainWindow::syncGeneDetailEverywhere(const GeneRecord &updatedGene) {
    for (GeneRecord &g : m_allGenes) {
        if (g.geneId == updatedGene.geneId) {
            g = updatedGene;
            break;
        }
    }
    for (GeneRecord &g : m_filteredGenes) {
        if (g.geneId == updatedGene.geneId) {
            g = updatedGene;
            break;
        }
    }
    m_trackWidget->updateGeneRecord(updatedGene);
    if (m_hasSelectedGene && m_selectedGene.geneId == updatedGene.geneId) {
        m_selectedGene = updatedGene;
        updateGeneInfoCard(updatedGene);
    }
}

void MainWindow::onTrackGeneHovered(const QString &geneId) {
    for (const GeneRecord &g : m_allGenes) {
        if (g.geneId == geneId) {
            if (!g.detailLoaded) {
                m_client->fetchGeneDetail(g, [this](const GeneRecord &updatedGene) {
                    syncGeneDetailEverywhere(updatedGene);
                });
            }
            break;
        }
    }
}

void MainWindow::openGeneInJBrowse(const QString &geneId) {
    selectGeneById(geneId);

    GeneRecord target;
    bool found = false;
    for (const GeneRecord &g : m_allGenes) {
        if (g.geneId == geneId) {
            target = g;
            found = true;
            break;
        }
    }
    if (!found) return;

    auto launchUrl = [this](const GeneRecord &g) {
        const QString url = buildJBrowseUrlForGene(g);
        if (!url.isEmpty()) {
            QDesktopServices::openUrl(QUrl(url));
            statusBar()->showMessage(QStringLiteral("已打开 JBrowse: %1").arg(g.geneId));
        }
    };

    if (target.detailLoaded || !target.jbrowseUrl.isEmpty()) {
        launchUrl(target);
        return;
    }

    statusBar()->showMessage(QStringLiteral("正在获取 %1 的 JBrowse 链接...").arg(geneId));
    m_client->fetchGeneDetail(target, [this, launchUrl](const GeneRecord &updatedGene) {
        syncGeneDetailEverywhere(updatedGene);
        launchUrl(updatedGene);
    });
}

void MainWindow::openGeneLink(bool isJbrowse) {
    if (!m_hasSelectedGene) return;
    if (isJbrowse) {
        openGeneInJBrowse(m_selectedGene.geneId);
        return;
    }
    if (!m_selectedGene.ensemblUrl.isEmpty()) {
        QDesktopServices::openUrl(QUrl(m_selectedGene.ensemblUrl));
    }
}

void MainWindow::showError(const QString &msg) {
    statusBar()->showMessage(msg);
    QMessageBox::critical(this, QStringLiteral("错误"), msg);
}

void MainWindow::applyTestState(
    const IntervalSpec &spec,
    const QList<GeneRecord> &genes,
    const QList<ExpressionProject> &projects,
    const QHash<QString, GeneExpressionResult> &exprMap
) {
    m_allProjects = projects;
    filterProjectCombo();
    m_hasCurrentSpec = true;
    m_currentSpec = spec;
    m_allGenes = genes;
    refreshGeneTable();
    if (!genes.isEmpty()) {
        const GeneRecord &g0 = genes.first();
        m_hasSelectedGene = true;
        m_selectedGene = g0;
        updateGeneInfoCard(g0);
        const bool has = exprMap.contains(g0.geneId);
        const GeneExpressionResult res = exprMap.value(g0.geneId);
        m_barChart->setExpression(g0.geneId, has, res);
        populateSingleExprTable(has, res);
        m_heatmapWidget->setMatrix(genes, exprMap, true);
        refreshHeatmapGeneAndSampleControls();
    }
}
