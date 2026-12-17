#include "Widgets.h"

#include <QAbstractSpinBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QInputDialog>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QResizeEvent>
#include <QSet>
#include <QSizePolicy>
#include <QStyleFactory>
#include <QStyleOptionComboBox>
#include <QStyleOptionSpinBox>
#include <QToolTip>
#include <algorithm>
#include <cmath>
#include <functional>

namespace {

QColor tissueColor(const QString &label) {
    const QString low = label.toLower();
    if (low.contains(QStringLiteral("root"))) return QColor(0xD9, 0x77, 0x06);
    if (low.contains(QStringLiteral("stem")) || low.contains(QStringLiteral("internode")) || low.contains(QStringLiteral("shoot")))
        return QColor(0x0D, 0x94, 0x88);
    if (low.contains(QStringLiteral("leaf")) || low.contains(QStringLiteral("blade")) || low.contains(QStringLiteral("sheath")) || low.contains(QStringLiteral("flag")))
        return QColor(0x16, 0xA3, 0x4A);
    if (low.contains(QStringLiteral("spike")) || low.contains(QStringLiteral("anther")) || low.contains(QStringLiteral("floret")) || low.contains(QStringLiteral("awn")))
        return QColor(0x7C, 0x3A, 0xED);
    if (low.contains(QStringLiteral("grain")) || low.contains(QStringLiteral("seed")) || low.contains(QStringLiteral("endosperm")) || low.contains(QStringLiteral("embryo")))
        return QColor(0xCA, 0x8A, 0x04);
    if (low.contains(QStringLiteral("ck")) || low.contains(QStringLiteral("control")) || low.contains(QStringLiteral("0h")) || low.contains(QStringLiteral("0d")) || low.contains(QStringLiteral("dmso")))
        return QColor(0x64, 0x74, 0x8B);
    return QColor(0x25, 0x63, 0xEB);
}

QColor lerpColor(const QColor &a, const QColor &b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    return QColor(
        static_cast<int>(std::round(a.red() + t * (b.red() - a.red()))),
        static_cast<int>(std::round(a.green() + t * (b.green() - a.green()))),
        static_cast<int>(std::round(a.blue() + t * (b.blue() - a.blue())))
    );
}

// 层次聚类（Average-linkage UPGMA），用于少量或中等数量基因（N <= 400）的表达谱快速聚类排序
QList<int> hierarchicalClusterOrder(const QList<QVector<double>> &vectors, const QList<QVector<bool>> &hasMask) {
    const int n = vectors.size();
    QList<int> order;
    order.reserve(n);
    if (n <= 2) {
        for (int i = 0; i < n; ++i) order.append(i);
        return order;
    }

    const int dim = vectors.first().size();
    QVector<double> leafDist(n * n, 0.0);
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            double sq = 0.0;
            int cnt = 0;
            for (int k = 0; k < dim; ++k) {
                if (hasMask[i][k] && hasMask[j][k]) {
                    const double d = vectors[i][k] - vectors[j][k];
                    sq += d * d;
                    cnt++;
                }
            }
            const double dist = (cnt > 0) ? std::sqrt(sq / cnt) : 0.0;
            leafDist[i * n + j] = dist;
            leafDist[j * n + i] = dist;
        }
    }

    struct ClusterNode {
        int left = -1;
        int right = -1;
        int leafIdx = -1;
        int size = 1;
        bool active = true;
    };

    QVector<ClusterNode> nodes(2 * n - 1);
    for (int i = 0; i < n; ++i) {
        nodes[i].leafIdx = i;
        nodes[i].size = 1;
        nodes[i].active = true;
    }

    const int maxNodes = 2 * n - 1;
    QVector<double> cDist(maxNodes * maxNodes, 0.0);
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            cDist[i * maxNodes + j] = leafDist[i * n + j];
            cDist[j * maxNodes + i] = leafDist[i * n + j];
        }
    }

    int nextId = n;
    for (int step = 0; step < n - 1; ++step) {
        double bestD = 1e300;
        int bestA = -1;
        int bestB = -1;
        for (int i = 0; i < nextId; ++i) {
            if (!nodes[i].active) continue;
            for (int j = i + 1; j < nextId; ++j) {
                if (!nodes[j].active) continue;
                const double d = cDist[i * maxNodes + j];
                if (d < bestD) {
                    bestD = d;
                    bestA = i;
                    bestB = j;
                }
            }
        }
        if (bestA < 0 || bestB < 0) break;

        nodes[bestA].active = false;
        nodes[bestB].active = false;
        const int merged = nextId++;
        nodes[merged].left = bestA;
        nodes[merged].right = bestB;
        nodes[merged].size = nodes[bestA].size + nodes[bestB].size;
        nodes[merged].active = true;

        const double sa = nodes[bestA].size;
        const double sb = nodes[bestB].size;
        for (int k = 0; k < merged; ++k) {
            if (!nodes[k].active) continue;
            const double d = (sa * cDist[bestA * maxNodes + k] + sb * cDist[bestB * maxNodes + k]) / (sa + sb);
            cDist[merged * maxNodes + k] = d;
            cDist[k * maxNodes + merged] = d;
        }
    }

    std::function<void(int)> traverse = [&](int idx) {
        if (idx < 0) return;
        if (nodes[idx].leafIdx >= 0) {
            order.append(nodes[idx].leafIdx);
            return;
        }
        traverse(nodes[idx].left);
        traverse(nodes[idx].right);
    };
    traverse(nextId - 1);
    return order;
}

} // namespace

// ==================== ModernControlStyle ====================

ModernControlStyle::ModernControlStyle()
    : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{}

void ModernControlStyle::polish(QWidget *widget) {
    QProxyStyle::polish(widget);
    if (!widget) return;
    if (qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QComboBox *>(widget)) {
        widget->setAttribute(Qt::WA_Hover, true);
    }
    if (qobject_cast<QPushButton *>(widget) || qobject_cast<QComboBox *>(widget)) {
        widget->setCursor(Qt::PointingHandCursor);
    }
}

QSize ModernControlStyle::sizeFromContents(
    ContentsType type,
    const QStyleOption *option,
    const QSize &size,
    const QWidget *widget
) const {
    QSize sz = QProxyStyle::sizeFromContents(type, option, size, widget);
    if (type == CT_SpinBox) {
        sz.setWidth(sz.width() + 36);
        sz.setHeight(std::max(28, sz.height()));
    } else if (type == CT_ComboBox) {
        sz.setWidth(sz.width() + 14);
        sz.setHeight(std::max(28, sz.height()));
    } else if (type == CT_ItemViewItem) {
        sz.setHeight(std::max(26, sz.height()));
    }
    return sz;
}

QRect ModernControlStyle::subControlRect(
    ComplexControl cc,
    const QStyleOptionComplex *opt,
    SubControl sc,
    const QWidget *widget
) const {
    if (cc == CC_SpinBox && opt) {
        const QRect r = opt->rect;
        constexpr int btnW = 23;
        switch (sc) {
            case SC_SpinBoxFrame:
                return r;
            case SC_SpinBoxDown:
                return QRect(r.right() - 2 * btnW + 1, r.top() + 1, btnW, std::max(1, r.height() - 2));
            case SC_SpinBoxUp:
                return QRect(r.right() - btnW + 1, r.top() + 1, btnW - 1, std::max(1, r.height() - 2));
            case SC_SpinBoxEditField:
                return QRect(r.left() + 4, r.top() + 2, std::max(20, r.width() - 2 * btnW - 6), std::max(1, r.height() - 4));
            default:
                break;
        }
    } else if (cc == CC_ComboBox && opt) {
        const QRect r = opt->rect;
        constexpr int arrowZoneW = 28;
        switch (sc) {
            case SC_ComboBoxFrame:
                return r;
            case SC_ComboBoxArrow:
                return QRect(r.right() - arrowZoneW + 1, r.top() + 1, arrowZoneW - 1, std::max(1, r.height() - 2));
            case SC_ComboBoxEditField:
                return QRect(r.left() + 8, r.top() + 2, std::max(16, r.width() - arrowZoneW - 10), std::max(1, r.height() - 4));
            default:
                break;
        }
    }
    return QProxyStyle::subControlRect(cc, opt, sc, widget);
}

