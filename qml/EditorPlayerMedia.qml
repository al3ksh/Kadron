import QtQuick
import QtMultimedia

// The media player behind an EditorPlayer, which loads it on first use.
MediaPlayer {
    id: media
    property var player: null
    readonly property bool loaded: mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia
    readonly property real frameRate: Number(metaData.value(MediaMetaData.VideoFrameRate)) || 0

    audioOutput: AudioOutput { volume: media.player ? media.player.volume : 0 }
    // The output comes before the source, so the first frame has somewhere to go.
    onPlayerChanged: {
        videoOutput = player.videoOutput
        source = Qt.binding(function() { return media.player.source })
    }
    onPlaybackStateChanged: player.playbackChanged()
    onDurationChanged: function(duration) { player.durationFound(duration) }
    onMediaStatusChanged: if (loaded) player.ready()
    onErrorOccurred: function(error, errorString) { player.failed(errorString) }
}
