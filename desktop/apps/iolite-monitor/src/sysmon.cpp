#include <QScopeGuard>
#include <QElapsedTimer>
#include "sysmon.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QTextStream>
#include <QProcess>
#include <algorithm>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <sys/statvfs.h>
#include <unistd.h>

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();          // /proc and /sys files report size 0: read to EOF
}

static QString readLine(const QString &path)
{
    return QString::fromUtf8(readAll(path)).trimmed();
}

static double readNumber(const QString &path, bool *ok = nullptr)
{
    const QString s = readLine(path);
    bool good = false;
    const double v = s.toDouble(&good);
    if (ok)
        *ok = good && !s.isEmpty();
    return good ? v : 0;
}

void SysSampler::init()
{
    readCpuTopology();

    // GPU: the device behind the first render node (panfrost on d2s)
    const QStringList nodes = QDir("/sys/class/drm").entryList({ "renderD*" }, QDir::Dirs | QDir::System);
    if (!nodes.isEmpty()) {
        m_gpuDev = QFileInfo("/sys/class/drm/" + nodes.first() + "/device").canonicalFilePath();
        const QString driver = QFileInfo(m_gpuDev + "/driver").canonicalFilePath().section('/', -1);
        const QStringList compat = QString::fromUtf8(readAll(m_gpuDev + "/of_node/compatible")).split(QChar(0), Qt::SkipEmptyParts);
        QString model = compat.value(0);
        if (compat.join(' ').contains(QRegularExpression("exynos98(20|25)")))
            model = "Mali-G76 MP12";
        m_gpuName = driver.isEmpty() ? model : model + " · " + driver;
    }

    sample();
}

void SysSampler::start(QObject *sink, std::function<void(SysState)> deliver)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, [this, sink, deliver] {
        sample();
        const SysState snap = *this;
        QMetaObject::invokeMethod(sink, [deliver, snap] { deliver(snap); }, Qt::QueuedConnection);
    });
    m_timer->start();
}

SystemMonitor::SystemMonitor(QObject *parent)
    : QObject(parent), m_sampler(new SysSampler)
{
    m_sampler->init();
    static_cast<SysState &>(*this) = *m_sampler;
    m_sampler->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_sampler, &QObject::deleteLater);
    m_thread.setObjectName("sysmon");
    m_thread.start(QThread::LowPriority);
    QMetaObject::invokeMethod(m_sampler, [this, s = m_sampler] {
        s->start(this, [this](SysState st) {
            QElapsedTimer took;
            took.start();
            static_cast<SysState &>(*this) = st;
            emit countsChanged();
            if (m_live)
                emit updated();
            if (qEnvironmentVariableIsSet("IOLITE_MONITOR_TIMING"))
                qInfo("system: apply %lld us", took.nsecsElapsed() / 1000);
        });
    });
}

void SystemMonitor::setLive(bool on)
{
    if (on == m_live)
        return;
    m_live = on;
    if (on)
        emit updated();     // catch up on what was sampled meanwhile
    emit liveChanged();
}

SystemMonitor::~SystemMonitor()
{
    m_thread.quit();
    m_thread.wait();
}

void SysState::push(QVector<double> &h, double v)
{
    h.append(v);
    while (h.size() > kHistory)
        h.removeFirst();
}

QVariantList SystemMonitor::coreHistory() const
{
    QVariantList l;
    for (const Cpu &c : m_cpus)
        l.append(QVariant::fromValue(c.hist));
    return l;
}

QVariantList SysState::toList(const QVector<double> &h)
{
    QVariantList l;
    l.reserve(h.size());
    for (double v : h)
        l.append(v);
    return l;
}