QStyle::SubControl ModernControlStyle::hitTestComplexControl(
    ComplexControl cc,
    const QStyleOptionComplex *opt,
    const QPoint &pt,
    const QWidget *widget
) const {
    if (cc == CC_SpinBox && opt) {
        if (subControlRect(CC_SpinBox, opt, SC_SpinBoxUp, widget).contains(pt)) return SC_SpinBoxUp;
        if (subControlRect(CC_SpinBox, opt, SC_SpinBoxDown, widget).contains(pt)) return SC_SpinBoxDown;
        if (subControlRect(CC_SpinBox, opt, SC_SpinBoxEditField, widget).contains(pt)) return SC_SpinBoxEditField;
        return SC_None;
    }
    return QProxyStyle::hitTestComplexControl(cc, opt, pt, widget);
}

void ModernControlStyle::drawComplexControl(
    ComplexControl cc,
    const QStyleOptionComplex *opt,
    QPainter *painter,
    const QWidget *widget
) const {
    if (cc == CC_SpinBox) {
        const auto *spinOpt = qstyleoption_cast<const QStyleOptionSpinBox *>(opt);
        if (spinOpt && painter) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);

            const QRect r = spinOpt->rect;
            const QRectF rf(r.left() + 0.5, r.top() + 0.5, r.width() - 1.0, r.height() - 1.0);
            const bool enabled = spinOpt->state & State_Enabled;
            const bool focused = spinOpt->state & State_HasFocus;
            const bool hovered = spinOpt->state & State_MouseOver;
            const bool sunken = spinOpt->state & State_Sunken;

            QPainterPath clipPath;
            clipPath.addRoundedRect(rf, 4.5, 4.5);

            painter->fillPath(clipPath, enabled ? QColor(0xFF, 0xFF, 0xFF) : QColor(0xF8, 0xFA, 0xFC));

            const QRect downRect = subControlRect(CC_SpinBox, spinOpt, SC_SpinBoxDown, widget);
            const QRect upRect = subControlRect(CC_SpinBox, spinOpt, SC_SpinBoxUp, widget);

            painter->save();
            painter->setClipPath(clipPath);

            const bool downEnabled = enabled && (spinOpt->stepEnabled & QAbstractSpinBox::StepDownEnabled);
            const bool upEnabled = enabled && (spinOpt->stepEnabled & QAbstractSpinBox::StepUpEnabled);
            const bool downHot = downEnabled && hovered && (spinOpt->activeSubControls & SC_SpinBoxDown);
            const bool upHot = upEnabled && hovered && (spinOpt->activeSubControls & SC_SpinBoxUp);

            QColor downBg(0xF8, 0xFA, 0xFC);
            if (downHot) downBg = sunken ? QColor(0xDB, 0xEA, 0xFE) : QColor(0xEF, 0xF6, 0xFF);
            painter->fillRect(downRect, downBg);

            QColor upBg(0xF8, 0xFA, 0xFC);
            if (upHot) upBg = sunken ? QColor(0xDB, 0xEA, 0xFE) : QColor(0xEF, 0xF6, 0xFF);
            painter->fillRect(upRect, upBg);

            // 分隔线
            painter->setPen(QPen(QColor(0xE2, 0xE8, 0xF0), 1.0));
            painter->drawLine(QPointF(downRect.left() + 0.5, r.top() + 1), QPointF(downRect.left() + 0.5, r.bottom()));
            painter->drawLine(QPointF(upRect.left() + 0.5, r.top() + 1), QPointF(upRect.left() + 0.5, r.bottom()));

            // 绘制矢量 '-' 图标
            const QColor downFg = !downEnabled ? QColor(0xCB, 0xD5, 0xE1)
                                               : (downHot ? QColor(0x1D, 0x4E, 0xD8) : QColor(0x33, 0x41, 0x55));
            painter->setPen(QPen(downFg, 1.7, Qt::SolidLine, Qt::RoundCap));
            const QPointF dc = QRectF(downRect).center();
            painter->drawLine(QPointF(dc.x() - 4.2, dc.y()), QPointF(dc.x() + 4.2, dc.y()));

            // 绘制矢量 '+' 图标
            const QColor upFg = !upEnabled ? QColor(0xCB, 0xD5, 0xE1)
                                           : (upHot ? QColor(0x1D, 0x4E, 0xD8) : QColor(0x33, 0x41, 0x55));
            painter->setPen(QPen(upFg, 1.7, Qt::SolidLine, Qt::RoundCap));
            const QPointF uc = QRectF(upRect).center();
            painter->drawLine(QPointF(uc.x() - 4.2, uc.y()), QPointF(uc.x() + 4.2, uc.y()));
            painter->drawLine(QPointF(uc.x(), uc.y() - 4.2), QPointF(uc.x(), uc.y() + 4.2));

            painter->restore();

            QColor borderC = QColor(0xCB, 0xD5, 0xE1);
            double borderW = 1.0;
            if (focused) {
                borderC = QColor(0x25, 0x63, 0xEB);
                borderW = 1.5;
            } else if (hovered && enabled) {
                borderC = QColor(0x94, 0xA3, 0xB8);
            }
            painter->setPen(QPen(borderC, borderW));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(rf, 4.5, 4.5);

            painter->restore();
            return;
        }
    } else if (cc == CC_ComboBox) {
        const auto *cbOpt = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
        if (cbOpt && painter) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);

            const QRect r = cbOpt->rect;
            const QRectF rf(r.left() + 0.5, r.top() + 0.5, r.width() - 1.0, r.height() - 1.0);
            const bool enabled = cbOpt->state & State_Enabled;
            const bool focused = cbOpt->state & State_HasFocus;
            const bool hovered = cbOpt->state & State_MouseOver;
            const bool open = cbOpt->state & State_On;

            QPainterPath clipPath;
            clipPath.addRoundedRect(rf, 4.5, 4.5);

            painter->fillPath(clipPath, enabled ? QColor(0xFF, 0xFF, 0xFF) : QColor(0xF8, 0xFA, 0xFC));

            const QRect arrowRect = subControlRect(CC_ComboBox, cbOpt, SC_ComboBoxArrow, widget);
            painter->save();
            painter->setClipPath(clipPath);
            QColor arrowBg(0xF8, 0xFA, 0xFC);
            if (enabled && (open || hovered)) {
                arrowBg = open ? QColor(0xDB, 0xEA, 0xFE) : QColor(0xEF, 0xF6, 0xFF);
            }
            painter->fillRect(arrowRect, arrowBg);
            painter->setPen(QPen(QColor(0xE2, 0xE8, 0xF0), 1.0));
            painter->drawLine(QPointF(arrowRect.left() + 0.5, r.top() + 1), QPointF(arrowRect.left() + 0.5, r.bottom()));

            const QColor chevC = !enabled ? QColor(0xCB, 0xD5, 0xE1)
                                          : ((open || hovered) ? QColor(0x25, 0x63, 0xEB) : QColor(0x47, 0x55, 0x69));
            painter->setPen(QPen(chevC, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF ac = QRectF(arrowRect).center();
            QPainterPath chev;
            if (open) {
                chev.moveTo(ac.x() - 4.2, ac.y() + 2.0);
                chev.lineTo(ac.x(), ac.y() - 2.4);
                chev.lineTo(ac.x() + 4.2, ac.y() + 2.0);
            } else {
                chev.moveTo(ac.x() - 4.2, ac.y() - 2.0);
                chev.lineTo(ac.x(), ac.y() + 2.4);
                chev.lineTo(ac.x() + 4.2, ac.y() - 2.0);
            }
            painter->drawPath(chev);
            painter->restore();

            QColor borderC = QColor(0xCB, 0xD5, 0xE1);
            double borderW = 1.0;
            if (focused || open) {
                borderC = QColor(0x25, 0x63, 0xEB);
                borderW = 1.5;
            } else if (hovered && enabled) {
                borderC = QColor(0x94, 0xA3, 0xB8);
            }
            painter->setPen(QPen(borderC, borderW));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(rf, 4.5, 4.5);

            painter->restore();
            return;
        }
    }
    QProxyStyle::drawComplexControl(cc, opt, painter, widget);
}

// ==================== CanvasScrollArea ====================

CanvasScrollArea::CanvasScrollArea(QWidget *parent)
    : QScrollArea(parent)
{
    setWidgetResizable(false);
    setMinimumSize(120, 120);
}

void CanvasScrollArea::setCanvasWidget(QWidget *canvas, std::function<QSize()> desiredSizeFn) {
    m_canvas = canvas;
    m_desiredSizeFn = std::move(desiredSizeFn);
    if (m_canvas) {
        m_canvas->setMinimumSize(0, 0);
        setWidget(m_canvas);
        syncCanvasGeometry();
    }
}

