#include "procmodel.h"

#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QFileInfo>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <pwd.h>
#include <sys/types.h>
#include <unistd.h>

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

static unsigned long long cpuTotalJiffies()
{
    const QByteArray stat = readAll("/proc/stat");
    const QList<QByteArray> f = stat.left(stat.indexOf('\n')).simplified().split(' ');
    unsigned long long t = 0;
    for (int i = 1; i < f.size() && i <= 8; i++)    // user..steal (guest is inside user)
        t += f[i].toULongLong();
    return t;
}

ProcScanner::ProcScanner()
{
    m_pageSize = sysconf(_SC_PAGESIZE);
    m_hz = sysconf(_SC_CLK_TCK);
    m_uid = getuid();
}

// In the worker thread. Each timed scan goes to deliver() on sink's thread.
void ProcScanner::setRunning(bool on, QObject *sink, std::function<void(QVector<Proc>)> deliver)
{
    if (!m_timer) {
        m_timer = new QTimer(this);
        m_timer->setInterval(1500);
    }
    m_timer->disconnect();
    if (!on) {
        m_timer->stop();
        return;
    }
    connect(m_timer, &QTimer::timeout, this, [this, sink, deliver] {
        QVector<Proc> snap = scan();
        QMetaObject::invokeMethod(sink, [deliver, snap] { deliver(snap); }, Qt::QueuedConnection);
    });
    m_timer->start();
}

ProcessModel::ProcessModel(QObject *parent)
    : QAbstractListModel(parent), m_scanner(new ProcScanner)
{
    m_scanner->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_scanner, &QObject::deleteLater);
    m_thread.setObjectName("procscan");
    m_thread.start(QThread::LowPriority);
}

ProcessModel::~ProcessModel()
{
    m_thread.quit();
    m_thread.wait();
}

void ProcessModel::setActive(bool on)
{
    if (on == m_active)
        return;
    m_active = on;
    if (on)
        refresh();
    QMetaObject::invokeMethod(m_scanner, [this, on, s = m_scanner] {
        s->setRunning(on, this, [this](QVector<Proc> snap) { if (m_active) apply(snap); });
    });
    emit activeChanged();
}

int ProcessModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QHash<int, QByteArray> ProcessModel::roleNames() const
{
    return {
        { PidRole, "pid" }, { NameRole, "name" }, { UserRole_, "user" },
        { CommandRole, "command" }, { StateRole, "state" }, { KernelRole, "kernel" },
        { MineRole, "mine" }, { CpuRole, "cpu" }, { MemRole, "mem" },
        { ThreadsRole, "threads" }, { StartRole, "start" }, { GpuMemRole, "gpuMem" },
        { GpuRole, "gpu" },
    };
}

QVariant ProcessModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Proc &p = m_rows[index.row()];
    switch (role) {
    case PidRole: return p.pid;
    case NameRole: return p.name;
    case UserRole_: return p.user;
    case CommandRole: return p.command;
    case StateRole: return p.state;
    case KernelRole: return p.kernel;
    case MineRole: return p.mine;
    case CpuRole: return p.cpu;
    case MemRole: return p.mem;
    case ThreadsRole: return p.threads;
    case StartRole: return p.start;
    case GpuMemRole: return p.gpuMem;
    case GpuRole: return p.gpu;
    }
    return {};
}

QString ProcScanner::userName(uint uid)
{
    auto it = m_users.constFind(uid);
    if (it != m_users.constEnd())
        return *it;
    const struct passwd *pw = getpwuid(uid);
    const QString n = pw ? QString::fromLocal8Bit(pw->pw_name) : QString::number(uid);
    m_users.insert(uid, n);
    return n;
}

static QString stateName(QChar s)
{
    switch (s.toLatin1()) {
    case 'R': return "running";
    case 'S': return "sleeping";
    case 'D': return "waiting for I/O";
    case 'Z': return "zombie";
    case 'T': return "stopped";
    case 't': return "traced";
    case 'I': return "idle";
    case 'X': return "dead";
    }
    return QString(s);
}