void SysSampler::readCpuTopology()
{
    // "CPU implementer"/"CPU part" per processor -> core name
    static const QHash<QString, QString> names = {
        { "0x41:0xd03", "Cortex-A53" }, { "0x41:0xd04", "Cortex-A35" },
        { "0x41:0xd05", "Cortex-A55" }, { "0x41:0xd0a", "Cortex-A75" },
        { "0x41:0xd0b", "Cortex-A76" }, { "0x41:0xd0d", "Cortex-A77" },
        { "0x53:0x001", "Mongoose M1" }, { "0x53:0x002", "Mongoose M3" },
        { "0x53:0x003", "Mongoose M4" }, { "0x53:0x004", "Mongoose M5" },
    };
    QString impl, part;
    int cpu = -1;
    auto flush = [&] {
        if (cpu < 0)
            return;
        if (m_cpus.size() <= cpu)
            m_cpus.resize(cpu + 1);
        m_cpus[cpu].cluster = names.value(impl + ":" + part, part.isEmpty() ? "CPU" : "core " + part);
    };
    const QStringList lines = QString::fromUtf8(readAll("/proc/cpuinfo")).split('\n');
    for (const QString &l : lines) {
        const QString key = l.section(':', 0, 0).trimmed(), val = l.section(':', 1).trimmed();
        if (key == "processor") {
            flush();
            cpu = val.toInt();
            impl.clear();
            part.clear();
        } else if (key == "CPU implementer") {
            impl = val;
        } else if (key == "CPU part") {
            part = val;
        }
    }
    flush();
    if (m_cpus.isEmpty())
        m_cpus.resize(sysconf(_SC_NPROCESSORS_CONF));
}

void SysSampler::sample()
{
    QElapsedTimer took;
    took.start();
    const auto timing = qScopeGuard([&] {
        if (qEnvironmentVariableIsSet("IOLITE_MONITOR_TIMING"))
            qInfo("system: sample %lld us", took.nsecsElapsed() / 1000);
    });
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double dt = m_lastMs ? (now - m_lastMs) / 1000.0 : 0;
    m_lastMs = now;

    sampleCpu(dt);
    sampleMemory();
    sampleGpu(dt);
    sampleIo(dt);
    sampleSensors();
}

void SysSampler::sampleCpu(double dt)
{
    const QStringList lines = QString::fromUtf8(readAll("/proc/stat")).split('\n');
    for (const QString &l : lines) {
        if (!l.startsWith("cpu"))
            continue;
        const QStringList f = l.split(' ', Qt::SkipEmptyParts);
        if (f.size() < 8)
            continue;
        unsigned long long v[10] = {};
        for (int i = 1; i < f.size() && i <= 10; i++)
            v[i - 1] = f[i].toULongLong();
        // user nice system idle iowait irq softirq steal (guest is inside user)
        const unsigned long long idle = v[3] + v[4];
        const unsigned long long total = v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6] + v[7];
        const unsigned long long busy = total - idle;
        if (f[0] == "cpu") {
            if (dt > 0 && total > m_totalAll)
                m_cpuUsage = double(busy - m_busyAll) / double(total - m_totalAll);
            m_busyAll = busy;
            m_totalAll = total;
        } else {
            const int n = f[0].mid(3).toInt();
            if (n < 0 || n >= m_cpus.size())
                continue;
            Cpu &c = m_cpus[n];
            // an offline core keeps its counters: report it idle
            c.usage = (dt > 0 && total > c.total) ? double(busy - c.busy) / double(total - c.total) : 0;
            c.busy = busy;
            c.total = total;
            if (dt > 0)
                push(c.hist, c.usage);
        }
    }
    if (dt > 0)
        push(m_cpuHist, m_cpuUsage);

    // clusters, biggest cores first (higher cpu numbers on Exynos)
    m_clusters.clear();
    m_cpuFreqKnown = false;
    QVariantList cores;
    QString name;
    double sum = 0;
    auto close = [&] {
        if (cores.isEmpty())
            return;
        QVariantMap m;
        m["name"] = name;
        m["usage"] = sum / cores.size();
        m["cores"] = cores;
        m_clusters.append(m);
        cores.clear();
        sum = 0;
    };
    for (int i = m_cpus.size() - 1; i >= 0; i--) {
        if (m_cpus[i].cluster != name)
            close();
        name = m_cpus[i].cluster;
        bool ok = false;
        const double khz = readNumber(QString("/sys/devices/system/cpu/cpu%1/cpufreq/scaling_cur_freq").arg(i), &ok);
        m_cpuFreqKnown |= ok;
        QVariantMap c;
        c["cpu"] = i;
        c["usage"] = m_cpus[i].usage;
        c["freq"] = ok ? khz / 1000.0 : -1;     // MHz
        cores.prepend(c);
        sum += m_cpus[i].usage;
    }
    close();

    const QStringList la = readLine("/proc/loadavg").split(' ');
    m_load = la.mid(0, 3).join("  ");
    m_threads = la.value(3).section('/', 1).toInt();
    m_uptime = readLine("/proc/uptime").section(' ', 0, 0).toDouble();
    int procs = 0;
    for (const QString &e : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool num = false;
        e.toInt(&num);
        procs += num;
    }
    m_procs = procs;
}

