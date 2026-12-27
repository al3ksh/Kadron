import QtQuick

// A dialog that is built when it is first opened, or in the background after
// startup (see LazyPart).
LazyPart {
    id: part
    readonly property bool shown: !!page && page.visible

    function open() { ready().open() }
    function close() { if (page) page.close() }

    // Centred in the window, as if it were declared there.
    onLoaded: page.parent = part.parent
}