// Fills p from /proc/<pid>; false if the process is gone.
bool ProcScanner::readProc(int pid, Proc &p)
{
    const QString dir = "/proc/" + QString::number(pid);
    const QByteArray stat = readAll(dir + "/stat");
    // "pid (comm) state ..." and comm may contain spaces or ')'
    const int open = stat.indexOf('('), close = stat.lastIndexOf(')');
    if (open < 0 || close < open)
        return false;
    const QString comm = QString::fromUtf8(stat.mid(open + 1, close - open - 1));
    const QList<QByteArray> f = stat.mid(close + 2).split(' ');   // f[0] = state (field 3)
    if (f.size() < 22)
        return false;
    const unsigned long flags = f[6].toULong();                 // field 9
    const unsigned long long ticks = f[11].toULongLong() + f[12].toULongLong();   // utime + stime
    const unsigned long long start = f[19].toULongLong();      // field 22, ticks after boot
    const long rss = f[21].toLong();                           // field 24, pages

    p.pid = pid;
    p.kernel = flags & 0x00200000;                             // PF_KTHREAD
    p.state = stateName(QChar(f[0].isEmpty() ? '?' : f[0][0]));
    p.threads = f[17].toInt();                                 // field 20
    p.start = double(start) / m_hz;
    p.mem = double(rss) * m_pageSize;

    if (p.ticks == 0 && !p.seen) {
        p.cpu = 0;                                             // first sight: no rate yet
    } else {
        const unsigned long long d = ticks >= p.ticks ? ticks - p.ticks : 0;
        p.cpu = m_dTotal ? qBound(0.0, double(d) / double(m_dTotal), 1.0) : 0;
    }
    p.ticks = ticks;

    if (p.user.isEmpty()) {
        const uint uid = QFileInfo(dir).ownerId();
        p.user = userName(uid);
        p.mine = uid == m_uid;
        QByteArray cmd = readAll(dir + "/cmdline");
        while (cmd.endsWith('\0'))
            cmd.chop(1);
        cmd.replace('\0', ' ');
        p.command = cmd.isEmpty() ? "[" + comm + "]" : QString::fromUtf8(cmd);
        // comm is cut at 15 characters: then take the full name from argv[0]
        // (only then: programs like sshd rewrite argv[0] into a status line)
        const QString argv0 = QString::fromUtf8(cmd.left(cmd.indexOf(' ') < 0 ? cmd.size() : cmd.indexOf(' ')));
        const QString base = argv0.section('/', -1);
        p.name = (comm.size() == 15 && base.startsWith(comm) && base.size() > comm.size()) ? base : comm;
    }

    // GPU memory held through DRM fds (readable for our own processes). Listing
    // every fd is the expensive part: done for new processes and every 4th round.
    p.gpuMem = 0;
    if (p.mine) {
        if (!p.seen || m_round % 4 == 0) {
            p.drmFdinfo.clear();
            const QFileInfoList fds = QDir(dir + "/fd").entryInfoList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
            for (const QFileInfo &fd : fds)
                if (fd.symLinkTarget().startsWith("/dev/dri/"))
                    p.drmFdinfo.append(dir + "/fdinfo/" + fd.fileName());
        }
        struct Client { double mem = 0; unsigned long long frag = 0, vt = 0; };
        QHash<QString, Client> clients;     // dup'd fds share a client: count it once
        for (const QString &info : p.drmFdinfo) {
            QString id;
            Client c;
            for (const QByteArray &l : readAll(info).split('\n')) {
                if (l.startsWith("drm-client-id:"))
                    id = QString::fromLatin1(l.mid(14).trimmed());
                else if (l.startsWith("drm-resident-memory:")) {
                    const QByteArray v = l.mid(20).trimmed();
                    c.mem = v.split(' ').value(0).toDouble() * (v.endsWith("MiB") ? 1048576 : v.endsWith("KiB") ? 1024 : 1);
                } else if (l.startsWith("drm-engine-fragment:"))
                    c.frag = l.mid(20).trimmed().split(' ').value(0).toULongLong();
                else if (l.startsWith("drm-engine-vertex-tiler:"))
                    c.vt = l.mid(24).trimmed().split(' ').value(0).toULongLong();
            }
            if (!id.isEmpty())
                clients[id] = c;
        }
        unsigned long long frag = 0, vt = 0;
        for (const Client &c : clients) {
            p.gpuMem += c.mem;
            frag += c.frag;
            vt += c.vt;
        }
        // fragment and vertex/tiler jobs overlap: the busier engine is the load
        if (p.seen && m_dNs > 0 && frag >= p.fragNs && vt >= p.vtNs)
            p.gpu = qBound(0.0, double(qMax(frag - p.fragNs, vt - p.vtNs)) / double(m_dNs), 1.0);
        else
            p.gpu = 0;
        p.fragNs = frag;
        p.vtNs = vt;
    }
    p.seen = true;
    return true;
}