void SysSampler::sampleMemory()
{
    QHash<QString, double> kb;
    const QStringList lines = QString::fromUtf8(readAll("/proc/meminfo")).split('\n');
    for (const QString &l : lines) {
        const QStringList f = l.split(' ', Qt::SkipEmptyParts);
        if (f.size() >= 2)
            kb[f[0].chopped(1)] = f[1].toDouble();
    }
    m_memTotal = kb.value("MemTotal") * 1024;
    m_memUsed = (kb.value("MemTotal") - kb.value("MemAvailable")) * 1024;
    m_memCached = (kb.value("Cached") + kb.value("Buffers")) * 1024;
    m_memFree = kb.value("MemFree") * 1024;
    m_swapTotal = kb.value("SwapTotal") * 1024;
    m_swapUsed = (kb.value("SwapTotal") - kb.value("SwapFree")) * 1024;
    push(m_memHist, m_memTotal > 0 ? m_memUsed / m_memTotal : 0);
}

// GPU memory and (with panfrost profiling on) busy time, from the fdinfo of
// every DRM client we may read: our own processes, or all when run as root.
void SysSampler::sampleGpu(double dt)
{
    if (m_gpuDev.isEmpty())
        return;
    // clock: panfrost devfreq (ACPM G3D DVFS)
    bool freqOk = false;
    const double hz = readNumber(m_gpuDev + "/devfreq/" + m_gpuDev.section('/', -1) + "/cur_freq", &freqOk);
    m_gpuFreq = freqOk ? hz / 1e6 : -1;
    const bool profiling = readLine(m_gpuDev + "/profiling") == "1";
    QHash<QString, unsigned long long> engineNs;
    QHash<QString, double> memByClient;
    unsigned long long frag = 0, vt = 0;    // ns busy since last sample, per engine

    // finding the DRM fds means listing every fd of every process: every 5 s
    if (m_round++ % 5 == 0) {
        m_drmFdinfo.clear();
        const uint me = getuid();
        for (const QString &pid : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (!pid.at(0).isDigit())
                continue;
            if (me != 0 && QFileInfo("/proc/" + pid).ownerId() != me)
                continue;   // other users' fds are not readable anyway
            const QFileInfoList fds = QDir("/proc/" + pid + "/fd").entryInfoList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
            for (const QFileInfo &fd : fds)
                if (fd.symLinkTarget().startsWith("/dev/dri/"))
                    m_drmFdinfo.append("/proc/" + pid + "/fdinfo/" + fd.fileName());
        }
    }
    {
        for (const QString &info : m_drmFdinfo) {
            const QStringList lines = QString::fromUtf8(readAll(info)).split('\n');
            QString client;
            double mem = 0;
            QHash<QString, unsigned long long> eng;
            bool panfrost = false;
            for (const QString &l : lines) {
                const QString k = l.section(':', 0, 0), v = l.section(':', 1).trimmed();
                if (k == "drm-driver")
                    panfrost = v == "panfrost";
                else if (k == "drm-client-id")
                    client = v;
                else if (k == "drm-resident-memory")
                    mem = v.section(' ', 0, 0).toDouble() * (v.endsWith("MiB") ? 1048576 : v.endsWith("KiB") ? 1024 : 1);
                else if (k.startsWith("drm-engine-"))
                    eng[k.mid(11)] = v.section(' ', 0, 0).toULongLong();
            }
            if (!panfrost || client.isEmpty() || memByClient.contains(client))
                continue;   // dup'd fds share a client
            memByClient[client] = mem;
            for (auto it = eng.cbegin(); it != eng.cend(); ++it) {
                const QString key = client + "/" + it.key();
                engineNs[key] = it.value();
                const unsigned long long before = m_gpuEngineNs.value(key, it.value());
                const unsigned long long d = it.value() > before ? it.value() - before : 0;
                (it.key() == "fragment" ? frag : vt) += d;
            }
        }
    }
    double total = 0;
    for (double m : memByClient)
        total += m;
    m_gpuMem = total;
    m_gpuClients = memByClient.size();
    push(m_gpuMemHist, total);
    m_gpuEngineNs = engineNs;

    if (!profiling) {
        m_gpuBusy = -1;
        // panfrost only times GPU jobs with its profiling switch on (sysfs, root)
        m_gpuBusyNote = "Load: panfrost's job timing (profiling) is off";
    } else if (dt > 0) {
        // fragment and vertex/tiler jobs overlap: the busier engine is the load
        m_gpuBusy = qBound(0.0, double(qMax(frag, vt)) / (dt * 1e9), 1.0);
        m_gpuBusyNote.clear();
        push(m_gpuHist, m_gpuBusy);
    }
}

