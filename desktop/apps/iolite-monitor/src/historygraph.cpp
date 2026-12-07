#include "historygraph.h"

#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <cmath>

HistoryGraph::HistoryGraph(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    connect(this, &HistoryGraph::changed, this, &QQuickItem::update);
    connect(this, &QQuickItem::widthChanged, this, &QQuickItem::update);
    connect(this, &QQuickItem::heightChanged, this, &QQuickItem::update);
}

void HistoryGraph::setValues(const QList<qreal> &v)
{
    if (v != m_values) { m_values = v; emit changed(); }
}

void HistoryGraph::setValues2(const QList<qreal> &v)
{
    if (v != m_values2) { m_values2 = v; emit changed(); }
}

namespace {

struct Mesh {
    QVector<QSGGeometry::ColoredPoint2D> v;
    QVector<quint16> i;

    // the vertex color material wants premultiplied colors
    int add(float x, float y, const QColor &c, float alpha = 1)
    {
        const float a = c.alphaF() * alpha;
        v.append({ x, y, uchar(c.red() * a), uchar(c.green() * a), uchar(c.blue() * a), uchar(255 * a) });
        return v.size() - 1;
    }
    void quad(int a, int b, int c, int d)      // a-b top edge, c-d bottom edge
    {
        i << quint16(a) << quint16(b) << quint16(c) << quint16(b) << quint16(d) << quint16(c);
    }
};

// Area under the series: alpha fades linearly from 0.35 at the top of the
// item to 0.02 at the bottom, like the gradient fill it replaces.
void addFill(Mesh &m, const QVector<QPointF> &p, float h, const QColor &c)
{
    auto fade = [h](float y) { return 0.35f + (0.02f - 0.35f) * (y / h); };
    int prevTop = -1, prevBot = -1;
    for (const QPointF &pt : p) {
        const int top = m.add(pt.x(), pt.y(), c, fade(pt.y()));
        const int bot = m.add(pt.x(), h, c, 0.02f);
        if (prevTop >= 0)
            m.quad(prevTop, top, prevBot, bot);
        prevTop = top, prevBot = bot;
    }
}

// Polyline of width w with a feather of f on both sides (alpha 0 at the
// outer edge): four rails per point, mitred joins with a limit.
void addLine(Mesh &m, const QVector<QPointF> &p, float w, float f, const QColor &c)
{
    const int n = p.size();
    int prev[4] = { -1, -1, -1, -1 };
    for (int k = 0; k < n; k++) {
        auto dir = [&](int a, int b) {
            QPointF d = p[b] - p[a];
            const qreal len = std::hypot(d.x(), d.y());
            return len > 0 ? d / len : QPointF(1, 0);
        };
        const QPointF d0 = dir(qMax(k - 1, 0), qMax(k, 1)), d1 = dir(qMin(k, n - 2), qMin(k + 1, n - 1));
        QPointF nrm(-(d0.y() + d1.y()), d0.x() + d1.x());
        qreal len = std::hypot(nrm.x(), nrm.y());
        nrm = len > 0 ? nrm / len : QPointF(-d0.y(), d0.x());
        const qreal dot = nrm.x() * -d1.y() + nrm.y() * d1.x();         // cos of half the turn
        const qreal miter = 1 / qMax(dot, 0.5);                           // limit: 2x
        const QPointF in = nrm * (w / 2 * miter), out = nrm * ((w / 2 + f) * miter);
        const QPointF q = p[k];
        int r[4] = {
            m.add(q.x() - out.x(), q.y() - out.y(), c, 0),
            m.add(q.x() - in.x(), q.y() - in.y(), c),
            m.add(q.x() + in.x(), q.y() + in.y(), c),
            m.add(q.x() + out.x(), q.y() + out.y(), c, 0),
        };
        if (prev[0] >= 0)
            for (int s = 0; s < 3; s++)
                m.quad(prev[s], r[s], prev[s + 1], r[s + 1]);
        std::copy(r, r + 4, prev);
    }
}

} // namespace

QSGNode *HistoryGraph::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGGeometryNode *>(old);
    if (!node) {
        node = new QSGGeometryNode;
        auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0, 0, QSGGeometry::UnsignedShortType);
        g->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(g);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGVertexColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
    }
    const float w = width(), h = height();
    const float px = 1.0f / float(window() ? window()->effectiveDevicePixelRatio() : 1.0);
    Mesh m;

    for (int k = 1; k <= m_gridLines; k++) {
        const float y = std::round(h * k / (m_gridLines + 1) / px) * px;
        m.quad(m.add(0, y, m_grid), m.add(w, y, m_grid), m.add(0, y + px, m_grid), m.add(w, y + px, m_grid));
    }

    qreal top = m_max;
    if (top <= 0) {
        top = 0;
        for (qreal v : m_values) top = qMax(top, v);
        for (qreal v : m_values2) top = qMax(top, v);
        top = top > 0 ? top * 1.15 : 1;
    }
    auto points = [&](const QList<qreal> &vals) {
        QVector<QPointF> p;
        if (vals.size() < 2 || w <= 0 || m_length < 2)
            return p;
        const qreal step = w / (m_length - 1);
        const qreal x0 = w - (vals.size() - 1) * step;
        const qreal lw = m_lineWidth / 2;
        for (int i = 0; i < vals.size(); i++)
            p.append({ x0 + i * step, lw + (1 - qBound<qreal>(0, vals[i] / top, 1)) * (h - 2 * lw) });
        return p;
    };
    for (const auto &[vals, color] : { std::pair{ m_values2, m_color2 }, std::pair{ m_values, m_color } }) {
        const QVector<QPointF> p = points(vals);
        if (p.isEmpty())
            continue;
        addFill(m, p, h, color);
        addLine(m, p, m_lineWidth, px, color);
    }

    QSGGeometry *g = node->geometry();
    g->allocate(m.v.size(), m.i.size());
    std::copy(m.v.cbegin(), m.v.cend(), g->vertexDataAsColoredPoint2D());
    std::copy(m.i.cbegin(), m.i.cend(), g->indexDataAsUShort());
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}
