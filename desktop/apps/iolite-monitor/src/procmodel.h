// Processes from /proc. ProcessModel keeps one row per pid in a stable order
// (rows are updated in place, added and removed), ProcessFilter sorts and
// filters it for the list, so the view keeps its scroll position.
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QThread>
#include <QTimer>
#include <functional>
#include <QVariantMap>
#include <QVector>

struct Proc {
    int pid = 0;
    QString name, user, command, state;
    bool kernel = false, mine = false, seen = false;
    unsigned long long ticks = 0;
    double cpu = 0, mem = 0, start = 0, gpuMem = 0;   // start: seconds after boot
    double gpu = 0;                 // 0..1 of the GPU (needs panfrost profiling)
    unsigned long long fragNs = 0, vtNs = 0;  // GPU job time so far, per engine
    int threads = 0;
    QStringList drmFdinfo;          // /proc/<pid>/fdinfo/<fd> of its DRM fds
};

// Reads /proc on the model's worker thread: a full scan takes 15-40 ms on
// d2s, too long for the UI thread (it drops frames while scrolling).
class ProcScanner : public QObject
{
    Q_OBJECT
public:
    ProcScanner();
    QVector<Proc> scan();           // every process, rates since the last scan
    void setRunning(bool on, QObject *sink, std::function<void(QVector<Proc>)> deliver);

private:
    bool readProc(int pid, Proc &p);
    QString userName(uint uid);

    QHash<int, Proc> m_prev;
    QHash<uint, QString> m_users;
    int m_round = 0;                    // scans so far: rescan DRM fds every 4th
    QTimer *m_timer = nullptr;
    unsigned long long m_lastTotal = 0;  // all CPUs' jiffies at the last scan
    unsigned long long m_dTotal = 0;
    qint64 m_lastNs = 0, m_dNs = 0;      // wall clock between scans
    long m_pageSize = 4096;
    long m_hz = 100;
    uint m_uid = 0;
};

class ProcessModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    enum Role {
        PidRole = Qt::UserRole + 1, NameRole, UserRole_, CommandRole, StateRole,
        KernelRole, MineRole, CpuRole, MemRole, ThreadsRole, StartRole, GpuMemRole, GpuRole,
    };

    explicit ProcessModel(QObject *parent = nullptr);
    ~ProcessModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool active() const { return m_active; }
    void setActive(bool on);

    // "" on success, else a sentence for the user
    Q_INVOKABLE QString stop(int pid, bool force);
    // scan now and wait for it (the timer's scans don't block)
    Q_INVOKABLE void refresh();
    // one process as {pid, name, ...} (same keys as the roles), {} if gone
    Q_INVOKABLE QVariantMap get(int pid) const;

signals:
    void activeChanged();
    void refreshed();

private:
    void apply(const QVector<Proc> &snap);

    QVector<Proc> m_rows;
    QHash<int, int> m_index;            // pid -> row
    bool m_active = false;
    QThread m_thread;
    ProcScanner *m_scanner;
};

class ProcessFilter : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(QString sortKey READ sortKey WRITE setSortKey NOTIFY changed)   // cpu | mem | name | pid | gpu | start
    Q_PROPERTY(bool descending READ descending WRITE setDescending NOTIFY changed)
    Q_PROPERTY(QString scope READ scope WRITE setScope NOTIFY changed)         // mine | others | kernel | all
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY changed)      // name, command or pid
    Q_PROPERTY(bool activeOnly READ activeOnly WRITE setActiveOnly NOTIFY changed)
    Q_PROPERTY(bool gpuOnly READ gpuOnly WRITE setGpuOnly NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit ProcessFilter(QObject *parent = nullptr);

    QString sortKey() const { return m_sortKey; }
    void setSortKey(const QString &k);
    QString scope() const { return m_scope; }
    void setScope(const QString &s);
    bool descending() const { return m_descending; }
    void setDescending(bool d);
    QString search() const { return m_search; }
    void setSearch(const QString &s);
    bool activeOnly() const { return m_activeOnly; }
    void setActiveOnly(bool on);
    bool gpuOnly() const { return m_gpuOnly; }
    void setGpuOnly(bool on);
    int count() const { return rowCount(); }

signals:
    void changed();
    void countChanged();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
    bool lessThan(const QModelIndex &a, const QModelIndex &b) const override;

private:
    void update();
    QString m_sortKey = "cpu", m_scope = "mine", m_search;
    bool m_descending = true, m_activeOnly = false, m_gpuOnly = false;
};
