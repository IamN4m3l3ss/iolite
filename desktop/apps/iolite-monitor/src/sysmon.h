// System-wide stats for the overview page, sampled once a second from /proc
// and /sys. Everything a mainline d2s kernel does not expose yet (battery,
// temperatures, CPU/GPU frequencies) comes back as an empty list or -1, and
// the UI says so; the readers are generic, so they light up with the drivers.
#pragma once

#include <QHash>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <functional>
#include <QVariantList>
#include <QVector>
#include <QString>

// Everything a sample produces. SysSampler fills its own copy on a worker
// thread (reading /proc and /sys takes 25-50 ms on d2s, too long for the UI
// thread); SystemMonitor shows the latest copy it was handed.
struct SysState
{
    static constexpr int kHistory = 60;
    struct Cpu { QString cluster; unsigned long long busy = 0, total = 0; double usage = 0; QVector<double> hist; };
    static void push(QVector<double> &h, double v);
    static QVariantList toList(const QVector<double> &h);

    qint64 m_lastMs = 0;

    QVector<Cpu> m_cpus;
    unsigned long long m_busyAll = 0, m_totalAll = 0;
    double m_cpuUsage = 0;
    QVector<double> m_cpuHist;
    QVariantList m_clusters;
    QString m_load;
    double m_uptime = 0;
    int m_procs = 0, m_threads = 0;
    bool m_cpuFreqKnown = false;

    double m_memTotal = 0, m_memUsed = 0, m_memCached = 0, m_memFree = 0, m_swapTotal = 0, m_swapUsed = 0;
    QVector<double> m_memHist;

    QString m_gpuName;
    QString m_gpuDev;               // sysfs device dir of the render node's GPU
    double m_gpuMem = 0, m_gpuBusy = -1;
    int m_gpuClients = 0;
    QString m_gpuBusyNote;
    double m_gpuFreq = -1;          // MHz (devfreq), -1 = unknown
    QVector<double> m_gpuHist, m_gpuMemHist;
    QHash<QString, unsigned long long> m_gpuEngineNs;   // client id -> engine ns at last sample
    QStringList m_drmFdinfo;        // fdinfo files of DRM fds we can read
    int m_round = 0;

    QString m_netIf;
    unsigned long long m_rxBytes = 0, m_txBytes = 0;
    double m_netRx = 0, m_netTx = 0;
    QVector<double> m_rxHist, m_txHist;
    QString m_disk;
    unsigned long long m_sectRead = 0, m_sectWritten = 0, m_ioMs = 0;
    double m_diskRead = 0, m_diskWrite = 0, m_diskBusy = 0, m_rootUsed = 0, m_rootTotal = 0;
    QVector<double> m_diskHist, m_diskReadHist, m_diskWriteHist;

    QVariantList m_batteries, m_thermals;
    QVector<double> m_thermalHist, m_batteryHist;
};

class SysSampler : public QObject, public SysState
{
    Q_OBJECT
public:
    void init();                    // topology, GPU and a first sample (before the thread runs)
    void start(QObject *sink, std::function<void(SysState)> deliver);   // in the worker thread

private:
    void sample();
    void readCpuTopology();
    void sampleCpu(double dt);
    void sampleMemory();
    void sampleGpu(double dt);
    void sampleIo(double dt);
    void sampleSensors();
    QTimer *m_timer = nullptr;
};

