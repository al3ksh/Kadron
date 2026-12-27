pragma Singleton
import QtCore

// User preferences that outlive the session: appearance and preview volume.
Settings {
    category: "preferences"

    // "dark", "light" or "system" (follows Windows' app mode).
    property string themeMode: "dark"
    property string accent: "#c9f27a"

    // One level for every preview, so nothing starts at full volume.
    property real previewVolume: 0.7
    property bool previewMuted: false

    // The animated intro while the app starts (read by main.cpp at launch).
    property bool startupIntro: true
    // Plays it to the end even when the app is ready sooner.
    property bool fullIntro: false

    // The short tour shown once on first run.
    property bool tutorialDone: false

    // Background checks for Kadron and yt-dlp releases (read by AppUpdater and LocalDownload).
    property bool autoUpdateCheck: true
    // The release whose sidebar card was closed; a newer one shows the card again.
    property string dismissedUpdate: ""

    // Closing the window hides Kadron to the tray instead of quitting.
    property bool closeToTray: true
    property bool trayHintShown: false

    // A Windows notification when an export or download ends in the background.
    property bool notifications: true

    // Projects and media opened lately, newest first: a JSON list of {url, project}.
    property string recentFiles: "[]"

    // Finished downloads, newest first: a JSON list of {file, url, title, time}.
    property string downloadHistory: "[]"
    // The Recent downloads list is folded to its header.
    property bool downloadHistoryFolded: false
    // Convert audio shows fades, loudness, channels and exact times.
    property bool audioMoreOptions: false
    // GIF Studio shows speed, playback and exact times.
    property bool gifMoreOptions: false

    // Tools, Images and Reframe start with the options used last time.
    property bool rememberToolOptions: false

    // Export sheet choices, kept for the next export.
    property string exportPreset: "source"
    property bool exportLoudnorm: false

    // Logo stamped on editor exports, off unless switched on in Settings.
    property bool watermarkEnabled: false
    property string watermarkPath: ""
    property string watermarkCorner: "bottom-right"
    property real watermarkOpacity: 0.8
    property real watermarkSize: 0.15
}