QVariantMap ProcessModel::get(int pid) const
{
    auto it = m_index.constFind(pid);
    if (it == m_index.constEnd())
        return {};
    QVariantMap m;
    const QModelIndex i = index(*it);
    const QHash<int, QByteArray> names = roleNames();
    for (auto r = names.cbegin(); r != names.cend(); ++r)
        m.insert(QString::fromLatin1(r.value()), data(i, r.key()));
    return m;
}

QVector<Proc> ProcScanner::scan()
{
    QElapsedTimer took;
    took.start();
    const unsigned long long total = cpuTotalJiffies();
    m_dTotal = m_lastTotal && total > m_lastTotal ? total - m_lastTotal : 0;
    m_lastTotal = total;
    m_round++;
    static QElapsedTimer clock;
    if (!clock.isValid())
        clock.start();
    const qint64 nowNs = clock.nsecsElapsed();
    m_dNs = m_lastNs ? nowNs - m_lastNs : 0;
    m_lastNs = nowNs;

    QVector<Proc> out;
    QHash<int, Proc> next;
    for (const QString &e : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool num = false;
        const int pid = e.toInt(&num);
        if (!num)
            continue;
        Proc p = m_prev.value(pid);
        if (readProc(pid, p)) {
            next.insert(pid, p);
            out.append(p);
        }
    }
    m_prev = next;
    if (qEnvironmentVariableIsSet("IOLITE_MONITOR_TIMING"))
        qInfo("processes: scan %lld us, %lld rows", took.nsecsElapsed() / 1000, (long long)out.size());
    return out;
}

void ProcessModel::refresh()
{
    QVector<Proc> snap;
    QMetaObject::invokeMethod(m_scanner, [&snap, s = m_scanner] { snap = s->scan(); }, Qt::BlockingQueuedConnection);
    apply(snap);
}

// Brings the rows in line with a scan: rows keep their place, so the view
// keeps its scroll position; one dataChanged for all changed rows, since
// each one makes the sorting proxy re-sort and the list re-lay out.
void ProcessModel::apply(const QVector<Proc> &snap)
{
    QElapsedTimer took;
    took.start();
    QHash<int, bool> alive;
    QVector<Proc> fresh;
    int first = -1, last = -1;
    for (const Proc &p : snap) {
        alive.insert(p.pid, true);
        auto it = m_index.constFind(p.pid);
        if (it == m_index.constEnd()) {
            fresh.append(p);
            continue;
        }
        Proc &old = m_rows[*it];
        const bool differs = qRound(old.cpu * 1000) != qRound(p.cpu * 1000) || old.mem != p.mem
            || old.state != p.state || old.threads != p.threads || old.gpuMem != p.gpuMem
            || qRound(old.gpu * 1000) != qRound(p.gpu * 1000);
        old = p;
        if (differs) {
            first = first < 0 ? *it : qMin(first, *it);
            last = qMax(last, *it);
        }
    }
    if (first >= 0)
        emit dataChanged(index(first), index(last));
    // remove the dead, from the end so row numbers stay valid
    for (int r = m_rows.size() - 1; r >= 0; r--) {
        if (alive.contains(m_rows[r].pid))
            continue;
        int from = r;
        while (from > 0 && !alive.contains(m_rows[from - 1].pid))
            from--;
        beginRemoveRows({}, from, r);
        m_rows.remove(from, r - from + 1);
        endRemoveRows();
        r = from;
    }
    if (!fresh.isEmpty()) {
        beginInsertRows({}, m_rows.size(), m_rows.size() + fresh.size() - 1);
        m_rows += fresh;
        endInsertRows();
    }
    m_index.clear();
    for (int r = 0; r < m_rows.size(); r++)
        m_index.insert(m_rows[r].pid, r);
    emit refreshed();
    if (qEnvironmentVariableIsSet("IOLITE_MONITOR_TIMING"))
        qInfo("processes: apply %lld us", took.nsecsElapsed() / 1000);
}