void SysSampler::sampleIo(double dt)
{
    sampleNetwork(dt);

    // storage: the internal UFS disk (sda), sectors are 512 bytes in diskstats
    unsigned long long rd = 0, wr = 0, ioMs = 0;
    const QStringList disks = QString::fromUtf8(readAll("/proc/diskstats")).split('\n');
    sampleDrives(dt, disks);
    for (const QString &l : disks) {
        const QStringList f = l.split(' ', Qt::SkipEmptyParts);
        if (f.size() < 10)
            continue;
        if (m_disk.isEmpty() && QRegularExpression("^(sd[a-z]|nvme\\dn\\d)$").match(f[2]).hasMatch()
            && !QFileInfo("/sys/block/" + f[2] + "/device").canonicalFilePath().contains("/usb"))
            m_disk = f[2];
        if (f[2] == m_disk) {
            rd = f[5].toULongLong();
            wr = f[9].toULongLong();
            ioMs = f.size() > 12 ? f[12].toULongLong() : 0;     // ms with I/O in flight
        }
    }
    if (dt > 0 && rd >= m_sectRead && wr >= m_sectWritten) {
        m_diskRead = (rd - m_sectRead) * 512.0 / dt;
        m_diskWrite = (wr - m_sectWritten) * 512.0 / dt;
        m_diskBusy = ioMs >= m_ioMs ? qBound(0.0, (ioMs - m_ioMs) / (dt * 1000), 1.0) : 0;
        push(m_diskHist, m_diskBusy);
        push(m_diskReadHist, m_diskRead);
        push(m_diskWriteHist, m_diskWrite);
    }
    m_ioMs = ioMs;
    m_sectRead = rd;
    m_sectWritten = wr;

    struct statvfs st;
    if (statvfs("/", &st) == 0) {
        m_rootTotal = double(st.f_blocks) * st.f_frsize;
        m_rootUsed = double(st.f_blocks - st.f_bfree) * st.f_frsize;
    }
}

static QHash<QString, QString> interfaceAddresses()
{
    QHash<QString, QString> ips;
    struct ifaddrs *ifa = nullptr;
    if (getifaddrs(&ifa) != 0)
        return ips;
    for (struct ifaddrs *i = ifa; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || ips.contains(i->ifa_name))
            continue;
        char buf[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr, buf, sizeof buf))
            ips[i->ifa_name] = buf;
    }
    freeifaddrs(ifa);
    return ips;
}

// `iw dev IF link`: SSID, band, signal and link rates (9 ms, no root needed)
static QVariantMap wifiLink(const QString &ifname)
{
    QVariantMap w;
    QProcess p;
    p.start("iw", { "dev", ifname, "link" });
    if (!p.waitForFinished(800))
        return w;
    const QStringList lines = QString::fromUtf8(p.readAllStandardOutput()).split('\n');
    w["connected"] = !lines.isEmpty() && lines.first().startsWith("Connected");
    for (const QString &raw : lines) {
        const QString l = raw.trimmed();
        const QString k = l.section(':', 0, 0), v = l.section(':', 1).trimmed();
        if (k == "SSID")
            w["ssid"] = v;
        else if (k == "freq")
            w["freq"] = v.toDouble();
        else if (k == "signal")
            w["signal"] = v.section(' ', 0, 0).toDouble();
        else if (k == "rx bitrate")
            w["rxBitrate"] = v.section(' ', 0, 0).toDouble();
        else if (k == "tx bitrate")
            w["txBitrate"] = v.section(' ', 0, 0).toDouble();
    }
    return w;
}

