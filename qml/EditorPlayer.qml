import QtQuick

// What the editor sees of a player. The real one (EditorPlayerMedia.qml) is
// made with the first file: loading Qt Multimedia and FFmpeg would otherwise
// hold up the window on every start.
Item {
    id: player
    property url source
    property real volume: 1
    // Where the picture goes; with showsVideo the player waits for it.
    property bool showsVideo: false
    property Item videoOutput: null
    // Turns true with the first file and stays so.
    property bool used: false

    readonly property var media: backend.item
    readonly property bool playing: media ? media.playing : false
    readonly property bool loaded: media ? media.loaded : false
    readonly property bool hasVideo: media ? media.hasVideo : false
    readonly property real position: media ? media.position : 0
    readonly property real duration: media ? media.duration : 0
    // Frames per second of the video, or 0 when unknown.
    readonly property real frameRate: media ? media.frameRate : 0

    signal playbackChanged()
    signal ready()
    signal durationFound(real durationMs)
    signal failed(string message)

    function play() { if (media) media.play() }
    function pause() { if (media) media.pause() }
    function stop() { if (media) media.stop() }
    function seek(ms) { if (media) media.position = ms }
    function setRate(rate) { if (media && media.playbackRate !== rate) media.playbackRate = rate }

    visible: false
    onSourceChanged: if (source.toString()) used = true
    Component.onCompleted: if (source.toString()) used = true

    Loader {
        id: backend
        active: player.used && (!player.showsVideo || player.videoOutput !== null)
        source: "EditorPlayerMedia.qml"
        onLoaded: player.media.player = player
    }
}
