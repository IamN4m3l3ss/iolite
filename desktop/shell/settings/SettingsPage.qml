import QtQuick
import Iolite.Theme

// A settings page: the shared Page scaffold, Back goes up the stack.
Page {
    property var nav
    onBackRequested: nav.back()
    Keys.onBackPressed: e => { nav.back(); e.accepted = true }
}