void SysSampler::sampleNetwork(double dt)
{
    const QHash<QString, QString> ips = interfaceAddresses();
    const bool wifiRound = m_netRound++ % 3 == 0;    // iw every 3 s
    QHash<QString, Net> seen;
    m_netList.clear();
    const QStringList lines = QString::fromUtf8(readAll("/proc/net/dev")).split('\n');
    for (const QString &l : lines.mid(2)) {
        const QString name = l.section(':', 0, 0).trimmed();
        const QStringList f = l.section(':', 1).split(' ', Qt::SkipEmptyParts);
        if (name.isEmpty() || name == "lo" || f.size() < 9)
            continue;
        const QString sys = "/sys/class/net/" + name;
        const QString dev = QFileInfo(sys + "/device").canonicalFilePath();
        const bool up = readLine(sys + "/operstate") == "up";
        QString kind, label;
        if (QFileInfo::exists(sys + "/wireless")) {
            kind = "wifi"; label = "Wi-Fi";
        } else if (dev.contains("/gadget")) {
            kind = "usb-gadget"; label = "USB link";
        } else if (dev.contains("/usb")) {
            kind = "usb"; label = "USB Ethernet";
        } else if (!dev.isEmpty()) {
            kind = "ethernet"; label = "Ethernet";
        } else {
            if (!up)
                continue;           // a virtual interface that is down: not interesting
            kind = "virtual"; label = name;
        }

        const unsigned long long rx = f[0].toULongLong(), tx = f[8].toULongLong();
        Net n = m_nets.value(name);
        double rxRate = 0, txRate = 0;
        if (dt > 0 && m_nets.contains(name) && rx >= n.rx && tx >= n.tx) {
            rxRate = (rx - n.rx) / dt;
            txRate = (tx - n.tx) / dt;
            push(n.rxHist, rxRate);
            push(n.txHist, txRate);
        }
        n.rx = rx;
        n.tx = tx;
        if (kind == "wifi" && (wifiRound || !m_nets.contains(name)))
            n.wifi = up ? wifiLink(name) : QVariantMap { { "connected", false } };
        seen[name] = n;

        QVariantMap m = n.wifi;
        m["name"] = name;
        m["kind"] = kind;
        m["label"] = label;
        m["up"] = up;
        m["ip"] = ips.value(name);
        m["rx"] = rxRate;
        m["tx"] = txRate;
        m["rxHist"] = toList(n.rxHist);
        m["txHist"] = toList(n.txHist);
        m_netList.append(m);
    }
    m_nets = seen;
    // Wi-Fi first, then wired/USB, virtual last
    static const QStringList order = { "wifi", "ethernet", "usb", "usb-gadget", "virtual" };
    std::stable_sort(m_netList.begin(), m_netList.end(), [](const QVariant &a, const QVariant &b) {
        return order.indexOf(a.toMap().value("kind").toString()) < order.indexOf(b.toMap().value("kind").toString());
    });
}