void CanvasScrollArea::syncCanvasGeometry() {
    if (!m_canvas) return;
    const QSize vp = viewport()->size();
    const QSize want = m_desiredSizeFn ? m_desiredSizeFn() : QSize(100, 100);
    const int targetW = std::max(vp.width(), want.width());
    const int targetH = std::max(vp.height(), want.height());
    if (m_canvas->size() != QSize(targetW, targetH)) {
        m_canvas->resize(targetW, targetH);
    }
    m_canvas->update();
}

void CanvasScrollArea::resizeEvent(QResizeEvent *event) {
    QScrollArea::resizeEvent(event);
    syncCanvasGeometry();
}

// ==================== GenomicIntervalTrackWidget ====================

GenomicIntervalTrackWidget::GenomicIntervalTrackWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumWidth(200);
    setMinimumHeight(110);
    setMaximumHeight(125);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void GenomicIntervalTrackWidget::setData(
    bool hasSpec,
    const IntervalSpec &spec,
    const QList<GeneRecord> &genes,
    const QString &selectedGeneId
) {
    m_hasSpec = hasSpec;
    m_spec = spec;
    m_genes = genes;
    m_selectedGeneId = selectedGeneId;
    m_hoveredGeneId.clear();
    update();
}

void GenomicIntervalTrackWidget::setSelectedGene(const QString &geneId) {
    if (m_selectedGeneId != geneId) {
        m_selectedGeneId = geneId;
        update();
    }
}

void GenomicIntervalTrackWidget::updateGeneRecord(const GeneRecord &gene) {
    for (GeneRecord &g : m_genes) {
        if (g.geneId == gene.geneId) {
            g = gene;
            break;
        }
    }
    for (auto &hb : m_hitBoxes) {
        if (hb.second.geneId == gene.geneId) {
            hb.second = gene;
        }
    }
    if (underMouse() && m_hoveredGeneId == gene.geneId) {
        QToolTip::showText(m_lastHoverGlobalPos, buildGeneTooltipHtml(gene), this);
    }
}

QString GenomicIntervalTrackWidget::buildGeneTooltipHtml(const GeneRecord &gene) {
    auto truncateText = [](const QString &s, int maxLen) -> QString {
        const QString clean = s.trimmed();
        if (clean.size() <= maxLen) return clean;
        return clean.left(maxLen - 3) + QStringLiteral("...");
    };

    const bool isMinus = (gene.strand.trimmed() == QLatin1String("-"));
    const QString dirHtml = isMinus
                                ? QStringLiteral("<span style='color:#D97706;font-weight:bold;'>&lt;- (-)</span>")
                                : QStringLiteral("<span style='color:#059669;font-weight:bold;'>-&gt; (+)</span>");
    const qint64 lenBp = std::max<qint64>(0, gene.endBp - gene.startBp);

    QStringList lines;
    lines.append(QStringLiteral("<b>%1</b> &nbsp; %2")
                     .arg(gene.geneId.toHtmlEscaped(), dirHtml));
    lines.append(QStringLiteral("chr%1: %2 - %3 (%4 bp)")
                     .arg(gene.chrom.toHtmlEscaped())
                     .arg(gene.startBp)
                     .arg(gene.endBp)
                     .arg(lenBp));
    if (!gene.gene02g.isEmpty()) {
        lines.append(QStringLiteral("02G: %1").arg(gene.gene02g.toHtmlEscaped()));
    }
    if (!gene.description.isEmpty()) {
        lines.append(QStringLiteral("描述: %1").arg(truncateText(gene.description, 90).toHtmlEscaped()));
    }
    const QString dom = !gene.pfam.isEmpty() ? gene.pfam : gene.domain;
    if (!dom.isEmpty()) {
        lines.append(QStringLiteral("结构域: %1").arg(truncateText(dom, 90).toHtmlEscaped()));
    }
    if (!gene.proteinLength.isEmpty()) {
        lines.append(QStringLiteral("蛋白长度: %1 aa").arg(gene.proteinLength.toHtmlEscaped()));
    }
    lines.append(QStringLiteral("<span style='color:#2563EB;'>双击打开 JBrowse</span>"));
    return lines.join(QStringLiteral("<br>"));
}

void GenomicIntervalTrackWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const QRect r = rect();
    p.fillRect(r, QColor(0xFF, 0xFF, 0xFF));
    p.setPen(QPen(QColor(0xCB, 0xD5, 0xE1), 1.0));
    p.drawRoundedRect(QRectF(0.5, 0.5, r.width() - 1.0, r.height() - 1.0), 5.0, 5.0);

    if (!m_hasSpec) {
        return;
    }

    const double marginL = 22.0;
    const double marginR = 22.0;
    const double trackW = std::max(50.0, r.width() - marginL - marginR);
    const double spanBp = std::max<double>(1.0, static_cast<double>(m_spec.expEndBp - m_spec.expStartBp));

    auto bpToX = [&](double bp) -> double {
        const double ratio = std::clamp((bp - static_cast<double>(m_spec.expStartBp)) / spanBp, 0.0, 1.0);
        return marginL + ratio * trackW;
    };

    const double bandTop = 26.0;
    const double bandH = r.height() - 46.0;
    p.fillRect(QRectF(marginL, bandTop, trackW, bandH), QColor(0xF8, 0xFA, 0xFC));

    QFont titleFont(QStringLiteral("Microsoft YaHei"), 9);
    titleFont.setWeight(QFont::DemiBold);
    p.setFont(titleFont);
    p.setPen(QColor(0x1E, 0x29, 0x3B));
    const QString titleStr = QStringLiteral("chr%1 : %2 - %3  (%4)")
                                 .arg(m_spec.chrom)
                                 .arg(m_spec.expStartBp)
                                 .arg(m_spec.expEndBp)
                                 .arg(m_genes.size());
    p.drawText(QRectF(marginL, 4.0, trackW, 20.0), Qt::AlignVCenter | Qt::AlignLeft, titleStr);

    const double axisY = bandTop + bandH;
    p.setPen(QPen(QColor(0x94, 0xA3, 0xB8), 1.0));
    p.drawLine(QPointF(marginL, axisY), QPointF(marginL + trackW, axisY));

    p.setFont(QFont(QStringLiteral("Consolas"), 8));
    const int numTicks = 5;
    for (int i = 0; i <= numTicks; ++i) {
        const double frac = static_cast<double>(i) / numTicks;
        const double tx = marginL + frac * trackW;
        const qint64 bpVal = m_spec.expStartBp + static_cast<qint64>(std::llround(frac * spanBp));
        p.setPen(QPen(QColor(0x94, 0xA3, 0xB8), 1.0));
        p.drawLine(QPointF(tx, axisY), QPointF(tx, axisY + 4.0));

        const QString lbl = QString::number(bpVal);
        int align = Qt::AlignCenter;
        double boxX = tx - 50.0;
        if (i == 0) {
            align = Qt::AlignLeft | Qt::AlignVCenter;
            boxX = tx;
        } else if (i == numTicks) {
            align = Qt::AlignRight | Qt::AlignVCenter;
            boxX = tx - 100.0;
        }
        p.setPen(QColor(0x47, 0x55, 0x69));
        p.drawText(QRectF(boxX, axisY + 3.0, 100.0, 15.0), align, lbl);
    }

    m_hitBoxes.clear();
    if (m_genes.isEmpty()) {
        return;
    }

    const int numLanes = 3;
    double laneEnds[numLanes] = {-1e9, -1e9, -1e9};
    const double laneH = (bandH - 8.0) / numLanes;

    bool hasHovRect = false;
    QRectF hovRect;
    GeneRecord hovGene;

    for (const GeneRecord &g : m_genes) {
        const double gx1 = bpToX(g.startBp);
        const double gx2 = bpToX(g.endBp);
        const double gw = std::max(8.0, gx2 - gx1);

        int chosenLane = -1;
        for (int ln = 0; ln < numLanes; ++ln) {
            if (gx1 >= laneEnds[ln] + 4.0) {
                chosenLane = ln;
                break;
            }
        }
        if (chosenLane < 0) {
            chosenLane = 0;
            for (int ln = 1; ln < numLanes; ++ln) {
                if (laneEnds[ln] < laneEnds[chosenLane]) chosenLane = ln;
            }
        }

        laneEnds[chosenLane] = gx1 + gw;
        const double gy = bandTop + 4.0 + chosenLane * laneH;
        const double gh = std::min(15.0, laneH - 3.0);
        const QRectF gRect(gx1, gy, gw, gh);
        m_hitBoxes.append({gRect, g});

        const bool isSel = (g.geneId == m_selectedGeneId);
        const bool isHov = (g.geneId == m_hoveredGeneId);

        QColor fillC = isSel ? QColor(0xDC, 0x26, 0x26) : QColor(0x25, 0x63, 0xEB);
        if (isHov && !isSel) fillC = fillC.lighter(118);

        if (isSel || isHov) {
            p.setPen(QPen(QColor(0x1E, 0x29, 0x3B), 1.3));
        } else {
            p.setPen(Qt::NoPen);
        }
        p.setBrush(fillC);
        p.drawRoundedRect(gRect, 3.0, 3.0);

        if (gw >= 14.0) {
            const QString innerArrow = (g.strand.trimmed() == QLatin1String("-"))
                                           ? QStringLiteral("←")
                                           : QStringLiteral("→");
            p.setFont(QFont(QStringLiteral("Segoe UI"), 8, QFont::Bold));
            p.setPen(QColor(0xFF, 0xFF, 0xFF));
            p.drawText(gRect, Qt::AlignCenter, innerArrow);
        }

        if (isHov) {
            hasHovRect = true;
            hovRect = gRect;
            hovGene = g;
        }
    }

    if (hasHovRect) {
        const bool isMinus = (hovGene.strand.trimmed() == QLatin1String("-"));
        const QString badgeText = isMinus ? QStringLiteral("<-") : QStringLiteral("->");
        QFont badgeFont(QStringLiteral("Consolas"), 8, QFont::Bold);
        p.setFont(badgeFont);
        const QFontMetrics fm(badgeFont);
        const double bw = fm.horizontalAdvance(badgeText) + 8.0;
        const double bh = 14.0;
        double bx = hovRect.center().x() - bw * 0.5;
        bx = std::clamp(bx, marginL, marginL + trackW - bw);
        double by = hovRect.top() - bh - 2.0;
        if (by < 2.0) {
            by = hovRect.bottom() + 2.0;
        }
        const QRectF badgeRect(bx, by, bw, bh);
        p.setPen(QPen(isMinus ? QColor(0xD9, 0x77, 0x06) : QColor(0x05, 0x96, 0x69), 1.0));
        p.setBrush(QColor(0xFF, 0xFF, 0xFF, 238));
        p.drawRoundedRect(badgeRect, 3.0, 3.0);
        p.setPen(isMinus ? QColor(0xB4, 0x53, 0x09) : QColor(0x04, 0x78, 0x57));
        p.drawText(badgeRect, Qt::AlignCenter, badgeText);
    }
}

