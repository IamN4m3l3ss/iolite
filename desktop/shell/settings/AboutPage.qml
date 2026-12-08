import QtQuick
import Quickshell
import Quickshell.Io
import Iolite.Theme
import Iolite.Shell

SettingsPage {
    id: page
    title: "About"

    property var info: ({})
    Process {
        running: true
        command: ["sh", "-c",
            "echo \"kernel=$(uname -r)\"; . /etc/os-release; echo \"os=$PRETTY_NAME\";" +
            "echo \"host=$(cat /etc/hostname)\"; echo \"cpus=$(nproc)\";" +
            "awk '/MemTotal/{printf \"mem=%.1f GB\\n\", $2/1048576}' /proc/meminfo;" +
            "df -h / | awk 'NR==2{print \"disk=\" $3 \" used of \" $2}';" +
            "echo \"uptime=$(uptime -p | sed 's/^up //')\""]
        stdout: StdioCollector {
            onStreamFinished: {
                const o = {}
                for (const l of text.split("\n")) {
                    const i = l.indexOf("=")
                    if (i > 0) o[l.slice(0, i)] = l.slice(i + 1)
                }
                page.info = o
            }
        }
    }

    Group {
        title: "Device"
        SettingRow { icon: "smartphone"; title: "Model"; detail: "Samsung Galaxy Note10+ (d2s)" }
        SettingRow { icon: "memory"; title: "Processor"; detail: "Exynos 9825 · " + (page.info.cpus || 8) + " cores" }
        SettingRow { icon: "view_in_ar"; title: "Graphics"; detail: "Mali-G76 MP12 · panfrost" }
        SettingRow { icon: "memory_alt"; title: "Memory"; detail: page.info.mem || "" }
        SettingRow { icon: "hard_drive"; title: "Storage"; detail: page.info.disk || "" }
    }
    Group {
        title: "Software"
        SettingRow { icon: "deployed_code"; title: "System"; detail: page.info.os || "" }
        SettingRow { icon: "terminal"; title: "Kernel"; detail: page.info.kernel || "" }
        SettingRow { icon: "badge"; title: "Hostname"; detail: page.info.host || "" }
        SettingRow { icon: "schedule"; title: "Uptime"; detail: page.info.uptime || "" }
    }
}