// Drives that come and go: USB mass storage and SD cards. Internal UFS
// (and loop, zram, nbd, ...) is not listed.
void SysSampler::sampleDrives(double dt, const QStringList &diskstats)
{
    QHash<QString, QStringList> mounts;            // disk -> mount points of it and its partitions
    for (const QString &l : QString::fromUtf8(readAll("/proc/self/mounts")).split('\n')) {
        const QString src = l.section(' ', 0, 0);
        if (src.startsWith("/dev/"))
            mounts[src.mid(5)].append(l.section(' ', 1, 1).replace("\\040", " "));
    }
    QHash<QString, Drive> seen;
    m_driveList.clear();
    for (const QString &l : diskstats) {
        const QStringList f = l.split(' ', Qt::SkipEmptyParts);
        if (f.size() < 10 || !QFileInfo::exists("/sys/block/" + f[2]))
            continue;               // partitions are not in /sys/block
        const QString dev = f[2], sys = "/sys/block/" + dev;
        const QString path = QFileInfo(sys + "/device").canonicalFilePath();
        const bool usb = path.contains("/usb"), sd = dev.startsWith("mmcblk") && !dev.contains("boot") && !dev.contains("rpmb");
        const double size = readNumber(sys + "/size") * 512;
        if ((!usb && !sd) || size <= 0)
            continue;

        Drive d = m_drives.value(dev);
        const unsigned long long rd = f[5].toULongLong(), wr = f[9].toULongLong();
        double rRate = 0, wRate = 0;
        if (dt > 0 && m_drives.contains(dev) && rd >= d.rd && wr >= d.wr) {
            rRate = (rd - d.rd) * 512.0 / dt;
            wRate = (wr - d.wr) * 512.0 / dt;
        }
        d.rd = rd;
        d.wr = wr;
        if (dt > 0)
            push(d.hist, rRate + wRate);
        seen[dev] = d;

        QStringList mp;
        double used = 0, total = 0;
        for (auto it = mounts.cbegin(); it != mounts.cend(); ++it) {
            if (it.key() != dev && !(it.key().startsWith(dev) && it.key().size() > dev.size()))
                continue;
            for (const QString &m : it.value()) {
                mp.append(m);
                struct statvfs st;
                if (statvfs(m.toLocal8Bit().constData(), &st) == 0) {
                    total += double(st.f_blocks) * st.f_frsize;
                    used += double(st.f_blocks - st.f_bfree) * st.f_frsize;
                }
            }
        }
        QString label = (readLine(sys + "/device/vendor") + " " + readLine(sys + "/device/model")).simplified();
        if (sd)
            label = readLine(sys + "/device/name").isEmpty() ? "microSD" : "microSD · " + readLine(sys + "/device/name");
        if (label.isEmpty())
            label = "USB drive";

        QVariantMap m;
        m["dev"] = dev;
        m["label"] = label;
        m["kind"] = sd ? "sd" : "usb";
        m["size"] = size;
        m["used"] = used;
        m["total"] = total;
        m["mounts"] = mp;
        m["read"] = rRate;
        m["write"] = wRate;
        m["hist"] = toList(d.hist);
        m_driveList.append(m);
    }
    m_drives = seen;
}

void SysSampler::sampleSensors()
{
    m_batteries.clear();
    const QString ps = "/sys/class/power_supply/";
    for (const QString &n : QDir(ps).entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        if (readLine(ps + n + "/type") != "Battery")
            continue;
        QVariantMap b;
        b["name"] = n;
        bool ok = false;
        const double cap = readNumber(ps + n + "/capacity", &ok);
        b["capacity"] = ok ? cap : -1;
        b["status"] = readLine(ps + n + "/status");
        double uw = readNumber(ps + n + "/power_now", &ok);
        if (!ok) {
            bool okI = false, okV = false;
            const double ua = readNumber(ps + n + "/current_now", &okI), uv = readNumber(ps + n + "/voltage_now", &okV);
            ok = okI && okV;
            uw = ua * uv / 1e6;
        }
        b["power"] = ok ? uw / 1e6 : 0;       // W, negative while discharging
        b["hasPower"] = ok;
        const auto opt = [&](const char *key, const QString &file, double scale) {
            bool have = false;
            const double v = readNumber(ps + n + "/" + file, &have);
            if (have)
                b[key] = v * scale;
        };
        opt("voltage", "voltage_now", 1e-6);          // V
        opt("current", "current_now", 1e-6);          // A
        opt("temp", "temp", 0.1);                     // C
        opt("cycles", "cycle_count", 1);
        opt("full", "charge_full", 1e-3);             // mAh
        opt("design", "charge_full_design", 1e-3);    // mAh
        b["health"] = readLine(ps + n + "/health");
        m_batteries.append(b);
    }

    m_thermals.clear();
    const QString tz = "/sys/class/thermal/";
    for (const QString &n : QDir(tz).entryList({ "thermal_zone*" }, QDir::Dirs | QDir::System)) {
        bool ok = false;
        const double mc = readNumber(tz + n + "/temp", &ok);
        if (!ok)
            continue;
        QVariantMap t;
        t["name"] = readLine(tz + n + "/type");
        t["temp"] = mc / 1000.0;
        m_thermals.append(t);
    }
    double hottest = -1000;
    for (const QVariant &t : m_thermals)
        hottest = qMax(hottest, t.toMap().value("temp").toDouble());
    if (!m_thermals.isEmpty())
        push(m_thermalHist, hottest);
    if (!m_batteries.isEmpty() && m_batteries.first().toMap().value("capacity").toDouble() >= 0)
        push(m_batteryHist, m_batteries.first().toMap().value("capacity").toDouble());
}