void GenomicIntervalTrackWidget::mouseMoveEvent(QMouseEvent *event) {
    const QPointF pos = event->position();
    m_lastHoverGlobalPos = event->globalPosition().toPoint();
    const GeneRecord *hit = nullptr;
    for (int i = m_hitBoxes.size() - 1; i >= 0; --i) {
        if (m_hitBoxes[i].first.adjusted(-2, -2, 2, 2).contains(pos)) {
            hit = &m_hitBoxes[i].second;
            break;
        }
    }

    const QString newHov = hit ? hit->geneId : QString();
    if (newHov != m_hoveredGeneId) {
        m_hoveredGeneId = newHov;
        update();
        if (!newHov.isEmpty()) {
            emit geneHovered(newHov);
        }
    }

    if (hit) {
        setCursor(Qt::PointingHandCursor);
        QToolTip::showText(m_lastHoverGlobalPos, buildGeneTooltipHtml(*hit), this);
    } else {
        setCursor(Qt::ArrowCursor);
        QToolTip::hideText();
    }
}

void GenomicIntervalTrackWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        const QPointF pos = event->position();
        for (int i = m_hitBoxes.size() - 1; i >= 0; --i) {
            if (m_hitBoxes[i].first.adjusted(-2, -2, 2, 2).contains(pos)) {
                emit geneClicked(m_hitBoxes[i].second.geneId);
                break;
            }
        }
    }
}

