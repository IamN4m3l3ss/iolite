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

    ListGroup {
        title: "Device"
        ListItem { icon: "smartphone"; title: "Model"; detail: "Samsung Galaxy Note10+ (d2s)" }
        ListItem { icon: "memory"; title: "Processor"; detail: "Exynos 9825 · " + (page.info.cpus || 8) + " cores" }
        ListItem { icon: "view_in_ar"; title: "Graphics"; detail: "Mali-G76 MP12 · panfrost" }
        ListItem { icon: "memory_alt"; title: "Memory"; detail: page.info.mem || "" }
        ListItem { icon: "hard_drive"; title: "Storage"; detail: page.info.disk || "" }
    }
    ListGroup {
        title: "Software"
        ListItem { icon: "deployed_code"; title: "System"; detail: page.info.os || "" }
        ListItem { icon: "terminal"; title: "Kernel"; detail: page.info.kernel || "" }
        ListItem { icon: "badge"; title: "Hostname"; detail: page.info.host || "" }
        ListItem { icon: "schedule"; title: "Uptime"; detail: page.info.uptime || "" }
    }
}
