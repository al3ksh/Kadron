#pragma once

class QQuickWindow;
class QString;

// The first text Qt lays out makes it open every face of every installed font
// to read its names, on the UI thread: seconds with a few thousand fonts.
// This registers only the families Kadron uses, plus the Windows fonts that
// cover other scripts in file names and captions, and spares the rest.
// Call it after QGuiApplication exists and before any text is shown. Leaves
// Qt's own loading alone when it can't help (other platforms and font
// engines); KADRON_ALL_FONTS turns it off.
void registerKadronFonts();

// Loading the graphics driver is most of what the first window waits for.
// This opens a Direct3D device on another thread while the UI thread is still
// loading QML, so Qt finds the driver ready.
void warmUpGraphics();
// Keeps `window`'s compiled shaders in the cache folder under `name`. Splash
// windows need it: Qt leaves them out of its own shader cache, and removes the
// main window's from disk when one closes. Call it before the window shows.
void keepCompiledShaders(QQuickWindow *window, const QString &name);

// Once `window` is on screen: lets that device go, reads Qt Multimedia's FFmpeg
// libraries from disk on another thread, and then has the window build the
// pages it left out (preloadParts in Main.qml).
void finishStartup(QQuickWindow *window);