void GenomicIntervalTrackWidget::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        const QPointF pos = event->position();
        for (int i = m_hitBoxes.size() - 1; i >= 0; --i) {
            if (m_hitBoxes[i].first.adjusted(-2, -2, 2, 2).contains(pos)) {
                emit geneDoubleClicked(m_hitBoxes[i].second.geneId);
                event->accept();
                return;
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void GenomicIntervalTrackWidget::leaveEvent(QEvent *event) {
    if (!m_hoveredGeneId.isEmpty()) {
        m_hoveredGeneId.clear();
        update();
    }
    setCursor(Qt::ArrowCursor);
    QToolTip::hideText();
    QWidget::leaveEvent(event);
}

// ==================== ExpressionBarChartWidget ====================

ExpressionBarChartWidget::ExpressionBarChartWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumSize(160, 150);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ExpressionBarChartWidget::setLoading(const QString &geneId) {
    m_geneId = geneId;
    m_loading = true;
    m_points.clear();
    m_hoveredIdx = -1;
    update();
}

void ExpressionBarChartWidget::setExpression(
    const QString &geneId,
    bool hasResult,
    const GeneExpressionResult &result
) {
    m_geneId = geneId;
    m_loading = false;
    m_hoveredIdx = -1;

    if (hasResult && result.found && !result.points.isEmpty()) {
        m_found = true;
        m_points = result.points;
    } else {
        m_found = false;
        m_points.clear();
    }
    update();
}

void ExpressionBarChartWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const QRect r = rect();
    p.fillRect(r, QColor(0xFF, 0xFF, 0xFF));

    if (m_loading) {
        p.setPen(QColor(0x64, 0x74, 0x8B));
        p.setFont(QFont(QStringLiteral("Microsoft YaHei"), 10));
        p.drawText(r, Qt::AlignCenter, QStringLiteral("加载中..."));
        return;
    }

    if (m_geneId.isEmpty()) {
        return;
    }

    if (!m_found || m_points.isEmpty()) {
        p.setPen(QColor(0x64, 0x74, 0x8B));
        p.setFont(QFont(QStringLiteral("Microsoft YaHei"), 10));
        p.drawText(r, Qt::AlignCenter, QStringLiteral("--"));
        return;
    }

    QFont tf(QStringLiteral("Consolas"), 10);
    tf.setBold(true);
    p.setFont(tf);
    p.setPen(QColor(0x0F, 0x17, 0x2A));
    p.drawText(QRectF(52.0, 4.0, r.width() - 68.0, 20.0), Qt::AlignVCenter | Qt::AlignLeft, m_geneId);

    // 根据实际样本标签长度精确计算底部空间，消除固定 92px 造成的多余空白
    const QFont lblFont(QStringLiteral("Microsoft YaHei"), 8);
    const QFontMetrics fmLbl(lblFont);
    int maxLblPx = 24;
    for (const ExpressionPoint &pt : m_points) {
        const QString disp = pt.label.size() <= 18 ? pt.label : (pt.label.left(17) + QStringLiteral("…"));
        maxLblPx = std::max(maxLblPx, fmLbl.horizontalAdvance(disp));
    }
    const double rad = 42.0 * 3.141592653589793 / 180.0;
    const double marginB = std::clamp(
        std::ceil(maxLblPx * std::sin(rad) + fmLbl.height() * std::cos(rad)) + 12.0,
        34.0,
        96.0
    );

    const double marginL = 52.0;
    const double marginR = 16.0;
    const double marginT = 30.0;

    const double plotW = std::max(80.0, r.width() - marginL - marginR);
    const double plotH = std::max(60.0, r.height() - marginT - marginB);

    double maxY = 0.0;
    for (const ExpressionPoint &pt : m_points) {
        maxY = std::max({maxY, pt.value + pt.std, pt.errorHigh, pt.value});
    }
    maxY = (maxY <= 0.0) ? 1.0 : (maxY * 1.12);

    const int numGrid = 5;
    p.setFont(QFont(QStringLiteral("Consolas"), 8));
    for (int i = 0; i <= numGrid; ++i) {
        const double frac = static_cast<double>(i) / numGrid;
        const double yv = maxY * (1.0 - frac);
        const double gy = marginT + frac * plotH;
        p.setPen(QPen(i < numGrid ? QColor(0xE2, 0xE8, 0xF0) : QColor(0x94, 0xA3, 0xB8), 1.0));
        p.drawLine(QPointF(marginL, gy), QPointF(marginL + plotW, gy));

        p.setPen(QColor(0x47, 0x55, 0x69));
        const QString lbl = QString::number(yv, 'f', maxY >= 5.0 ? 1 : 2);
        p.drawText(QRectF(4.0, gy - 9.0, marginL - 10.0, 18.0), Qt::AlignRight | Qt::AlignVCenter, lbl);
    }

    const int n = m_points.size();
    const double stepW = plotW / n;
    const double barW = std::clamp(stepW * 0.66, 2.0, 34.0);
    const double baseY = marginT + plotH;
    const int labelStep = (stepW < 14.0) ? std::max(1, static_cast<int>(std::ceil(14.0 / stepW))) : 1;

    m_barHitRects.clear();
    m_barHitRects.reserve(n);

    for (int idx = 0; idx < n; ++idx) {
        const ExpressionPoint &pt = m_points.at(idx);
        const double cx = marginL + (idx + 0.5) * stepW;
        const double bh = std::max(0.0, (pt.value / maxY) * plotH);
        const double bx = cx - barW / 2.0;
        const double by = baseY - bh;
        const QRectF bRect(bx, by, barW, bh);
        m_barHitRects.append(QRectF(cx - stepW / 2.0, marginT, stepW, plotH + marginB));

        QColor c = tissueColor(pt.label);
        if (idx == m_hoveredIdx) {
            c = c.lighter(118);
            p.fillRect(QRectF(cx - stepW / 2.0, marginT, stepW, plotH), QColor(37, 99, 235, 18));
        }

        p.setPen(QPen(c.darker(115), 1.0));
        p.setBrush(c);
        if (bh >= 1.5) {
            p.drawRoundedRect(bRect, 2.5, 2.5);
        } else {
            p.drawLine(QPointF(bx, baseY), QPointF(bx + barW, baseY));
        }

        if (pt.std > 0.0 && barW >= 4.0) {
            const double hiVal = std::min(maxY, pt.value + pt.std);
            const double loVal = std::max(0.0, pt.value - pt.std);
            const double yHi = baseY - (hiVal / maxY) * plotH;
            const double yLo = baseY - (loVal / maxY) * plotH;
            const double cap = std::min(5.0, barW * 0.35);
            p.setPen(QPen(QColor(0x1E, 0x29, 0x3B), 1.1));
            p.drawLine(QPointF(cx, yHi), QPointF(cx, yLo));
            p.drawLine(QPointF(cx - cap, yHi), QPointF(cx + cap, yHi));
            p.drawLine(QPointF(cx - cap, yLo), QPointF(cx + cap, yLo));
        }

        if ((idx % labelStep == 0) || (idx == m_hoveredIdx)) {
            p.save();
            p.translate(cx, baseY + 5.0);
            p.rotate(42.0);
            QFont lf(QStringLiteral("Microsoft YaHei"), 8);
            lf.setBold(idx == m_hoveredIdx);
            p.setFont(lf);
            p.setPen(idx == m_hoveredIdx ? QColor(0x0F, 0x17, 0x2A) : QColor(0x33, 0x41, 0x55));
            const QString dispLbl = pt.label.size() <= 18 ? pt.label : (pt.label.left(17) + QStringLiteral("…"));
            p.drawText(QRectF(0.0, -8.0, 130.0, 16.0), Qt::AlignLeft | Qt::AlignVCenter, dispLbl);
            p.restore();
        }
    }
}

void ExpressionBarChartWidget::mouseMoveEvent(QMouseEvent *event) {
    const QPointF pos = event->position();
    int hitIdx = -1;
    for (int i = 0; i < m_barHitRects.size(); ++i) {
        if (m_barHitRects[i].contains(pos)) {
            hitIdx = i;
            break;
        }
    }
    if (hitIdx != m_hoveredIdx) {
        m_hoveredIdx = hitIdx;
        update();
    }

    if (hitIdx >= 0 && hitIdx < m_points.size()) {
        const ExpressionPoint &pt = m_points.at(hitIdx);
        const QString tip = QStringLiteral("<b>%1</b><br>%2: <b>%3</b> ± %4")
                                .arg(m_geneId, pt.label, QString::number(pt.value, 'f', 4), QString::number(pt.std, 'f', 4));
        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    }
}

// ==================== ExpressionHeatmapWidget ====================

ExpressionHeatmapWidget::ExpressionHeatmapWidget(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
}

void ExpressionHeatmapWidget::setConfig(const HeatmapConfig &cfg) {
    m_cfg = cfg;
    rebuildComputedMatrix();
    update();
}

void ExpressionHeatmapWidget::setMatrix(
    const QList<GeneRecord> &genes,
    const QHash<QString, GeneExpressionResult> &exprMap,
    bool resetExcludedGenes
) {
    m_rawGenes = genes;
    m_exprMap = exprMap;
    if (resetExcludedGenes) {
        m_excludedGenes.clear();
        m_manualGeneOrder.clear();
    }
    rebuildComputedMatrix();
    update();
}

void ExpressionHeatmapWidget::setGeneRemark(const QString &geneId, const QString &remark) {
    const QString r = remark.trimmed();
    if (r.isEmpty()) {
        m_geneRemarks.remove(geneId);
    } else {
        m_geneRemarks.insert(geneId, r);
    }
    rebuildComputedMatrix();
    update();
}

QString ExpressionHeatmapWidget::geneRemark(const QString &geneId) const {
    return m_geneRemarks.value(geneId);
}

void ExpressionHeatmapWidget::clearAllRemarks() {
    if (m_geneRemarks.isEmpty()) return;
    m_geneRemarks.clear();
    rebuildComputedMatrix();
    update();
}

void ExpressionHeatmapWidget::setGeneExcluded(const QString &geneId, bool excluded) {
    if (excluded) {
        if (m_excludedGenes.contains(geneId)) return;
        m_excludedGenes.insert(geneId);
    } else {
        if (!m_excludedGenes.contains(geneId)) return;
        m_excludedGenes.remove(geneId);
    }
    rebuildComputedMatrix();
    update();
}

bool ExpressionHeatmapWidget::isGeneExcluded(const QString &geneId) const {
    return m_excludedGenes.contains(geneId);
}

void ExpressionHeatmapWidget::removeGenes(const QStringList &geneIds) {
    bool changed = false;
    for (const QString &gid : geneIds) {
        if (!m_excludedGenes.contains(gid)) {
            m_excludedGenes.insert(gid);
            changed = true;
        }
    }
    if (changed) {
        rebuildComputedMatrix();
        update();
    }
}

void ExpressionHeatmapWidget::restoreAllExcluded() {
    if (m_excludedGenes.isEmpty() && m_excludedSamples.isEmpty()) return;
    m_excludedGenes.clear();
    m_excludedSamples.clear();
    rebuildComputedMatrix();
    update();
}

void ExpressionHeatmapWidget::setSampleExcluded(const QString &sample, bool excluded) {
    if (excluded) {
        if (m_excludedSamples.contains(sample)) return;
        m_excludedSamples.insert(sample);
    } else {
        if (!m_excludedSamples.contains(sample)) return;
        m_excludedSamples.remove(sample);
    }
    rebuildComputedMatrix();
    update();
}

bool ExpressionHeatmapWidget::isSampleExcluded(const QString &sample) const {
    return m_excludedSamples.contains(sample);
}

void ExpressionHeatmapWidget::setAllSamplesExcluded(bool excluded) {
    if (excluded) {
        for (const QString &lbl : m_allLabels) m_excludedSamples.insert(lbl);
    } else {
        m_excludedSamples.clear();
    }
    rebuildComputedMatrix();
    update();
}

void ExpressionHeatmapWidget::invertSampleSelection() {
    for (const QString &lbl : m_allLabels) {
        if (m_excludedSamples.contains(lbl)) m_excludedSamples.remove(lbl);
        else m_excludedSamples.insert(lbl);
    }
    rebuildComputedMatrix();
    update();
}

void ExpressionHeatmapWidget::toggleGeneStarred(const QString &geneId) {
    if (m_starredGenes.contains(geneId)) m_starredGenes.remove(geneId);
    else m_starredGenes.insert(geneId);
    rebuildComputedMatrix();
    update();
}

bool ExpressionHeatmapWidget::isGeneStarred(const QString &geneId) const {
    return m_starredGenes.contains(geneId);
}

void ExpressionHeatmapWidget::moveGeneRow(const QString &geneId, int delta) {
    if (m_rows.size() < 2 || delta == 0) return;

    // 基于当前可见顺序生成完整手动序列，再交换目标基因位置
    QStringList newOrder;
    newOrder.reserve(m_rawGenes.size());
    int visIdx = -1;
    QStringList visIds;
    for (const RowData &rd : m_rows) {
        if (rd.gene.geneId == geneId) visIdx = visIds.size();
        visIds.append(rd.gene.geneId);
    }
    if (visIdx < 0) return;

    const int targetIdx = std::clamp(visIdx + delta, 0, static_cast<int>(visIds.size()) - 1);
    if (targetIdx == visIdx) return;
    visIds.swapItemsAt(visIdx, targetIdx);

    QSet<QString> seen;
    for (const QString &id : visIds) {
        newOrder.append(id);
        seen.insert(id);
    }
    for (const GeneRecord &g : m_rawGenes) {
        if (!seen.contains(g.geneId)) {
            newOrder.append(g.geneId);
            seen.insert(g.geneId);
        }
    }

    m_manualGeneOrder = newOrder;
    m_cfg.sortMode = HeatmapSortMode::ManualOrder;
    rebuildComputedMatrix();
    update();
}

void ExpressionHeatmapWidget::setSelectedGene(const QString &geneId) {
    if (m_selectedGeneId != geneId) {
        m_selectedGeneId = geneId;
        update();
    }
}

QString ExpressionHeatmapWidget::formatRowLabel(const GeneRecord &g) const {
    const QString remark = m_geneRemarks.value(g.geneId).trimmed();
    QString base;
    switch (m_cfg.labelFormat) {
        case HeatmapLabelFormat::IdAndRemark:
            base = remark.isEmpty() ? g.geneId : QStringLiteral("%1 (%2)").arg(g.geneId, remark);
            break;
        case HeatmapLabelFormat::RemarkOrId:
            base = remark.isEmpty() ? g.geneId : remark;
            break;
        case HeatmapLabelFormat::IdOnly:
            base = g.geneId;
            break;
    }
    if (m_starredGenes.contains(g.geneId)) {
        return QStringLiteral("★ ") + base;
    }
    return base;
}

void ExpressionHeatmapWidget::extractVisibleTable(
    QStringList &outSamples,
    QList<QPair<QString, QString>> &outGeneAndRemarks,
    QList<QVector<double>> &outVals,
    QList<QVector<bool>> &outHas
) const {
    outSamples = m_labels;
    outGeneAndRemarks.clear();
    outVals.clear();
    outHas.clear();
    for (const RowData &rd : m_rows) {
        outGeneAndRemarks.append({rd.gene.geneId, m_geneRemarks.value(rd.gene.geneId)});
        outVals.append(rd.dispVal);
        outHas.append(rd.hasVal);
    }
}

void ExpressionHeatmapWidget::rebuildComputedMatrix() {
    m_allLabels.clear();
    QSet<QString> seen;
    for (const GeneRecord &g : m_rawGenes) {
        if (!m_exprMap.contains(g.geneId)) continue;
        const GeneExpressionResult &res = m_exprMap.value(g.geneId);
        if (!res.found) continue;
        for (const ExpressionPoint &pt : res.points) {
            if (!seen.contains(pt.label)) {
                seen.insert(pt.label);
                m_allLabels.append(pt.label);
            }
        }
    }

    m_labels.clear();
    for (const QString &lbl : m_allLabels) {
        if (!m_excludedSamples.contains(lbl)) {
            m_labels.append(lbl);
        }
    }

    m_rows.clear();
    const int nCols = m_labels.size();
    bool hasAnyVal = false;
    double dMin = 0.0;
    double dMax = 1.0;

    for (const GeneRecord &g : m_rawGenes) {
        if (m_excludedGenes.contains(g.geneId)) continue;

        const bool found = m_exprMap.contains(g.geneId) && m_exprMap.value(g.geneId).found;
        const GeneExpressionResult res = m_exprMap.value(g.geneId);
        const double maxRaw = found ? res.maxValue() : 0.0;
        const double meanRaw = found ? res.meanValue() : 0.0;

        if (m_cfg.hideUnexpressed) {
            if (!found || maxRaw <= m_cfg.filterMaxThreshold) {
                continue;
            }
        }

        RowData rd;
        rd.gene = g;
        rd.maxRaw = maxRaw;
        rd.meanRaw = meanRaw;
        rd.hasVal.resize(nCols, false);
        rd.rawVal.resize(nCols, 0.0);
        rd.dispVal.resize(nCols, 0.0);

        if (found) {
            QHash<QString, double> vMap;
            for (const ExpressionPoint &pt : res.points) vMap.insert(pt.label, pt.value);
            for (int c = 0; c < nCols; ++c) {
                if (vMap.contains(m_labels[c])) {
                    rd.hasVal[c] = true;
                    rd.rawVal[c] = vMap.value(m_labels[c]);
                }
            }
        }

        if (m_cfg.transform == HeatmapTransform::Log2Plus1) {
            for (int c = 0; c < nCols; ++c) {
                if (rd.hasVal[c]) rd.dispVal[c] = std::log2(std::max(0.0, rd.rawVal[c]) + 1.0);
            }
        } else if (m_cfg.transform == HeatmapTransform::Log10Plus1) {
            for (int c = 0; c < nCols; ++c) {
                if (rd.hasVal[c]) rd.dispVal[c] = std::log10(std::max(0.0, rd.rawVal[c]) + 1.0);
            }
        } else if (m_cfg.transform == HeatmapTransform::RawValue) {
            for (int c = 0; c < nCols; ++c) {
                if (rd.hasVal[c]) rd.dispVal[c] = rd.rawVal[c];
            }
        } else if (m_cfg.transform == HeatmapTransform::RowZScore) {
            int cnt = 0;
            double sum = 0.0;
            for (int c = 0; c < nCols; ++c) {
                if (rd.hasVal[c]) { sum += rd.rawVal[c]; cnt++; }
            }
            if (cnt > 0) {
                const double mean = sum / cnt;
                double sq = 0.0;
                for (int c = 0; c < nCols; ++c) {
                    if (rd.hasVal[c]) sq += (rd.rawVal[c] - mean) * (rd.rawVal[c] - mean);
                }
                const double sd = std::sqrt(sq / cnt);
                for (int c = 0; c < nCols; ++c) {
                    if (rd.hasVal[c]) rd.dispVal[c] = (sd > 1e-12) ? ((rd.rawVal[c] - mean) / sd) : 0.0;
                }
            }
        } else if (m_cfg.transform == HeatmapTransform::RowMinMax) {
            double rMin = 1e300;
            double rMax = -1e300;
            for (int c = 0; c < nCols; ++c) {
                if (rd.hasVal[c]) {
                    rMin = std::min(rMin, rd.rawVal[c]);
                    rMax = std::max(rMax, rd.rawVal[c]);
                }
            }
            for (int c = 0; c < nCols; ++c) {
                if (rd.hasVal[c]) {
                    rd.dispVal[c] = (rMax > rMin) ? ((rd.rawVal[c] - rMin) / (rMax - rMin)) : 0.0;
                }
            }
        }

        for (int c = 0; c < nCols; ++c) {
            if (!rd.hasVal[c]) continue;
            if (!hasAnyVal) {
                dMin = rd.dispVal[c];
                dMax = rd.dispVal[c];
                hasAnyVal = true;
            } else {
                dMin = std::min(dMin, rd.dispVal[c]);
                dMax = std::max(dMax, rd.dispVal[c]);
            }
        }
        m_rows.append(rd);
    }

    // 排序与层次聚类
    if (m_cfg.sortMode == HeatmapSortMode::ByMaxDesc) {
        std::stable_sort(m_rows.begin(), m_rows.end(), [](const RowData &a, const RowData &b) {
            return a.maxRaw > b.maxRaw;
        });
    } else if (m_cfg.sortMode == HeatmapSortMode::ByMeanDesc) {
        std::stable_sort(m_rows.begin(), m_rows.end(), [](const RowData &a, const RowData &b) {
            return a.meanRaw > b.meanRaw;
        });
    } else if (m_cfg.sortMode == HeatmapSortMode::ManualOrder && !m_manualGeneOrder.isEmpty()) {
        QHash<QString, int> rankMap;
        for (int i = 0; i < m_manualGeneOrder.size(); ++i) rankMap.insert(m_manualGeneOrder[i], i);
        std::stable_sort(m_rows.begin(), m_rows.end(), [&rankMap](const RowData &a, const RowData &b) {
            const int ra = rankMap.value(a.gene.geneId, 1000000);
            const int rb = rankMap.value(b.gene.geneId, 1000000);
            return ra < rb;
        });
    } else if (m_cfg.sortMode == HeatmapSortMode::HierarchicalCluster && m_rows.size() > 2 && nCols > 0) {
        if (m_rows.size() <= 350) {
            QList<QVector<double>> vecs;
            QList<QVector<bool>> masks;
            vecs.reserve(m_rows.size());
            masks.reserve(m_rows.size());
            for (const RowData &rd : m_rows) {
                vecs.append(rd.dispVal);
                masks.append(rd.hasVal);
            }
            const QList<int> ord = hierarchicalClusterOrder(vecs, masks);
            QList<RowData> reordered;
            reordered.reserve(m_rows.size());
            for (int idx : ord) {
                if (idx >= 0 && idx < m_rows.size()) reordered.append(m_rows.at(idx));
            }
            if (reordered.size() == m_rows.size()) {
                m_rows = std::move(reordered);
            }
        } else {
            // 超大基因集按均值降序分组，防止卡顿
            std::stable_sort(m_rows.begin(), m_rows.end(), [](const RowData &a, const RowData &b) {
                return a.meanRaw > b.meanRaw;
            });
        }
    }

    if (!hasAnyVal) {
        dMin = 0.0;
        dMax = 1.0;
    } else if (std::abs(dMax - dMin) < 1e-12) {
        dMax = dMin + 1.0;
    }

    const bool changed = (std::abs(dMin - m_autoMin) > 1e-9 || std::abs(dMax - m_autoMax) > 1e-9);
    m_autoMin = dMin;
    m_autoMax = dMax;

    // 精确计算四周留白，杜绝标题、色标、斜向列名与长备注标签裁剪重叠
    QFont gf(QStringLiteral("Consolas"), m_cfg.fontSize);
    gf.setBold(true);
    QFontMetrics fmG(gf);
    int maxRowLabelW = 120;
    for (const RowData &rd : m_rows) {
        maxRowLabelW = std::max(maxRowLabelW, fmG.horizontalAdvance(formatRowLabel(rd.gene)));
    }
    const int labelAreaW = maxRowLabelW + 24;

    QFont lf(QStringLiteral("Microsoft YaHei"), m_cfg.fontSize);
    QFontMetrics fmL(lf);
    int maxLblW = 50;
    for (const QString &lbl : m_labels) {
        maxLblW = std::max(maxLblW, fmL.horizontalAdvance(lbl));
    }
    const double rad = m_cfg.labelAngle * 3.141592653589793 / 180.0;
    const int rotH = (m_cfg.labelAngle == 0)
                         ? (fmL.height() + 14)
                         : (static_cast<int>(std::ceil(maxLblW * std::sin(rad) + fmL.height() * std::cos(rad))) + 14);
    const int rotRightOverhang = (m_cfg.labelAngle == 0)
                                     ? (maxLblW / 2 + 12)
                                     : (static_cast<int>(std::ceil(maxLblW * std::cos(rad))) + 22);

    m_titleH = m_cfg.title.trimmed().isEmpty() ? 0 : (m_cfg.fontSize + 22);
    m_legendBandH = m_cfg.showLegend ? 38 : 0;
    m_topMargin = 10 + m_titleH + m_legendBandH + rotH;

    int rightExtra = rotRightOverhang;
    if (m_cfg.labelSide == HeatmapLabelSide::Left) {
        m_leftMargin = labelAreaW;
        rightExtra = std::max(36, rotRightOverhang);
    } else {
        m_leftMargin = 24;
        rightExtra = std::max(labelAreaW + 20, rotRightOverhang);
    }

    const int totalW = std::max<int>(380, m_leftMargin + nCols * m_cfg.cellWidth + rightExtra);
    const int totalH = std::max<int>(240, m_topMargin + m_rows.size() * m_cfg.cellHeight + 28);
    m_desiredSize = QSize(totalW, totalH);

    if (changed) {
        emit autoRangeChanged(m_autoMin, m_autoMax);
    }
    emit desiredSizeChanged();
}

QColor ExpressionHeatmapWidget::mapColor(double norm) const {
    norm = std::clamp(norm, 0.0, 1.0);
    if (m_cfg.reversePalette) norm = 1.0 - norm;
    if (norm < 0.5) {
        return lerpColor(m_cfg.colorLow, m_cfg.colorMid, norm * 2.0);
    }
    return lerpColor(m_cfg.colorMid, m_cfg.colorHigh, (norm - 0.5) * 2.0);
}

QImage ExpressionHeatmapWidget::renderToImage(double scale) {
    const QSize targetSz = desiredCanvasSize();
    const int w = targetSz.width();
    const int h = targetSz.height();
    QImage img(static_cast<int>(w * scale), static_cast<int>(h * scale), QImage::Format_ARGB32);
    img.setDevicePixelRatio(scale);
    img.fill(Qt::white);
    QPainter painter(&img);
    drawHeatmap(painter, QSize(w, h));
    return img;
}

void ExpressionHeatmapWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    drawHeatmap(p, size());
}