class SystemMonitor : public QObject, private SysState
{
    Q_OBJECT
    // CPU
    Q_PROPERTY(double cpuUsage READ cpuUsage NOTIFY updated)          // 0..1, whole CPU
    Q_PROPERTY(QList<qreal> cpuHistory READ cpuHistory NOTIFY updated)
    Q_PROPERTY(QVariantList coreHistory READ coreHistory NOTIFY updated)  // [cpu] -> history
    Q_PROPERTY(QVariantList clusters READ clusters NOTIFY updated)    // {name, usage, cores:[{cpu, usage, freq}]}
    Q_PROPERTY(int cpuCount READ cpuCount CONSTANT)
    Q_PROPERTY(QString loadAverage READ loadAverage NOTIFY updated)
    Q_PROPERTY(double uptime READ uptime NOTIFY countsChanged)              // seconds
    Q_PROPERTY(int processCount READ processCount NOTIFY countsChanged)
    Q_PROPERTY(int threadCount READ threadCount NOTIFY updated)
    // memory (bytes)
    Q_PROPERTY(double memTotal READ memTotal NOTIFY updated)
    Q_PROPERTY(double memUsed READ memUsed NOTIFY updated)
    Q_PROPERTY(double memCached READ memCached NOTIFY updated)
    Q_PROPERTY(double memAvailable READ memAvailable NOTIFY updated)
    Q_PROPERTY(double memFree READ memFree NOTIFY updated)
    Q_PROPERTY(double swapTotal READ swapTotal NOTIFY updated)
    Q_PROPERTY(double swapUsed READ swapUsed NOTIFY updated)
    Q_PROPERTY(QList<qreal> memHistory READ memHistory NOTIFY updated)
    // GPU
    Q_PROPERTY(QString gpuName READ gpuName CONSTANT)
    Q_PROPERTY(double gpuMemory READ gpuMemory NOTIFY updated)        // bytes, resident, readable clients
    Q_PROPERTY(int gpuClients READ gpuClients NOTIFY updated)
    Q_PROPERTY(double gpuBusy READ gpuBusy NOTIFY updated)            // 0..1, -1 = unknown
    Q_PROPERTY(QString gpuBusyNote READ gpuBusyNote NOTIFY updated)
    Q_PROPERTY(double gpuFreq READ gpuFreq NOTIFY updated)            // MHz, -1 = unknown
    Q_PROPERTY(QList<qreal> gpuHistory READ gpuHistory NOTIFY updated)
    Q_PROPERTY(QList<qreal> gpuMemHistory READ gpuMemHistory NOTIFY updated)
    // I/O (bytes per second)
    Q_PROPERTY(QString netInterface READ netInterface NOTIFY updated)
    Q_PROPERTY(double netRx READ netRx NOTIFY updated)
    Q_PROPERTY(double netTx READ netTx NOTIFY updated)
    Q_PROPERTY(QList<qreal> netRxHistory READ netRxHistory NOTIFY updated)
    Q_PROPERTY(QList<qreal> netTxHistory READ netTxHistory NOTIFY updated)
    Q_PROPERTY(double diskRead READ diskRead NOTIFY updated)
    Q_PROPERTY(double diskWrite READ diskWrite NOTIFY updated)
    Q_PROPERTY(double diskBusy READ diskBusy NOTIFY updated)          // 0..1 active time
    Q_PROPERTY(QString diskName READ diskName NOTIFY updated)
    Q_PROPERTY(QList<qreal> diskHistory READ diskHistory NOTIFY updated)
    Q_PROPERTY(QList<qreal> diskReadHistory READ diskReadHistory NOTIFY updated)
    Q_PROPERTY(QList<qreal> diskWriteHistory READ diskWriteHistory NOTIFY updated)
    Q_PROPERTY(double rootUsed READ rootUsed NOTIFY updated)
    Q_PROPERTY(double rootTotal READ rootTotal NOTIFY updated)
    // sensors that need drivers
    Q_PROPERTY(QVariantList batteries READ batteries NOTIFY updated)  // {name, capacity, status, power}
    Q_PROPERTY(QVariantList thermals READ thermals NOTIFY updated)    // {name, temp}
    Q_PROPERTY(bool cpuFreqKnown READ cpuFreqKnown NOTIFY updated)
    Q_PROPERTY(QList<qreal> thermalHistory READ thermalHistory NOTIFY updated)  // hottest zone, °C
    Q_PROPERTY(QList<qreal> batteryHistory READ batteryHistory NOTIFY updated)  // first battery, %

    Q_PROPERTY(int historyLength READ historyLength CONSTANT)
    // false while nothing shows the graphs: then only countsChanged fires
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)

public:
    explicit SystemMonitor(QObject *parent = nullptr);
    ~SystemMonitor() override;

    double cpuUsage() const { return m_cpuUsage; }
    QList<qreal> cpuHistory() const { return m_cpuHist; }
    QVariantList coreHistory() const;
    QVariantList clusters() const { return m_clusters; }
    int cpuCount() const { return m_cpus.size(); }
    QString loadAverage() const { return m_load; }
    double uptime() const { return m_uptime; }
    int processCount() const { return m_procs; }
    int threadCount() const { return m_threads; }
    double memTotal() const { return m_memTotal; }
    double memUsed() const { return m_memUsed; }
    double memCached() const { return m_memCached; }
    double memAvailable() const { return m_memTotal - m_memUsed; }
    double memFree() const { return m_memFree; }
    double swapTotal() const { return m_swapTotal; }
    double swapUsed() const { return m_swapUsed; }
    QList<qreal> memHistory() const { return m_memHist; }
    QString gpuName() const { return m_gpuName; }
    double gpuMemory() const { return m_gpuMem; }
    int gpuClients() const { return m_gpuClients; }
    double gpuBusy() const { return m_gpuBusy; }
    QString gpuBusyNote() const { return m_gpuBusyNote; }
    double gpuFreq() const { return m_gpuFreq; }
    QList<qreal> gpuHistory() const { return m_gpuHist; }
    QList<qreal> gpuMemHistory() const { return m_gpuMemHist; }
    QString netInterface() const { return m_netIf; }
    double netRx() const { return m_netRx; }
    double netTx() const { return m_netTx; }
    QList<qreal> netRxHistory() const { return m_rxHist; }
    QList<qreal> netTxHistory() const { return m_txHist; }
    double diskRead() const { return m_diskRead; }
    double diskWrite() const { return m_diskWrite; }
    double diskBusy() const { return m_diskBusy; }
    QString diskName() const { return m_disk; }
    QList<qreal> diskHistory() const { return m_diskHist; }
    QList<qreal> diskReadHistory() const { return m_diskReadHist; }
    QList<qreal> diskWriteHistory() const { return m_diskWriteHist; }
    double rootUsed() const { return m_rootUsed; }
    double rootTotal() const { return m_rootTotal; }
    QVariantList batteries() const { return m_batteries; }
    QVariantList thermals() const { return m_thermals; }
    bool cpuFreqKnown() const { return m_cpuFreqKnown; }
    QList<qreal> thermalHistory() const { return m_thermalHist; }
    QList<qreal> batteryHistory() const { return m_batteryHist; }
    int historyLength() const { return kHistory; }
    bool live() const { return m_live; }
    void setLive(bool on);

signals:
    void updated();
    void countsChanged();
    void liveChanged();

private:
    bool m_live = true;
    QThread m_thread;
    SysSampler *m_sampler;
};