QString ProcessModel::stop(int pid, bool force)
{
    if (pid <= 1)
        return QStringLiteral("Not stopping PID %1: that is the system itself.").arg(pid);
    if (::kill(pid, force ? SIGKILL : SIGTERM) == 0)
        return {};
    const int err = errno;
    QString owner;
    auto it = m_index.constFind(pid);
    if (it != m_index.constEnd())
        owner = m_rows[*it].user;
    if (err == EPERM)
        return QStringLiteral("Not allowed: this process belongs to %1.").arg(owner.isEmpty() ? "another user" : owner);
    if (err == ESRCH)
        return QStringLiteral("It has already exited.");
    return QString::fromLocal8Bit(strerror(err));
}

ProcessFilter::ProcessFilter(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    sort(0);
    connect(this, &QAbstractItemModel::rowsInserted, this, &ProcessFilter::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &ProcessFilter::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &ProcessFilter::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &ProcessFilter::countChanged);
}

void ProcessFilter::update()
{
    invalidate();
    emit changed();
    emit countChanged();
}

void ProcessFilter::setSortKey(const QString &k)
{
    if (k == m_sortKey)
        return;
    m_sortKey = k;
    m_descending = k != "name" && k != "pid";   // numbers: biggest first; names: A to Z
    update();
}

void ProcessFilter::setScope(const QString &s) { if (s != m_scope) { m_scope = s; update(); } }
void ProcessFilter::setDescending(bool d) { if (d != m_descending) { m_descending = d; update(); } }
void ProcessFilter::setSearch(const QString &s) { if (s != m_search) { m_search = s; update(); } }
void ProcessFilter::setActiveOnly(bool on) { if (on != m_activeOnly) { m_activeOnly = on; update(); } }
void ProcessFilter::setGpuOnly(bool on) { if (on != m_gpuOnly) { m_gpuOnly = on; update(); } }

bool ProcessFilter::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    const QModelIndex i = sourceModel()->index(row, 0, parent);
    const bool kernel = i.data(ProcessModel::KernelRole).toBool();
    const bool mine = i.data(ProcessModel::MineRole).toBool();
    if (m_scope == "kernel" ? !kernel
        : m_scope == "mine" ? (kernel || !mine)
        : m_scope == "others" ? (kernel || mine)
        : false)
        return false;
    if (m_activeOnly && i.data(ProcessModel::CpuRole).toDouble() <= 0)
        return false;
    if (m_gpuOnly && i.data(ProcessModel::GpuMemRole).toDouble() <= 0 && i.data(ProcessModel::GpuRole).toDouble() <= 0)
        return false;
    if (!m_search.isEmpty()) {
        const QString q = m_search.trimmed();
        if (!i.data(ProcessModel::NameRole).toString().contains(q, Qt::CaseInsensitive)
            && !i.data(ProcessModel::CommandRole).toString().contains(q, Qt::CaseInsensitive)
            && i.data(ProcessModel::PidRole).toString() != q)
            return false;
    }
    return true;
}

// One ascending sort; the comparison flips for descending, so the view never
// sees a sort-order change. Ties fall back to memory, then pid.
bool ProcessFilter::lessThan(const QModelIndex &a, const QModelIndex &b) const
{
    const bool d = m_descending;
    if (m_sortKey == "name") {
        const int c = QString::compare(a.data(ProcessModel::NameRole).toString(),
                                       b.data(ProcessModel::NameRole).toString(), Qt::CaseInsensitive);
        if (c)
            return d ? c > 0 : c < 0;
    } else if (m_sortKey != "pid") {
        const int role = m_sortKey == "mem" ? ProcessModel::MemRole
                       : m_sortKey == "gpu" ? ProcessModel::GpuRole
                       : m_sortKey == "gpumem" ? ProcessModel::GpuMemRole
                       : m_sortKey == "start" ? ProcessModel::StartRole
                       : ProcessModel::CpuRole;
        const double x = a.data(role).toDouble(), y = b.data(role).toDouble();
        if (x != y)
            return d ? x > y : x < y;
        if (role != ProcessModel::MemRole) {
            const double mx = a.data(ProcessModel::MemRole).toDouble(), my = b.data(ProcessModel::MemRole).toDouble();
            if (mx != my)
                return mx > my;
        }
    }
    const int pa = a.data(ProcessModel::PidRole).toInt(), pb = b.data(ProcessModel::PidRole).toInt();
    return (m_sortKey == "pid" && d) ? pa > pb : pa < pb;
}