void ExpressionHeatmapWidget::drawHeatmap(QPainter &p, const QSize &canvasSize) {
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.fillRect(QRect(QPoint(0, 0), canvasSize), QColor(0xFF, 0xFF, 0xFF));

    if (m_rows.isEmpty() || m_labels.isEmpty()) {
        p.setPen(QColor(0x94, 0xA3, 0xB8));
        p.setFont(QFont(QStringLiteral("Microsoft YaHei"), 10));
        p.drawText(QRect(QPoint(0, 0), canvasSize), Qt::AlignCenter, QStringLiteral("暂无数据"));
        return;
    }

    const double vMin = m_cfg.customRange ? m_cfg.rangeMin : m_autoMin;
    const double vMax = (m_cfg.customRange && m_cfg.rangeMax > m_cfg.rangeMin)
                            ? m_cfg.rangeMax
                            : (m_cfg.customRange ? (m_cfg.rangeMin + 1.0) : m_autoMax);
    const double span = std::max(1e-12, vMax - vMin);

    const double cw = m_cfg.cellWidth;
    const double ch = m_cfg.cellHeight;
    const double gridRightX = m_leftMargin + m_labels.size() * cw;

    double curY = 8.0;

    // 1. 自定义标题区（独立一行，不与色标/列名冲突）
    if (m_titleH > 0) {
        QFont tf(QStringLiteral("Microsoft YaHei"), m_cfg.fontSize + 2);
        tf.setBold(true);
        p.setFont(tf);
        p.setPen(QColor(0x0F, 0x17, 0x2A));
        p.drawText(
            QRectF(m_leftMargin, curY, std::max(260.0, gridRightX - m_leftMargin), m_titleH - 4.0),
            Qt::AlignLeft | Qt::AlignVCenter,
            m_cfg.title.trimmed()
        );
        curY += m_titleH;
    }

    // 2. 色标区（独立一行）
    if (m_cfg.showLegend) {
        const double legX = m_leftMargin;
        const double legW = 140.0;
        QLinearGradient grad(legX, curY + 6.0, legX + legW, curY + 6.0);
        grad.setColorAt(0.0, m_cfg.reversePalette ? m_cfg.colorHigh : m_cfg.colorLow);
        grad.setColorAt(0.5, m_cfg.colorMid);
        grad.setColorAt(1.0, m_cfg.reversePalette ? m_cfg.colorLow : m_cfg.colorHigh);
        p.fillRect(QRectF(legX, curY + 2.0, legW, 12.0), grad);
        p.setPen(QColor(0xCB, 0xD5, 0xE1));
        p.drawRect(QRectF(legX, curY + 2.0, legW, 12.0));

        p.setFont(QFont(QStringLiteral("Consolas"), std::max(7, m_cfg.fontSize - 1)));
        p.setPen(QColor(0x33, 0x41, 0x55));
        p.drawText(QRectF(legX, curY + 15.0, legW / 2.0, 15.0), Qt::AlignLeft | Qt::AlignVCenter, QString::number(vMin, 'f', 2));
        p.drawText(QRectF(legX + legW / 2.0, curY + 15.0, legW / 2.0, 15.0), Qt::AlignRight | Qt::AlignVCenter, QString::number(vMax, 'f', 2));
    }

    // 3. 顶部列标签
    p.setFont(QFont(QStringLiteral("Microsoft YaHei"), m_cfg.fontSize));
    p.setPen(QColor(0x1E, 0x29, 0x3B));
    for (int cIdx = 0; cIdx < m_labels.size(); ++cIdx) {
        const double cx = m_leftMargin + (cIdx + 0.5) * cw;
        p.save();
        p.translate(cx, m_topMargin - 5.0);
        if (m_cfg.labelAngle == 0) {
            p.drawText(QRectF(-cw / 2.0, -20.0, cw, 20.0), Qt::AlignCenter, m_labels.at(cIdx));
        } else {
            p.rotate(-static_cast<double>(m_cfg.labelAngle));
            p.drawText(QRectF(0.0, -10.0, 320.0, 20.0), Qt::AlignLeft | Qt::AlignVCenter, m_labels.at(cIdx));
        }
        p.restore();
    }

    m_rowRects.clear();
    m_rowRects.reserve(m_rows.size());

    QFont valFont(QStringLiteral("Consolas"), std::max(6, m_cfg.fontSize - 1));

    for (int rIdx = 0; rIdx < m_rows.size(); ++rIdx) {
        const RowData &rd = m_rows.at(rIdx);
        const double ry = m_topMargin + rIdx * ch;
        const QRectF rowBox(4.0, ry, canvasSize.width() - 8.0, ch);
        m_rowRects.append({rowBox, rd.gene});

        const bool isStar = m_starredGenes.contains(rd.gene.geneId);
        const bool isSel = (rd.gene.geneId == m_selectedGeneId);
        if (isSel) {
            p.fillRect(QRectF(4.0, ry, canvasSize.width() - 8.0, ch), QColor(0xEF, 0xF6, 0xFF));
        }

        QFont geneFont(QStringLiteral("Microsoft YaHei"), m_cfg.fontSize);
        geneFont.setBold(isStar || isSel);
        p.setFont(geneFont);
        p.setPen(isStar ? QColor(0xDC, 0x26, 0x26) : (isSel ? QColor(0x1D, 0x4E, 0xD8) : QColor(0x0F, 0x17, 0x2A)));

        const QString rowLabel = formatRowLabel(rd.gene);
        if (m_cfg.labelSide == HeatmapLabelSide::Left) {
            p.drawText(QRectF(8.0, ry, m_leftMargin - 16.0, ch), Qt::AlignRight | Qt::AlignVCenter, rowLabel);
        } else {
            p.drawText(QRectF(gridRightX + 10.0, ry, canvasSize.width() - gridRightX - 16.0, ch), Qt::AlignLeft | Qt::AlignVCenter, rowLabel);
        }

        for (int cIdx = 0; cIdx < m_labels.size(); ++cIdx) {
            const double cx = m_leftMargin + cIdx * cw;
            const QRectF cRect(cx, ry, cw, ch);

            QColor bg = m_cfg.colorMissing;
            if (rd.hasVal[cIdx]) {
                const double norm = (rd.dispVal[cIdx] - vMin) / span;
                bg = mapColor(norm);
            }
            p.fillRect(cRect, bg);

            if (m_cfg.showGrid) {
                p.setPen(QPen(m_cfg.gridColor, 0.8));
                p.drawRect(cRect);
            }

            if (m_cfg.showValues && rd.hasVal[cIdx]) {
                p.setFont(valFont);
                const int lum = (bg.red() * 299 + bg.green() * 587 + bg.blue() * 114) / 1000;
                p.setPen(lum < 135 ? QColor(0xFF, 0xFF, 0xFF) : QColor(0x0F, 0x17, 0x2A));
                p.drawText(cRect, Qt::AlignCenter, QString::number(rd.dispVal[cIdx], 'f', m_cfg.valueDecimals));
            }
        }
    }
}

