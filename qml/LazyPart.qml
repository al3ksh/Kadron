import QtQuick

// A page the first frame doesn't need. It loads at once when first `wanted`
// or asked for through ready(), or in the background, a slice at a time,
// once Main sets `preload` after startup.
Loader {
    id: part
    property bool wanted: false
    property bool preload: false
    property bool used: false
    // The loaded page, or null; untyped, as each part has its own members.
    readonly property var page: item

    // The loaded page, finishing a background load on the spot.
    function ready() {
        used = true
        return item
    }

    active: used || preload
    asynchronous: !used
    onWantedChanged: if (wanted) used = true
}
