#include "DataExporter.h"
#include "MainWindow.h"
#include "WheatOmicsClient.h"
#include "WheatOmicsTypes.h"
#include "Widgets.h"
#include "version.h"

#include <QApplication>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QScrollBar>
#include <QStyleOptionSpinBox>
#include <QTextDocument>
#include <QTextStream>
#include <QTimer>

namespace {

int runSelfTest(QApplication &app, const QString &reportPath) {
    QStringList logs;
    auto logLine = [&logs](const QString &s) { logs.append(s); };

    auto writeReport = [&](int code) -> int {
        QFile f(reportPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream ts(&f);
            for (const QString &l : logs) ts << l << "\n";
        }
        return code;
    };

    MainWindow win(false);
    win.setWindowIcon(app.windowIcon());
    win.show();
    QApplication::processEvents();
    if (app.windowIcon().isNull() || app.windowIcon().pixmap(64, 64).isNull() || win.windowIcon().isNull()) {
        logLine(QStringLiteral("FAIL: application or window icon is null"));
        return writeReport(10);
    }
    const QSize initialSize = win.size();
    logLine(QStringLiteral("Initial window size: %1x%2, defaultProject: %3")
                .arg(initialSize.width()).arg(initialSize.height()).arg(win.currentProjectId()));
    if (win.currentProjectId() != WheatOmicsClient::defaultProjectId()) {
        logLine(QStringLiteral("FAIL: default project mismatch"));
        return writeReport(1);
    }

    const IntervalSpec spec = computeInterval(
        QStringLiteral("5A"), 12065001.0, 12568500.0,
        QStringLiteral("bp"), QStringLiteral("both_pct"), 0.0
    );

    WheatOmicsClient client;
    QList<ExpressionProject> projects;
    QList<GeneRecord> genes;
    QHash<QString, GeneExpressionResult> exprMap;
    QString errMsg;

    {
        QEventLoop loop;
        QTimer::singleShot(25000, &loop, &QEventLoop::quit);
        client.fetchExpressionProjects(
            [&](const QList<ExpressionProject> &res) { projects = res; loop.quit(); },
            [&](const QString &err) { errMsg = err; loop.quit(); }
        );
        loop.exec();
    }
    if (!errMsg.isEmpty() || projects.isEmpty()) {
        logLine(QStringLiteral("FAIL projects: ") + errMsg);
        return writeReport(2);
    }

    {
        QEventLoop loop;
        QTimer::singleShot(25000, &loop, &QEventLoop::quit);
        client.fetchIntervalGenes(
            spec,
            [&](const QList<GeneRecord> &res) { genes = res; loop.quit(); },
            [&](const QString &err) { errMsg = err; loop.quit(); }
        );
        loop.exec();
    }
    if (!errMsg.isEmpty() || genes.size() < 5) {
        logLine(QStringLiteral("FAIL interval genes: ") + errMsg);
        return writeReport(3);
    }

    {
        QEventLoop loop;
        QTimer::singleShot(30000, &loop, &QEventLoop::quit);
        client.fetchBatchExpressions(
            genes,
            WheatOmicsClient::defaultProjectId(),
            nullptr,
            [&](const QHash<QString, GeneExpressionResult> &res) { exprMap = res; loop.quit(); },
            [&](const QString &err) { errMsg = err; loop.quit(); }
        );
        loop.exec();
    }
    if (!errMsg.isEmpty() || exprMap.isEmpty()) {
        logLine(QStringLiteral("FAIL expressions: ") + errMsg);
        return writeReport(4);
    }

    win.applyTestState(spec, genes, projects, exprMap);
    QApplication::processEvents();

    // 1. 验证区间基因模块宽度足以完整显示基因 ID + bp 坐标
    const int genesTblW = win.genesTable()->width();
    logLine(QStringLiteral("Genes table width: %1").arg(genesTblW));
    if (genesTblW < 380) {
        logLine(QStringLiteral("FAIL: genes table width too narrow: %1").arg(genesTblW));
        return writeReport(5);
    }

    // 2. 验证基因数据表为横向排列（2 行: 均值/SD × 15 列样本）
    const int exprRows = win.singleExprTable()->rowCount();
    const int exprCols = win.singleExprTable()->columnCount();
    logLine(QStringLiteral("Horizontal single expr table: %1 rows x %2 cols").arg(exprRows).arg(exprCols));
    if (exprRows != 2 || exprCols != 15) {
        logLine(QStringLiteral("FAIL: expected 2x15 horizontal single expression table"));
        return writeReport(6);
    }

    // 3. 验证柱状图随页面大小自动缩放（无滚动条）
    auto flushLayout = []() {
        QEventLoop loop;
        QTimer::singleShot(30, &loop, &QEventLoop::quit);
        loop.exec();
        QApplication::processEvents();
    };
    const QSize barBefore = win.barChartWidget()->size();
    win.resize(1100, 600);
    flushLayout();
    const QSize barAfterShrink = win.barChartWidget()->size();
    win.resize(initialSize);
    flushLayout();
    const QSize barAfterRestore = win.barChartWidget()->size();
    logLine(QStringLiteral("Bar chart responsive sizes: %1x%2 -> %3x%4 -> %5x%6")
                .arg(barBefore.width()).arg(barBefore.height())
                .arg(barAfterShrink.width()).arg(barAfterShrink.height())
                .arg(barAfterRestore.width()).arg(barAfterRestore.height()));
    if (barAfterShrink.height() >= barBefore.height() || barAfterRestore != barBefore) {
        logLine(QStringLiteral("FAIL: bar chart did not resize responsively with window"));
        return writeReport(7);
    }

    // 3b. 验证下载进度条与状态栏进度条存在且显示/隐藏不改变主窗口尺寸
    if (!win.downloadProgressBar() || !win.statusProgressBar()) {
        logLine(QStringLiteral("FAIL: progress bars missing"));
        return writeReport(11);
    }
    win.downloadProgressBar()->setRange(0, 10);
    win.downloadProgressBar()->setValue(5);
    win.downloadProgressBar()->setVisible(true);
    win.statusProgressBar()->setVisible(true);
    flushLayout();
    if (!win.downloadProgressBar()->isVisible() || win.size() != initialSize) {
        logLine(QStringLiteral("FAIL: showing progress bar altered window size or failed visibility"));
        return writeReport(12);
    }
    win.downloadProgressBar()->setVisible(false);
    win.statusProgressBar()->setVisible(false);
    flushLayout();

    // 4. 验证 ModernControlStyle 的 '-'/'+' 按钮区域与下拉框渲染
    QStyleOptionSpinBox spinOpt;
    spinOpt.initFrom(win.expandSpinBox());
    const QRect downR = win.expandSpinBox()->style()->subControlRect(QStyle::CC_SpinBox, &spinOpt, QStyle::SC_SpinBoxDown, win.expandSpinBox());
    const QRect upR = win.expandSpinBox()->style()->subControlRect(QStyle::CC_SpinBox, &spinOpt, QStyle::SC_SpinBoxUp, win.expandSpinBox());
    const QStyle::SubControl hitDown = win.expandSpinBox()->style()->hitTestComplexControl(QStyle::CC_SpinBox, &spinOpt, downR.center(), win.expandSpinBox());
    const QStyle::SubControl hitUp = win.expandSpinBox()->style()->hitTestComplexControl(QStyle::CC_SpinBox, &spinOpt, upR.center(), win.expandSpinBox());
    if (hitDown != QStyle::SC_SpinBoxDown || hitUp != QStyle::SC_SpinBoxUp) {
        logLine(QStringLiteral("FAIL: spinbox '-'/'+' hit-test failed"));
        return writeReport(8);
    }
    const QPixmap spinPix = win.expandSpinBox()->grab();
    const QPixmap comboPix = win.chromComboBox()->grab();
    const QPixmap trackPix = win.trackWidget()->grab();
    if (spinPix.isNull() || comboPix.isNull() || trackPix.isNull()) {
        logLine(QStringLiteral("FAIL: control or track grab failed"));
        return writeReport(9);
    }

    // 5. 验证顶部基因条正负链悬停提示 (-> / <-) 与双击 JBrowse 链接构造
    GeneRecord posGene;
    posGene.geneId = QStringLiteral("TraesCS5A03G0035400");
    posGene.chrom = QStringLiteral("5A");
    posGene.startBp = 12529770;
    posGene.endBp = 12533605;
    posGene.strand = QStringLiteral("+");
    posGene.domain = QStringLiteral("PF00025: ADP-ribosylation factor family");
    posGene.jbrowseUrl = QStringLiteral("http://wheatomics.sdau.edu.cn/jbrowse-1.12.3-release/?data=Chinese_Spring1.0&loc=chr5A:10196559..10201560&tracks=IWGSCv1.1_HC_LC&tracklist=0&nav=0&overview=0&fullviewlink=0");

    GeneRecord negGene = posGene;
    negGene.geneId = QStringLiteral("TraesCS5A03G0035500");
    negGene.strand = QStringLiteral("-");
    negGene.jbrowseUrl.clear();

    QTextDocument docPos;
    docPos.setHtml(GenomicIntervalTrackWidget::buildGeneTooltipHtml(posGene));
    const QString posPlain = docPos.toPlainText();
    QTextDocument docNeg;
    docNeg.setHtml(GenomicIntervalTrackWidget::buildGeneTooltipHtml(negGene));
    const QString negPlain = docNeg.toPlainText();

    if (!posPlain.contains(QStringLiteral("->")) || !posPlain.contains(QStringLiteral("PF00025")) ||
        !posPlain.contains(QStringLiteral("JBrowse")) || !negPlain.contains(QStringLiteral("<-"))) {
        logLine(QStringLiteral("FAIL: track hover tooltip verification failed"));
        return writeReport(13);
    }

    const QString jbFull = MainWindow::buildJBrowseUrlForGene(posGene);
    const QString jbFallback = MainWindow::buildJBrowseUrlForGene(negGene);
    logLine(QStringLiteral("JBrowse URLs: %1 | %2").arg(jbFull, jbFallback));
    if (jbFull.contains(QStringLiteral("nav=0")) || !jbFull.contains(QStringLiteral("loc=")) ||
        !jbFallback.contains(QStringLiteral("loc=chr5A:"))) {
        logLine(QStringLiteral("FAIL: JBrowse URL build check failed"));
        return writeReport(14);
    }

    logLine(QStringLiteral("ALL_V5_CPP_TESTS_PASSED"));
    Q_UNUSED(app);
    return writeReport(0);
}

} // namespace

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("WheatOmicsTool"));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setStyle(new ModernControlStyle());
    const QIcon appIcon(QStringLiteral(":/icons/app_icon.png"));
    app.setWindowIcon(appIcon);

    const QStringList args = app.arguments();
    const int testIdx = args.indexOf(QStringLiteral("--self-test"));
    if (testIdx >= 0 && testIdx + 1 < args.size()) {
        return runSelfTest(app, args.at(testIdx + 1));
    }

    MainWindow win(true);
    win.setWindowIcon(appIcon);
    win.show();
    return app.exec();
}