void ExpressionHeatmapWidget::mouseMoveEvent(QMouseEvent *event) {
    const QPointF pos = event->position();
    for (int rIdx = 0; rIdx < m_rowRects.size(); ++rIdx) {
        if (m_rowRects[rIdx].first.contains(pos)) {
            setCursor(Qt::PointingHandCursor);
            const RowData &rd = m_rows.at(rIdx);
            const QString remark = m_geneRemarks.value(rd.gene.geneId);
            const int cIdx = static_cast<int>(std::floor((pos.x() - m_leftMargin) / m_cfg.cellWidth));
            QString tip = QStringLiteral("<b>%1</b>").arg(rd.gene.geneId);
            if (!remark.isEmpty()) {
                tip += QStringLiteral(" (%1)").arg(remark);
            }
            if (cIdx >= 0 && cIdx < m_labels.size() && rd.hasVal[cIdx]) {
                tip += QStringLiteral("<br>%1: %2 (raw: %3)")
                           .arg(m_labels[cIdx],
                                QString::number(rd.dispVal[cIdx], 'f', 3),
                                QString::number(rd.rawVal[cIdx], 'f', 4));
            }
            QToolTip::showText(event->globalPosition().toPoint(), tip, this);
            return;
        }
    }
    setCursor(Qt::ArrowCursor);
}

void ExpressionHeatmapWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        const QPointF pos = event->position();
        for (const auto &pair : m_rowRects) {
            if (pair.first.contains(pos)) {
                setSelectedGene(pair.second.geneId);
                emit geneClicked(pair.second.geneId);
                break;
            }
        }
    }
}

void ExpressionHeatmapWidget::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    const QPointF pos = event->position();
    for (const auto &pair : m_rowRects) {
        if (pair.first.contains(pos)) {
            const QString gid = pair.second.geneId;
            bool ok = false;
            const QString text = QInputDialog::getText(
                window(),
                QStringLiteral("基因备注"),
                gid + QStringLiteral(" 备注:"),
                QLineEdit::Normal,
                m_geneRemarks.value(gid),
                &ok
            );
            if (ok) {
                setGeneRemark(gid, text);
                emit editStateChanged();
            }
            break;
        }
    }
}

void ExpressionHeatmapWidget::contextMenuEvent(QContextMenuEvent *event) {
    const QPointF pos = event->pos();
    QString hitGeneId;
    for (const auto &pair : m_rowRects) {
        if (pair.first.contains(pos)) {
            hitGeneId = pair.second.geneId;
            break;
        }
    }

    int hitColIdx = -1;
    const int cIdx = static_cast<int>(std::floor((pos.x() - m_leftMargin) / m_cfg.cellWidth));
    if (cIdx >= 0 && cIdx < m_labels.size()) {
        hitColIdx = cIdx;
    }

    QMenu menu(this);
    if (!hitGeneId.isEmpty()) {
        setSelectedGene(hitGeneId);
        emit geneClicked(hitGeneId);

        QAction *actRemark = menu.addAction(QStringLiteral("编辑备注..."));
        QAction *actStar = menu.addAction(QStringLiteral("★ 重点标记"));
        actStar->setCheckable(true);
        actStar->setChecked(isGeneStarred(hitGeneId));
        QAction *actUp = menu.addAction(QStringLiteral("↑ 上移一行"));
        QAction *actDown = menu.addAction(QStringLiteral("↓ 下移一行"));
        QAction *actDel = menu.addAction(QStringLiteral("删除该行基因"));

        connect(actRemark, &QAction::triggered, this, [this, hitGeneId]() {
            bool ok = false;
            const QString text = QInputDialog::getText(
                window(),
                QStringLiteral("基因备注"),
                hitGeneId + QStringLiteral(" 备注:"),
                QLineEdit::Normal,
                m_geneRemarks.value(hitGeneId),
                &ok
            );
            if (ok) {
                setGeneRemark(hitGeneId, text);
                emit editStateChanged();
            }
        });
        connect(actStar, &QAction::triggered, this, [this, hitGeneId]() {
            toggleGeneStarred(hitGeneId);
            emit editStateChanged();
        });
        connect(actUp, &QAction::triggered, this, [this, hitGeneId]() {
            moveGeneRow(hitGeneId, -1);
            emit editStateChanged();
        });
        connect(actDown, &QAction::triggered, this, [this, hitGeneId]() {
            moveGeneRow(hitGeneId, 1);
            emit editStateChanged();
        });
        connect(actDel, &QAction::triggered, this, [this, hitGeneId]() {
            removeGenes({hitGeneId});
            emit editStateChanged();
        });
    }

    if (hitColIdx >= 0) {
        if (!menu.isEmpty()) menu.addSeparator();
        const QString colName = m_labels.at(hitColIdx);
        QAction *actHideCol = menu.addAction(QStringLiteral("隐藏列 \"%1\"").arg(colName));
        connect(actHideCol, &QAction::triggered, this, [this, colName]() {
            setSampleExcluded(colName, true);
            emit editStateChanged();
        });
    }

    if (!menu.isEmpty()) menu.addSeparator();
    QAction *actRestore = menu.addAction(QStringLiteral("恢复全部已删基因与列"));
    actRestore->setEnabled(hasExclusions());
    connect(actRestore, &QAction::triggered, this, [this]() {
        restoreAllExcluded();
        emit editStateChanged();
    });

    QAction *actImg = menu.addAction(QStringLiteral("导出图片 (.png)..."));
    connect(actImg, &QAction::triggered, this, [this]() {
        emit exportImageRequested();
    });

    menu.exec(event->globalPos());
}
