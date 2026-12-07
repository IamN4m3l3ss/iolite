// History graph for the scene graph: grid, a filled area with a vertical
// fade and an antialiased line per series, newest sample at the right. The
// values go straight from C++ to triangles, nothing runs in JavaScript.
#pragma once

#include <QColor>
#include <QList>
#include <QQuickItem>

class HistoryGraph : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QList<qreal> values READ values WRITE setValues NOTIFY changed)
    Q_PROPERTY(QList<qreal> values2 READ values2 WRITE setValues2 NOTIFY changed)
    Q_PROPERTY(int length MEMBER m_length NOTIFY changed)          // samples across the width
    Q_PROPERTY(qreal maxValue MEMBER m_max NOTIFY changed)         // 0: largest sample + 15%
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(QColor color2 MEMBER m_color2 NOTIFY changed)
    Q_PROPERTY(QColor gridColor MEMBER m_grid NOTIFY changed)
    Q_PROPERTY(qreal lineWidth MEMBER m_lineWidth NOTIFY changed)
    Q_PROPERTY(int gridLines MEMBER m_gridLines NOTIFY changed)    // horizontal lines inside

public:
    explicit HistoryGraph(QQuickItem *parent = nullptr);
    QList<qreal> values() const { return m_values; }
    void setValues(const QList<qreal> &v);
    QList<qreal> values2() const { return m_values2; }
    void setValues2(const QList<qreal> &v);

signals:
    void changed();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

private:
    QList<qreal> m_values, m_values2;
    int m_length = 60, m_gridLines = 3;
    qreal m_max = 1, m_lineWidth = 2;
    QColor m_color = QColor("#8ab4f8"), m_color2 = QColor("#c58af9"), m_grid = QColor(255, 255, 255, 24);
};
