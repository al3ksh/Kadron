import QtQuick
import QtMultimedia

// The preview's picture; PreviewPane loads it with the first file.
VideoOutput {
    id: video
    signal frameShown()
    signal doubleTapped()

    fillMode: VideoOutput.PreserveAspectFit
    TapHandler { onDoubleTapped: video.doubleTapped() }
    Connections {
        target: video.videoSink
        function onVideoFrameChanged() { video.frameShown() }
    }
}
