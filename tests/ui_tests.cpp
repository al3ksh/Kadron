#include "AppCore.h"
#include "LocalImageTools.h"
#include "LocalMediaTools.h"
#include "MediaTools.h"

#include <QMetaMethod>
#include <QMimeData>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(KadronPlugin)
Q_IMPORT_QML_PLUGIN(Kadron_BackendPlugin)

class UiTests final : public QObject
{
    Q_OBJECT
    QTemporaryDir m_settingsDir;

private slots:
    void initTestCase();
    void init();
    void timelineInteractions();
    void toolControls();
    void studioNavigation();
    void toolInputs();
    void updateCard();
    void appearance();
    void intro();
    void tutorial();
    void textOverlayDrag();
    void imagesWorkspace();
    void reframeWorkspace();
    void fileBoardReorder();
    void mainWindow();
    void openWhileLoading_data();
    void openWhileLoading();
    void closeWhileLoading();
};

// Components come from the same Kadron module the app ships; any QML warning
// (unresolved Theme token, binding loop, bad anchor) fails the test.
static std::unique_ptr<QObject> createFromModule(QQmlEngine &engine, const char *type)
{
    QQmlComponent component(&engine);
    component.loadFromModule("Kadron", type);
    if (!component.isReady())
        qWarning("%s", qPrintable(component.errorString()));
    return std::unique_ptr<QObject>(component.create());
}

// Off screen unless asked otherwise: no windows pop up on the desktop, and a
// real mouse moving over them can't break a drag in progress.
static const bool offscreenByDefault = [] {
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    return true;
}();

static QMetaMethod signalOf(QObject *object, const char *name)
{
    const auto index = object->metaObject()->indexOfSignal(name);
    return index < 0 ? QMetaMethod() : object->metaObject()->method(index);
}

static QVariantMap clip(const QString &name, double durationMs, double inMs, double outMs)
{
    return {{"url", QUrl::fromLocalFile("/nonexistent/" + name)}, {"name", name}, {"durationMs", durationMs},
            {"inMs", inMs}, {"outMs", outMs}, {"lengthMs", outMs - inMs}};
}

void UiTests::initTestCase()
{
    // The app runs the Basic style; native styles reject custom control parts.
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    // Prefs persists through Settings; keep test runs out of the real profile.
    QCoreApplication::setOrganizationName(QStringLiteral("KadronTests"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("kadron.test"));
    QCoreApplication::setApplicationName(QStringLiteral("KadronUiTests"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
}

void UiTests::init()
{
    QTest::failOnWarning(QRegularExpression("qrc:|file:|\\bQML\\b"));
}

void UiTests::timelineInteractions()
{
    QQmlEngine engine;
    auto object = createFromModule(engine, "Timeline");
    auto *timeline = qobject_cast<QQuickItem *>(object.get());
    QVERIFY(timeline);
    // Two 4 s clips across 800 px: 0.1 px per ms, clip B starts at x = 400.
    timeline->setWidth(800);
    timeline->setHeight(176);
    timeline->setProperty("clips", QVariantList{clip("a.mp4", 4000, 0, 4000), clip("b.mp4", 4000, 0, 4000)});
    timeline->setProperty("activeIndex", 0);
    timeline->setProperty("playheadMs", 0);

    QQuickWindow window;
    window.setGeometry(50, 50, 800, 176);
    timeline->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(timeline->property("totalMs").toDouble(), 8000.0);

    QSignalSpy scrub(timeline, signalOf(timeline, "scrubRequested(double)"));
    QSignalSpy scrubDone(timeline, signalOf(timeline, "scrubFinished()"));
    QSignalSpy select(timeline, signalOf(timeline, "selectRequested(int)"));
    QSignalSpy trim(timeline, signalOf(timeline, "trimRequested(int,double,double,double)"));
    QSignalSpy move(timeline, signalOf(timeline, "moveRequested(int,int)"));
    QSignalSpy trimPreview(timeline, signalOf(timeline, "trimPreviewRequested(int,double)"));
    QVERIFY(trimPreview.isValid());
    QVERIFY(scrub.isValid() && scrubDone.isValid() && select.isValid() && trim.isValid() && move.isValid());

    // Ruler click scrubs in sequence time.
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(300, 15));
    QVERIFY(scrub.count() > 0);
    QVERIFY(qAbs(scrub.last().first().toDouble() - 3000.0) < 20);
    QVERIFY(scrubDone.count() > 0);

    // Ruler drag keeps scrubbing.
    scrub.clear();
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(300, 15));
    QTest::mouseMove(&window, QPoint(650, 15));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(650, 15));
    QVERIFY(qAbs(scrub.last().first().toDouble() - 6500.0) < 20);

    // Clicking another clip selects it and seeks inside it.
    scrub.clear();
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(500, 100));
    QCOMPARE(select.count(), 1);
    QCOMPARE(select.last().first().toInt(), 1);
    QVERIFY(qAbs(scrub.last().first().toDouble() - 5000.0) < 20);

    // Dragging the trailing edge of clip A trims its out point.
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(395, 100));
    QTest::mouseMove(&window, QPoint(370, 100));
    QTest::mouseMove(&window, QPoint(345, 100));
    QVERIFY(trimPreview.count() > 0);
    QCOMPARE(trim.count(), 0);
    QCOMPARE(timeline->property("trimIndex").toInt(), 0);
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(345, 100));
    // Released, the trim waits for confirmation; Enter applies it.
    QCOMPARE(trim.count(), 0);
    QVERIFY(timeline->property("trimPending").toBool());
    // The pending edge can be grabbed where it now sits and nudged further.
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(345, 100));
    QTest::mouseMove(&window, QPoint(350, 100));
    QTest::mouseMove(&window, QPoint(355, 100));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(355, 100));
    QVERIFY(timeline->property("trimPending").toBool());
    QCOMPARE(trim.count(), 0);
    QTest::keyClick(&window, Qt::Key_Return);
    QCOMPARE(trim.count(), 1);
    QVERIFY(!timeline->property("trimPending").toBool());
    QCOMPARE(timeline->property("trimIndex").toInt(), -1);
    QCOMPARE(trim.last().at(0).toInt(), 0);
    QCOMPARE(trim.last().at(1).toDouble(), 0.0);
    QVERIFY(qAbs(trim.last().at(2).toDouble() - 3600.0) < 20);

    // Escape abandons a trim in progress.
    trim.clear();
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(395, 100));
    QTest::mouseMove(&window, QPoint(370, 100));
    QTest::mouseMove(&window, QPoint(345, 100));
    QTest::keyClick(&window, Qt::Key_Escape);
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(345, 100));
    QCOMPARE(trim.count(), 0);

    // Escape also drops a released trim that waits for confirmation.
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(395, 100));
    QTest::mouseMove(&window, QPoint(370, 100));
    QTest::mouseMove(&window, QPoint(345, 100));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(345, 100));
    QVERIFY(timeline->property("trimPending").toBool());
    QTest::keyClick(&window, Qt::Key_Escape);
    QVERIFY(!timeline->property("trimPending").toBool());
    QCOMPARE(timeline->property("trimIndex").toInt(), -1);
    QCOMPARE(trim.count(), 0);

    // Dragging the leading edge of clip B trims its in point.
    trim.clear();
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(405, 100));
    QTest::mouseMove(&window, QPoint(425, 100));
    QTest::mouseMove(&window, QPoint(455, 100));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(455, 100));
    QTest::keyClick(&window, Qt::Key_Return);
    QCOMPARE(trim.last().at(0).toInt(), 1);
    QVERIFY(qAbs(trim.last().at(1).toDouble() - 500.0) < 20);
    QCOMPARE(trim.last().at(2).toDouble(), 4000.0);

    // Dragging a clip body past its neighbour reorders.
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(200, 100));
    QTest::mouseMove(&window, QPoint(230, 100));
    QTest::mouseMove(&window, QPoint(700, 100));
    QCOMPARE(timeline->property("dragIndex").toInt(), 0);
    QCOMPARE(timeline->property("dropIndex").toInt(), 1);
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(700, 100));
    QCOMPARE(move.count(), 1);
    QCOMPARE(move.last().at(0).toInt(), 0);
    QCOMPARE(move.last().at(1).toInt(), 1);
    QCOMPARE(timeline->property("dragIndex").toInt(), -1);

    // The drawn playhead eases to a new position instead of jumping.
    timeline->setProperty("playheadMs", 4000);
    QVERIFY(timeline->property("shownMs").toDouble() < 4000.0);
    QTRY_VERIFY_WITH_TIMEOUT(qAbs(timeline->property("shownMs").toDouble() - 4000.0) < 1.0, 2000);

    // The playhead flag drags relative to where it was grabbed.
    scrub.clear();
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(410, 10));
    QTest::mouseMove(&window, QPoint(450, 10));
    QTest::mouseMove(&window, QPoint(490, 10));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(490, 10));
    QVERIFY(qAbs(scrub.last().first().toDouble() - 4800.0) < 20);

    // Arrow keys step by a second.
    scrub.clear();
    timeline->forceActiveFocus();
    QTest::keyClick(&window, Qt::Key_Right);
    QVERIFY(qAbs(scrub.last().first().toDouble() - 5000.0) < 1);

    // The audio track sits under the clips: bodies move, edges trim, Delete removes.
    QSignalSpy place(timeline, signalOf(timeline, "audioPlaceRequested(int,double,double,double)"));
    QSignalSpy removeAudio(timeline, signalOf(timeline, "audioRemoveRequested(int)"));
    timeline->setProperty("audioItems", QVariantList{QVariantMap{
        {"url", QUrl("file:///song.wav")}, {"name", "song.wav"}, {"durationMs", 4000}, {"startMs", 1000},
        {"inMs", 0}, {"outMs", 2000}, {"lengthMs", 2000}, {"volume", 0.5}}});
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(200, 127));
    QTest::mouseMove(&window, QPoint(230, 127));
    QTest::mouseMove(&window, QPoint(300, 127));
    QCOMPARE(timeline->property("audioEditIndex").toInt(), 0);
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(300, 127));
    QCOMPARE(place.count(), 1);
    QVERIFY(qAbs(place.last().at(1).toDouble() - 2000.0) < 20);
    QCOMPARE(place.last().at(3).toDouble(), 2000.0);
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(296, 127));
    QTest::mouseMove(&window, QPoint(320, 127));
    QTest::mouseMove(&window, QPoint(346, 127));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(346, 127));
    QCOMPARE(place.count(), 2);
    QCOMPARE(place.last().at(1).toDouble(), 1000.0);
    QVERIFY(qAbs(place.last().at(3).toDouble() - 2500.0) < 20);
    // The dot at the top-left corner drags a fade in.
    QSignalSpy fade(timeline, signalOf(timeline, "audioFadeRequested(int,double,double)"));
    timeline->setProperty("audioIndex", 0);
    QTest::mouseMove(&window, QPoint(107, 112));
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(107, 112));
    QTest::mouseMove(&window, QPoint(130, 112));
    QTest::mouseMove(&window, QPoint(157, 112));
    QCOMPARE(timeline->property("audioFadeIndex").toInt(), 0);
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(157, 112));
    QCOMPARE(fade.count(), 1);
    QVERIFY(qAbs(fade.last().at(1).toDouble() - 500.0) < 20);
    QCOMPARE(fade.last().at(2).toDouble(), 0.0);
    timeline->forceActiveFocus();
    QTest::keyClick(&window, Qt::Key_Delete);
    QCOMPARE(removeAudio.count(), 1);
    QCOMPARE(removeAudio.last().first().toInt(), 0);
    timeline->setProperty("audioIndex", -1);

    // Text track, under the audio: double-click adds, a caption drags along and deletes.
    QSignalSpy addText(timeline, signalOf(timeline, "textAddRequested(double)"));
    QSignalSpy selectText(timeline, signalOf(timeline, "textSelectRequested(int)"));
    QSignalSpy placeText(timeline, signalOf(timeline, "textPlaceRequested(int,double,double)"));
    QSignalSpy removeText(timeline, signalOf(timeline, "textRemoveRequested(int)"));
    QTest::mouseDClick(&window, Qt::LeftButton, {}, QPoint(600, 165));
    QCOMPARE(addText.count(), 1);
    QVERIFY(qAbs(addText.last().first().toDouble() - 6000.0) < 20);
    QVariantMap caption{{"text", "Hi"}, {"startMs", 1000}, {"endMs", 3000}, {"lengthMs", 2000}};
    timeline->setProperty("textItems", QVariantList{caption});
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(200, 165));
    QTest::mouseMove(&window, QPoint(230, 165));
    QTest::mouseMove(&window, QPoint(250, 165));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(250, 165));
    QCOMPARE(selectText.last().first().toInt(), 0);
    QCOMPARE(placeText.count(), 1);
    QVERIFY(qAbs(placeText.last().at(1).toDouble() - 1500.0) < 20);
    QVERIFY(qAbs(placeText.last().at(2).toDouble() - 3500.0) < 20);
    timeline->setProperty("textIndex", 0);
    timeline->forceActiveFocus();
    QTest::keyClick(&window, Qt::Key_Delete);
    QCOMPARE(removeText.count(), 1);
    timeline->setProperty("textIndex", -1);

    // Ctrl + wheel zooms around the pointer.
    QWheelEvent wheel(QPointF(400, 100), window.mapToGlobal(QPointF(400, 100)), {}, QPoint(0, 120),
                      Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&window, &wheel);
    QTRY_VERIFY(qAbs(timeline->property("zoom").toDouble() - 1.25) < 0.001);
}

void UiTests::toolControls()
{
    QQmlEngine engine;
    auto combo = createFromModule(engine, "ToolCombo");
    auto *comboItem = qobject_cast<QQuickItem *>(combo.get());
    QVERIFY(comboItem);
    comboItem->setWidth(240);
    comboItem->setProperty("model", QStringList{"MP4", "WebM", "GIF"});
    QCOMPARE(comboItem->property("currentText").toString(), QString("MP4"));

    auto check = createFromModule(engine, "ToolCheck");
    auto *checkItem = qobject_cast<QQuickItem *>(check.get());
    QVERIFY(checkItem);
    checkItem->setY(70);
    checkItem->setWidth(240);
    checkItem->setProperty("text", "Remove audio");

    QQuickWindow window;
    window.setGeometry(50, 50, 260, 200);
    comboItem->setParentItem(window.contentItem());
    checkItem->setParentItem(window.contentItem());
    window.show();
    QTest::qWait(100);

    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(20, 18));
    QVERIFY(comboItem->property("popup").value<QObject *>()->property("visible").toBool());
    QTest::keyClick(&window, Qt::Key_Escape);
    // Let the list fade out before clicking what it covered.
    QTest::qWait(250);
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(20, 92));
    QVERIFY(checkItem->property("checked").toBool());

    comboItem->setProperty("textRole", "label");
    comboItem->setProperty("valueRole", "value");
    comboItem->setProperty("model", QVariantList{
        QVariantMap{{"label", "Merge PDFs"}, {"value", "merge"}},
        QVariantMap{{"label", "Rotate pages"}, {"value", "rotate"}}
    });
    comboItem->setProperty("currentIndex", 1);
    QCOMPARE(comboItem->property("currentText").toString(), QString("Rotate pages"));
    QCOMPARE(comboItem->property("currentValue").toString(), QString("rotate"));
}

void UiTests::studioNavigation()
{
    QQmlEngine engine;
    auto object = createFromModule(engine, "NavItem");
    auto *item = qobject_cast<QQuickItem *>(object.get());
    QVERIFY(item);
    item->setWidth(172);
    item->setHeight(43);
    item->setProperty("title", "GIF Studio");
    item->setProperty("iconName", "gif");
    item->setProperty("active", true);

    QQuickWindow window;
    window.setGeometry(50, 50, 172, 43);
    item->setParentItem(window.contentItem());
    window.show();
    QTest::qWait(100);

    const auto method = item->metaObject()->method(item->metaObject()->indexOfSignal("clicked()"));
    QVERIFY(method.isValid());
    QSignalSpy clicked(item, method);
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(80, 20));
    QCOMPARE(clicked.count(), 1);
    item->forceActiveFocus();
    QTest::keyClick(&window, Qt::Key_Return);
    QCOMPARE(clicked.count(), 2);

    auto progress = createFromModule(engine, "StudioProgress");
    QVERIFY(progress);
    progress->setProperty("value", 0.5);
    QCOMPARE(progress->property("value").toDouble(), 0.5);
}

void UiTests::toolInputs()
{
    QQmlEngine engine;
    auto stripObject = createFromModule(engine, "RangeStrip");
    auto *strip = qobject_cast<QQuickItem *>(stripObject.get());
    QVERIFY(strip);
    // 10 s across 500 px: 50 px per second; range 2 s – 6 s.
    strip->setWidth(500);
    strip->setHeight(72);
    strip->setProperty("durationMs", 10000);
    strip->setProperty("startMs", 2000);
    strip->setProperty("endMs", 6000);

    auto zoneObject = createFromModule(engine, "DropZone");
    auto *zone = qobject_cast<QQuickItem *>(zoneObject.get());
    QVERIFY(zone);
    zone->setY(100);
    zone->setWidth(500);
    zone->setHeight(200);

    QQuickWindow window;
    window.setGeometry(50, 50, 500, 300);
    strip->setParentItem(window.contentItem());
    zone->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QSignalSpy range(strip, signalOf(strip, "rangeRequested(double,double)"));
    QSignalSpy seek(strip, signalOf(strip, "seekRequested(double)"));
    QVERIFY(range.isValid() && seek.isValid());

    // Start handle sits at x = 100.
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(100, 45));
    QTest::mouseMove(&window, QPoint(120, 45));
    QTest::mouseMove(&window, QPoint(150, 45));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(150, 45));
    QVERIFY(range.count() > 0);
    QVERIFY(qAbs(range.last().at(0).toDouble() - 3000.0) < 50);
    QCOMPARE(range.last().at(1).toDouble(), 6000.0);

    // Dragging inside the range moves both ends.
    range.clear();
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(200, 45));
    QTest::mouseMove(&window, QPoint(220, 45));
    QTest::mouseMove(&window, QPoint(250, 45));
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(250, 45));
    QVERIFY(qAbs(range.last().at(0).toDouble() - 3000.0) < 50);
    QVERIFY(qAbs(range.last().at(1).toDouble() - 7000.0) < 50);

    // Clicking outside the range seeks.
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(450, 45));
    QVERIFY(seek.count() > 0);
    QVERIFY(qAbs(seek.last().first().toDouble() - 9000.0) < 50);

    QSignalSpy browse(zone, signalOf(zone, "browseRequested()"));
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(250, 200));
    QCOMPARE(browse.count(), 1);

    // The playhead pin under the lane can be grabbed and dragged (y 48–72).
    strip->setProperty("positionMs", 5000);
    seek.clear();
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(254, 62));
    QVERIFY(strip->property("scrubbing").toBool());
    QTest::mouseMove(&window, QPoint(280, 62));
    QTest::mouseMove(&window, QPoint(304, 62));
    QVERIFY(qAbs(strip->property("shownMs").toDouble() - 6000.0) < 50);
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(304, 62));
    QVERIFY(seek.count() > 0);
    QVERIFY(qAbs(seek.last().first().toDouble() - 6000.0) < 50);
    QVERIFY(!strip->property("scrubbing").toBool());

    // Waveform mode (the audio trimmer): frames give way to the waveform, and
    // long files label handles in minutes.
    QVERIFY(!strip->property("waveMode").toBool());
    strip->setProperty("waveLoading", true);
    QVERIFY(strip->property("waveMode").toBool());
    strip->setProperty("durationMs", 125000);
    QVariant label;
    QVERIFY(QMetaObject::invokeMethod(strip, "label", Q_RETURN_ARG(QVariant, label), Q_ARG(QVariant, 83500)));
    QCOMPARE(label.toString(), QStringLiteral("1:23.5"));
}

void UiTests::updateCard()
{
    QQmlEngine engine;
    // Stand-in with AppUpdater's properties, so no network is involved.
    QQmlComponent fakeComponent(&engine);
    fakeComponent.setData(R"(import QtQuick
QtObject {
    property bool updateAvailable: true
    property bool canInstall: true
    property bool checking: false
    property bool downloading: false
    property bool ready: false
    property real progress: 0
    property string latestVersion: "0.2.0"
    property string currentVersion: "0.1.0"
    property string statusText: "Kadron 0.2.0 is available"
    property url releaseUrl: "https://example.org/releases"
    property int installs: 0
    property int restarts: 0
    signal changed()
    function install() { installs++ }
    function restartToUpdate() { restarts++ }
    function check() {}
})", QUrl("qrc:/fake-updater.qml"));
    std::unique_ptr<QObject> updater(fakeComponent.create());
    QVERIFY(updater);
    auto *prefs = engine.singletonInstance<QObject *>("Kadron", "Prefs");
    QVERIFY(prefs);
    prefs->setProperty("dismissedUpdate", QString());

    auto object = createFromModule(engine, "UpdateCard");
    auto *card = qobject_cast<QQuickItem *>(object.get());
    QVERIFY(card);
    card->setWidth(164);
    card->setProperty("updater", QVariant::fromValue(updater.get()));
    QVERIFY(card->property("offering").toBool());

    QQuickWindow window;
    window.setGeometry(50, 50, 188, 260);
    card->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(700);

    auto *button = card->findChild<QQuickItem *>("updateButton");
    QVERIFY(button && button->isVisible());
    QCOMPARE(button->property("text").toString(), QString("Update"));
    const auto center = [button] { return button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint(); };
    QTest::mouseClick(&window, Qt::LeftButton, {}, center());
    QCOMPARE(updater->property("installs").toInt(), 1);

    // While downloading the button gives way to progress.
    updater->setProperty("downloading", true);
    updater->setProperty("progress", 0.42);
    QVERIFY(!button->isVisible());
    updater->setProperty("downloading", false);

    // A verified download restarts into the installer.
    updater->setProperty("ready", true);
    QCOMPARE(button->property("text").toString(), QString("Restart to update"));
    QSignalSpy restart(card, signalOf(card, "restartRequested()"));
    QVERIFY(restart.isValid());
    QTest::qWait(50);
    QTest::mouseClick(&window, Qt::LeftButton, {}, center());
    QCOMPARE(updater->property("restarts").toInt(), 1);
    QCOMPARE(restart.count(), 1);

    // Portable copies are sent to the release page instead.
    updater->setProperty("ready", false);
    updater->setProperty("canInstall", false);
    QCOMPARE(button->property("text").toString(), QString("Open release"));

    // A short sidebar gets one row that does the same.
    updater->setProperty("canInstall", true);
    card->setProperty("compact", true);
    QTest::qWait(700);
    auto *compactRow = card->findChild<QQuickItem *>("updateCompact");
    QVERIFY(compactRow && compactRow->isVisible() && !button->isVisible());
    QVERIFY(card->height() < card->property("fullHeight").toReal());
    QTest::mouseClick(&window, Qt::LeftButton, {}, compactRow->mapToScene(QPointF(compactRow->width() / 2, compactRow->height() / 2)).toPoint());
    QCOMPARE(updater->property("installs").toInt(), 2);
    card->setProperty("compact", false);
    QTest::qWait(700);

    // The cross hides the card until a newer release comes out.
    auto *cross = card->findChild<QQuickItem *>("updateClose");
    QVERIFY(cross && cross->isVisible());
    QTest::mouseClick(&window, Qt::LeftButton, {}, cross->mapToScene(QPointF(cross->width() / 2, cross->height() / 2)).toPoint());
    QVERIFY(!card->property("offering").toBool());
    QCOMPARE(prefs->property("dismissedUpdate").toString(), QString("0.2.0"));
    updater->setProperty("latestVersion", "0.3.0");
    QVERIFY(card->property("offering").toBool());
    prefs->setProperty("dismissedUpdate", QString());

    // No update: the card folds away.
    updater->setProperty("updateAvailable", false);
    QVERIFY(!card->property("offering").toBool());
}

void UiTests::appearance()
{
    QQmlEngine engine;
    auto *prefs = engine.singletonInstance<QObject *>("Kadron", "Prefs");
    auto *theme = engine.singletonInstance<QObject *>("Kadron", "Theme");
    QVERIFY(prefs);
    QVERIFY(theme);
    prefs->setProperty("themeMode", "dark");
    prefs->setProperty("accent", "#c9f27a");
    QVERIFY(theme->property("dark").toBool());
    QCOMPARE(theme->property("window").value<QColor>(), QColor("#101317"));
    QCOMPARE(theme->property("accent").value<QColor>(), QColor("#c9f27a"));

    // Light surfaces, and the pale default accent deepened to stay readable.
    prefs->setProperty("themeMode", "light");
    QVERIFY(!theme->property("dark").toBool());
    QCOMPARE(theme->property("window").value<QColor>(), QColor("#eef1ec"));
    QVERIFY(theme->property("accent").value<QColor>().lightnessF() < QColor("#c9f27a").lightnessF());

    // A custom accent flows into the derived shades.
    prefs->setProperty("themeMode", "dark");
    prefs->setProperty("accent", "#7cc4ff");
    QCOMPARE(theme->property("accent").value<QColor>(), QColor("#7cc4ff"));
    const auto wash = theme->property("accentWash").value<QColor>();
    QVERIFY(wash.blue() > wash.red());

    // One remembered preview level; mute silences without losing it.
    auto object = createFromModule(engine, "VolumeControl");
    QVERIFY(object);
    prefs->setProperty("previewVolume", 0.4);
    prefs->setProperty("previewMuted", false);
    QCOMPARE(object->property("effectiveVolume").toDouble(), 0.4);
    prefs->setProperty("previewMuted", true);
    QCOMPARE(object->property("effectiveVolume").toDouble(), 0.0);
    QCOMPARE(prefs->property("previewVolume").toDouble(), 0.4);

    prefs->setProperty("previewMuted", false);
    prefs->setProperty("accent", "#c9f27a");
}

void UiTests::intro()
{
    QQmlEngine engine;
    auto intro = createFromModule(engine, "Intro");
    QVERIFY(intro);
    QVERIFY(engine.singletonInstance<QObject *>("Kadron", "Prefs")->property("startupIntro").toBool());

    // A skip before the app has loaded waits for it; then the intro leaves.
    QMetaObject::invokeMethod(intro.get(), "skip");
    QVERIFY(intro->property("skipped").toBool());
    QVERIFY(!intro->property("leaving").toBool());
    intro->setProperty("appReady", true);
    QVERIFY(intro->property("leaving").toBool());

    // A ready app never waits for the animation to play out.
    auto unskipped = createFromModule(engine, "Intro");
    QVERIFY(unskipped);
    QVERIFY(!unskipped->property("leaving").toBool());
    unskipped->setProperty("appReady", true);
    QVERIFY(unskipped->property("leaving").toBool());

    // Unless it is set to play out; a click or key still skips it.
    auto *prefs = engine.singletonInstance<QObject *>("Kadron", "Prefs");
    prefs->setProperty("fullIntro", true);
    const auto restore = qScopeGuard([prefs] { prefs->setProperty("fullIntro", false); });
    auto full = createFromModule(engine, "Intro");
    QVERIFY(full);
    full->setProperty("appReady", true);
    QVERIFY(!full->property("leaving").toBool());
    QMetaObject::invokeMethod(full.get(), "skip");
    QVERIFY(full->property("leaving").toBool());
    auto played = createFromModule(engine, "Intro");
    QVERIFY(played);
    qobject_cast<QQuickWindow *>(played.get())->show();
    played->setProperty("appReady", true);
    QTRY_VERIFY_WITH_TIMEOUT(played->property("leaving").toBool(), 6000);
    QVERIFY(played->property("played").toBool());
}

void UiTests::tutorial()
{
    QQmlEngine engine;
    auto *prefs = engine.singletonInstance<QObject *>("Kadron", "Prefs");
    QVERIFY(prefs);
    prefs->setProperty("tutorialDone", false);
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nimport Kadron\nItem {\n width: 900; height: 600\n"
                      " property alias tour: tour\n property int page: -1\n"
                      " Tutorial { id: tour; onPageRequested: function(p) { parent.page = p } }\n}", QUrl());
    std::unique_ptr<QObject> root(component.create());
    auto *item = qobject_cast<QQuickItem *>(root.get());
    QVERIFY(item);
    QQuickWindow window;
    window.setGeometry(50, 50, 900, 600);
    item->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *tour = root->property("tour").value<QObject *>();
    QVERIFY(tour);
    QMetaObject::invokeMethod(tour, "start");
    QTRY_VERIFY(tour->property("visible").toBool());
    QCOMPARE(tour->property("step").toInt(), 0);
    QCOMPARE(root->property("page").toInt(), 0);

    // Each step shows its page behind the card; the last one closes the tour for good.
    const auto count = tour->property("steps").toList().size();
    QVERIFY(count >= 3);
    for (int i = 1; i < count; ++i) {
        tour->setProperty("step", i);
        if (i == 2) QCOMPARE(root->property("page").toInt(), 1);
    }
    QVERIFY(!prefs->property("tutorialDone").toBool());
    QMetaObject::invokeMethod(tour, "finish");
    QVERIFY(prefs->property("tutorialDone").toBool());
    QTRY_VERIFY(!tour->property("visible").toBool());
    prefs->setProperty("tutorialDone", false);
}

void UiTests::textOverlayDrag()
{
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nimport Kadron\nTextOverlayLayer {\n width: 400; height: 200\n"
                      " property real movedX: -1\n property real movedY: -1\n property int pickedIndex: -1\n"
                      " onPicked: function(i) { pickedIndex = i }\n"
                      " onMoved: function(i, x, y) { movedX = x; movedY = y }\n"
                      " property string editedText: \"\"\n onEdited: function(i, text) { editedText = text }\n"
                      // Like the editor's J/K/L keys, which must not eat letters being typed.
                      " property bool shortcutFired: false\n Shortcut { sequence: \"J\"; onActivated: shortcutFired = true }\n}", QUrl());
    std::unique_ptr<QObject> root(component.create());
    auto *layer = qobject_cast<QQuickItem *>(root.get());
    QVERIFY2(layer, qPrintable(component.errorString()));
    layer->setProperty("texts", QVariantList{QVariantMap{{"text", "Drag me"}, {"startMs", 0}, {"endMs", 5000},
        {"x", 0.5}, {"y", 0.5}, {"size", 0.1}, {"color", "#ffffff"}, {"font", "sans"}, {"style", "box"}}});
    layer->setProperty("timeMs", 1000);
    QQuickWindow window;
    window.setGeometry(50, 50, 400, 200);
    layer->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // Dragging the text 100 px right and 40 px up is reported once, on release.
    QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(200, 100));
    QCOMPARE(root->property("pickedIndex").toInt(), 0);
    for (int step = 1; step <= 10; ++step)
        QTest::mouseMove(&window, QPoint(200 + step * 10, 100 - step * 4));
    QCOMPARE(root->property("movedX").toDouble(), -1.0);
    QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(300, 60));
    QVERIFY(qAbs(root->property("movedX").toDouble() - 0.75) < 0.01);
    QVERIFY(qAbs(root->property("movedY").toDouble() - 0.3) < 0.01);

    // A double-click types over the text in place; Enter keeps it.
    window.requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QTest::mouseDClick(&window, Qt::LeftButton, {}, QPoint(200, 100));
    QTRY_COMPARE(layer->property("editingIndex").toInt(), 0);
    QTest::keyClick(&window, 'H');
    QTest::keyClick(&window, 'j');
    QTest::keyClick(&window, 'i');
    QTest::keyClick(&window, Qt::Key_Return);
    QCOMPARE(layer->property("editingIndex").toInt(), -1);
    QCOMPARE(root->property("editedText").toString(), QString("Hji"));
    QVERIFY(!root->property("shortcutFired").toBool());
    // Esc goes back without a change.
    root->setProperty("editedText", QString());
    QMetaObject::invokeMethod(layer, "edit", Q_ARG(QVariant, 0));
    QTRY_COMPARE(layer->property("editingIndex").toInt(), 0);
    QTest::keyClick(&window, 'x');
    QTest::keyClick(&window, Qt::Key_Escape);
    QCOMPARE(layer->property("editingIndex").toInt(), -1);
    QVERIFY(root->property("editedText").toString().isEmpty());
    // A click on the empty picture lets go of the selected text.
    layer->setProperty("selectedIndex", 0);
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(20, 20));
    QCOMPARE(root->property("pickedIndex").toInt(), -1);
}

void UiTests::imagesWorkspace()
{
    LocalImageTools tools;
    if (!tools.available()) QSKIP("FFmpeg is not installed");
    QTemporaryDir directory;
    const auto photo = directory.filePath("photo.jpg");
    QProcess generator;
    generator.start(ffmpegExecutable(), {"-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "testsrc2=size=1200x800",
                                         "-frames:v", "1", photo});
    QVERIFY(generator.waitForFinished(30000));
    QFile notes(directory.filePath("notes.txt"));
    QVERIFY(notes.open(QIODevice::WriteOnly));
    notes.close();

    QQmlEngine engine;
    AppCore::instance()->localImages = &tools;
    const auto release = qScopeGuard([] { AppCore::instance()->localImages = nullptr; });
    auto page = createFromModule(engine, "ImagesWorkspace");
    QVERIFY(page);

    // Only images are taken, and each once.
    QVariant added;
    const QVariantList files{QUrl::fromLocalFile(photo), QUrl::fromLocalFile(notes.fileName()), QUrl::fromLocalFile(photo)};
    QMetaObject::invokeMethod(page.get(), "addFiles", Q_RETURN_ARG(QVariant, added), Q_ARG(QVariant, QVariant(files)));
    QCOMPARE(added.toInt(), 1);
    QCOMPARE(page->property("selected").toInt(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(tools.infos().contains(QUrl::fromLocalFile(photo).toString()), 30000);

    // The selected entry of the page's ListModel, as a plain map.
    const auto crop = [&page] {
        QVariantMap map;
        if (const auto *item = page->property("current").value<QObject *>())
            for (const auto &name : {"rotate", "aspect", "cropX", "cropY", "cropW", "cropH"})
                map.insert(name, item->property(name));
        return map;
    };
    // 1:1 on a 3:2 image keeps the full height, centred.
    QMetaObject::invokeMethod(page.get(), "setAspect", Q_ARG(QVariant, "1:1"));
    QVERIFY(qAbs(crop().value("cropW").toDouble() - 800.0 / 1200.0) < 1e-6);
    QVERIFY(qAbs(crop().value("cropH").toDouble() - 1.0) < 1e-6);
    QVERIFY(qAbs(crop().value("cropX").toDouble() - (1 - 800.0 / 1200.0) / 2) < 1e-6);
    // A quarter turn makes it portrait; the square is fitted again.
    QMetaObject::invokeMethod(page.get(), "rotateBy", Q_ARG(QVariant, 90));
    QCOMPARE(crop().value("rotate").toInt(), 90);
    QVERIFY(qAbs(crop().value("cropW").toDouble() - 1.0) < 1e-6);
    QVERIFY(qAbs(crop().value("cropH").toDouble() - 800.0 / 1200.0) < 1e-6);

    // The job carries the shared output settings and this image's edits.
    page->setProperty("format", "webp");
    page->setProperty("quality", 70);
    QVariant job;
    QMetaObject::invokeMethod(page.get(), "job", Q_RETURN_ARG(QVariant, job), Q_ARG(QVariant, page->property("current")));
    const auto map = job.value<QJSValue>().toVariant().toMap();
    QCOMPARE(map.value("format").toString(), QStringLiteral("webp"));
    QCOMPARE(map.value("quality").toInt(), 70);
    QCOMPARE(map.value("rotate").toInt(), 90);
    QCOMPARE(map.value("resize").toString(), QStringLiteral("none"));

    QMetaObject::invokeMethod(page.get(), "resetEdits");
    QCOMPARE(crop().value("rotate").toInt(), 0);
    QCOMPARE(crop().value("aspect").toString(), QStringLiteral("free"));
    QMetaObject::invokeMethod(page.get(), "clearAll");
    QCOMPARE(page->property("selected").toInt(), -1);
}

// The app behind the main window, as main.cpp sets it up.
struct AppBackend {
    EditorProject project;
    ExportController exporter;
    ThumbnailStrip thumbnails;
    ToolsClient toolsClient;
    LocalMediaTools localTools, localReframe;
    LocalDownload localDownload;
    LocalPdfTools localPdf;
    LocalQr localQr;
    LocalImageTools localImages;
    AppUpdater appUpdater;
    ShellIntegration shellIntegration;
    TrayIcon trayIcon;
    TaskbarProgress taskbar;

    AppBackend()
    {
        // No tray icon, jump list or tour from a test.
        qputenv("KADRON_SCREENSHOT", "1");
        connect(true);
    }
    ~AppBackend()
    {
        connect(false);
        qunsetenv("KADRON_SCREENSHOT");
    }
    void connect(bool on)
    {
        auto *core = AppCore::instance();
        core->editorProject = on ? &project : nullptr;
        core->exporter = on ? &exporter : nullptr;
        core->thumbnails = on ? &thumbnails : nullptr;
        core->toolsClient = on ? &toolsClient : nullptr;
        core->localTools = on ? &localTools : nullptr;
        core->localReframe = on ? &localReframe : nullptr;
        core->localDownload = on ? &localDownload : nullptr;
        core->localPdf = on ? &localPdf : nullptr;
        core->localQr = on ? &localQr : nullptr;
        core->localImages = on ? &localImages : nullptr;
        core->appUpdater = on ? &appUpdater : nullptr;
        core->shellIntegration = on ? &shellIntegration : nullptr;
        core->trayIcon = on ? &trayIcon : nullptr;
        core->taskbar = on ? &taskbar : nullptr;
    }
    void prepare(QQmlEngine &engine)
    {
        engine.addImageProvider(QStringLiteral("qr"), new QrImageProvider(&localQr));
        auto *prefs = engine.singletonInstance<QObject *>("Kadron", "Prefs");
        prefs->setProperty("tutorialDone", true);
        prefs->setProperty("closeToTray", false);
    }
};

// The window as main.cpp builds it: pages, dialogs and the player stay out of
// the first load and work the moment they are asked for.
void UiTests::mainWindow()
{
    AppBackend app;
    auto &project = app.project;
    auto &exporter = app.exporter;
    QQmlEngine engine;
    app.prepare(engine);
    auto object = createFromModule(engine, "Main");
    auto *window = qobject_cast<QQuickWindow *>(object.get());
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    const char *parts[] = {"toolsArea", "imagesArea", "reframeArea", "settingsDialog", "commandPalette", "exportSheet",
                           "tutorial", "quitDialog", "closeDialog", "markerNameDialog", "recoveryDialog"};
    for (const char *name : parts)
        QVERIFY2(!window->findChild<QObject *>(name), name);
    auto *player = window->findChild<QObject *>("editorPlayer");
    QVERIFY(player);
    QVERIFY(!player->property("used").toBool());

    // Going to a page builds it on the spot, wired to the window.
    window->setProperty("workspace", 3);
    auto *tools = window->findChild<QQuickItem *>("toolsArea");
    QVERIFY(tools);
    QVERIFY(tools->isVisible());
    QCOMPARE(tools->property("section").toInt(), 3);
    QTRY_VERIFY(tools->width() > 600);
    window->setProperty("workspace", 10);
    QVERIFY(window->findChild<QQuickItem *>("imagesArea"));
    QVERIFY(!tools->isVisible());
    window->setProperty("workspace", 0);

    // A dialog opens over the window; Main sees it.
    QTest::keyClick(window, Qt::Key_Comma, Qt::ControlModifier);
    auto *settings = window->findChild<QObject *>("settingsDialog");
    QVERIFY(settings);
    QTRY_VERIFY(settings->property("opened").toBool());
    QVERIFY(window->property("dialogOpen").toBool());
    QVERIFY(settings->property("width").toDouble() > 600);
    QMetaObject::invokeMethod(settings, "close");
    QTRY_VERIFY(!window->property("dialogOpen").toBool());

    // The rest follows in the background.
    QMetaObject::invokeMethod(window, "preloadParts");
    for (const char *name : parts)
        QTRY_VERIFY2_WITH_TIMEOUT(window->findChild<QObject *>(name), name, 20000);

    // The first file brings the player: it loads, seeks, plays and lets go.
    if (!exporter.available())
        QSKIP("FFmpeg is not installed");
    QTemporaryDir directory;
    const auto video = directory.filePath("clip.mp4");
    QProcess generator;
    generator.start(ffmpegExecutable(), {"-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "testsrc2=size=320x180:rate=25:duration=3",
                                         "-pix_fmt", "yuv420p", video});
    QVERIFY(generator.waitForFinished(30000));
    QVERIFY(project.importMedia(QUrl::fromLocalFile(video)));
    QVERIFY(player->property("used").toBool());
    QTRY_VERIFY_WITH_TIMEOUT(player->property("loaded").toBool(), 20000);
    QTRY_VERIFY_WITH_TIMEOUT(player->property("hasVideo").toBool(), 5000);
    QTRY_VERIFY(qAbs(project.property("durationMs").toDouble() - 3000) < 100);
    QCOMPARE(window->property("frameRate").toDouble(), 25.0);
    QMetaObject::invokeMethod(window, "seekSequence", Q_ARG(QVariant, 1500));
    QTRY_VERIFY(qAbs(player->property("position").toDouble() - 1500) < 60);
    QMetaObject::invokeMethod(window, "togglePlayback");
    QTRY_VERIFY(player->property("playing").toBool());
    QVERIFY(window->property("previewPlaying").toBool());
    QTRY_VERIFY(player->property("position").toDouble() > 1700);
    QMetaObject::invokeMethod(window, "togglePlayback");
    QTRY_VERIFY(!player->property("playing").toBool());
    QMetaObject::invokeMethod(window, "applyClose");
    QTRY_VERIFY(!player->property("hasVideo").toBool());
    window->setProperty("forceClose", true);
}

// Files and tools can arrive (command line, Explorer, a drop) before the page
// they are for has loaded, or while it is loading in the background.
void UiTests::openWhileLoading_data()
{
    QTest::addColumn<bool>("loading");
    QTest::addColumn<QString>("how");
    for (const bool loading : {false, true})
        for (const char *how : {"audio", "compress", "gif", "pdf", "images-to-pdf", "images", "reframe", "edit", "project", "tool only", "drop"})
            QTest::addRow("%s, %s", how, loading ? "while loading" : "before loading") << loading << QString::fromLatin1(how);
}

void UiTests::openWhileLoading()
{
    QFETCH(bool, loading);
    QFETCH(QString, how);
    QTemporaryDir directory;
    // Nothing here has to decode; what counts is that the page has the file.
    const auto touch = [&directory](const QString &name, const QByteArray &content = "x") {
        QFile file(directory.filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(content) > 0 ? QUrl::fromLocalFile(file.fileName()) : QUrl();
    };
    const auto video = touch("clip.mp4"), pdf = touch("paper.pdf");
    QImage picture(8, 8, QImage::Format_RGB32);
    picture.fill(Qt::red);
    const auto image = QUrl::fromLocalFile(directory.filePath("a.png"));
    QVERIFY(picture.save(image.toLocalFile()));
    const auto kadr = touch("p.kadr", R"({"version":5,"clips":[{"media":"clip.mp4","durationMs":4000,"inMs":0,"outMs":4000}],"activeIndex":0})");

    AppBackend app;
    QQmlEngine engine;
    app.prepare(engine);
    auto object = createFromModule(engine, "Main");
    auto *window = qobject_cast<QQuickWindow *>(object.get());
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    const auto openWith = [window](const QString &tool, const QVariantList &urls) {
        return QMetaObject::invokeMethod(window, "openWith", Q_ARG(QVariant, tool), Q_ARG(QVariant, QVariant(urls)));
    };
    if (loading) {
        // Stop in the middle of the background load of the first page.
        QMetaObject::invokeMethod(window, "preloadParts");
        const auto parts = window->property("lazyParts").value<QVariantList>();
        QVERIFY(!parts.isEmpty());
        QTRY_VERIFY(parts.first().value<QObject *>()->property("active").toBool());
    }

    const auto page = [window](const char *name) { return window->findChild<QObject *>(name); };
    if (how == "audio" || how == "compress" || how == "gif") {
        QVERIFY(openWith(how, {video}));
        QVERIFY(page("toolsArea"));
        QCOMPARE(page("toolsArea")->property("section").toInt(), how == "audio" ? 2 : how == "compress" ? 3 : 4);
        QCOMPARE(page("toolsArea")->property("sourceUrl").toUrl(), video);
    } else if (how == "pdf") {
        QVERIFY(openWith(how, {pdf, pdf}));
        QVERIFY(page("toolsArea"));
        QCOMPARE(page("toolsArea")->property("section").toInt(), 5);
        QCOMPARE(page("toolsArea")->property("pdfMode").toString(), QStringLiteral("merge"));
        QVERIFY(!page("toolsArea")->property("pdfFiles").toList().isEmpty());
    } else if (how == "images-to-pdf") {
        QVERIFY(openWith(how, {image}));
        QVERIFY(page("toolsArea"));
        QCOMPARE(page("toolsArea")->property("pdfMode").toString(), how);
        QCOMPARE(page("toolsArea")->property("pdfFiles").toList().size(), 1);
    } else if (how == "images") {
        QVERIFY(openWith(how, {image}));
        QVERIFY(page("imagesArea"));
        QCOMPARE(page("imagesArea")->property("selected").toInt(), 0);
    } else if (how == "reframe") {
        QVERIFY(openWith(how, {video}));
        QVERIFY(page("reframeArea"));
        QCOMPARE(page("reframeArea")->property("sourceUrl").toUrl(), video);
    } else if (how == "edit" || how == "project") {
        QVERIFY(openWith(how, {how == "edit" ? video : kadr}));
        QCOMPARE(app.project.mediaUrl(), video);
        QCOMPARE(page("editorPlayer")->property("source").toUrl(), video);
    } else if (how == "tool only") {
        QVERIFY(openWith("reframe", {}));
        QCOMPARE(window->property("workspace").toInt(), 11);
        QVERIFY(page("reframeArea"));
        QVERIFY(qobject_cast<QQuickItem *>(page("reframeArea"))->isVisible());
    } else {
        QMimeData data;
        data.setUrls({video});
        const QPoint at(window->width() / 2, window->height() / 3);
        QDragEnterEvent enter(QPointF(at), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(at, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &drop);
        QTRY_COMPARE(app.project.mediaUrl(), video);
        // And onto a page that has just come up.
        window->setProperty("workspace", 11);
        QTRY_VERIFY(qobject_cast<QQuickItem *>(page("reframeArea"))->width() > 600);
        QDragEnterEvent enterPage(QPointF(at), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &enterPage);
        QDropEvent dropPage(at, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &dropPage);
        QTRY_COMPARE(page("reframeArea")->property("sourceUrl").toUrl(), video);
    }
    // The rest still loads behind it.
    QMetaObject::invokeMethod(window, "preloadParts");
    QTRY_VERIFY_WITH_TIMEOUT(page("recoveryDialog"), 20000);
    window->setProperty("forceClose", true);
}

void UiTests::closeWhileLoading()
{
    // Unsaved work still asks, with the question not loaded yet; discarding it closes.
    QTemporaryDir directory;
    QFile clip(directory.filePath("clip.mp4"));
    QVERIFY(clip.open(QIODevice::WriteOnly) && clip.write("x") > 0);
    clip.close();
    AppBackend app;
    QQmlEngine engine;
    app.prepare(engine);
    auto object = createFromModule(engine, "Main");
    auto *window = qobject_cast<QQuickWindow *>(object.get());
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QVERIFY(app.project.importMedia(QUrl::fromLocalFile(clip.fileName())));
    QMetaObject::invokeMethod(window, "preloadParts");
    window->close();
    auto *question = window->findChild<QObject *>("quitDialog");
    QVERIFY(question);
    QTRY_VERIFY(question->property("opened").toBool());
    QVERIFY(window->isVisible());
    QMetaObject::invokeMethod(window, "fadeAndClose");
    QTRY_VERIFY(!window->isVisible());
}

QTEST_MAIN(UiTests)
void UiTests::reframeWorkspace()
{
    LocalMediaTools tools;
    QQmlEngine engine;
    AppCore::instance()->localReframe = &tools;
    const auto release = qScopeGuard([] { AppCore::instance()->localReframe = nullptr; });
    auto page = createFromModule(engine, "ReframeWorkspace");
    QVERIFY(page);
    const auto call = [&page](const char *method, QVariantList args) {
        QVariant result;
        switch (args.size()) {
        case 1: QMetaObject::invokeMethod(page.get(), method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, args.at(0))); break;
        default: QMetaObject::invokeMethod(page.get(), method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, args.at(0)), Q_ARG(QVariant, args.at(1))); break;
        }
        return result.toPointF();
    };
    // Without a video the picture counts as 16:9, so a 9:16 frame is 0.316 of its width.
    QCOMPARE(page->property("outputSize").toSize(), QSize(1080, 1920));
    QVERIFY(qAbs(call("clampCenter", { 0.0, 0.5 }).x() - 0.158203) < 0.001);

    const QVariantList keys { QVariantMap { { "t", 0.0 }, { "x", 0.2 }, { "y", 0.5 } },
                              QVariantMap { { "t", 2.0 }, { "x", 0.8 }, { "y", 0.5 } } };
    page->setProperty("keyframes", keys);
    QVERIFY(qAbs(call("centerAt", { -1.0 }).x() - 0.2) < 1e-6);
    QVERIFY(qAbs(call("centerAt", { 1.0 }).x() - 0.5) < 1e-6);
    // Smoothstep: a quarter of the way in time is 15.6% of the way across.
    QVERIFY(qAbs(call("centerAt", { 0.5 }).x() - (0.2 + 0.6 * 0.15625)) < 1e-6);
    QVERIFY(qAbs(call("centerAt", { 9.0 }).x() - 0.8) < 1e-6);

    // Moving the frame at 0:00 updates that keyframe instead of adding one.
    QMetaObject::invokeMethod(page.get(), "placeFrame", Q_ARG(QVariant, 0.4), Q_ARG(QVariant, 0.5));
    const auto updated = page->property("keyframes").toList();
    QCOMPARE(updated.size(), 2);
    QVERIFY(qAbs(updated.first().toMap().value("x").toDouble() - 0.4) < 1e-6);

    // Each shape has its own export size.
    page->setProperty("aspectW", 4);
    page->setProperty("aspectH", 5);
    QCOMPARE(page->property("outputSize").toSize(), QSize(1080, 1350));

    // Split screen at 9:16: a 0.25 x 0.30 webcam region of a 16:9 picture is
    // 1.48:1, so its band takes 38% of the height; the main region takes the
    // shape of the rest.
    page->setProperty("aspectW", 9);
    page->setProperty("aspectH", 16);
    page->setProperty("mode", "split");
    page->setProperty("camArea", QRectF(0.7, 0.05, 0.25, 0.3));
    const double share = page->property("camShare").toDouble();
    QVERIFY2(qAbs(share - 1080.0 / (0.25 * 16 / 9 / 0.3) / 1920) < 1e-6, qPrintable(QString::number(share)));
    const auto main = page->property("mainArea").toRectF();
    QVERIFY(qAbs(main.width() * 16 / 9 / main.height() - 1080.0 / (1920 * (1 - share))) < 1e-6);
    // A landscape shape has no room for a stack.
    page->setProperty("aspectW", 16);
    page->setProperty("aspectH", 9);
    QCOMPARE(page->property("mode").toString(), QStringLiteral("crop"));
}

// Dragging a card past its neighbours moves it there, also under a
// tool-wide DropArea for files (as in ToolsWorkspace) that must let it through.
void UiTests::fileBoardReorder()
{
    for (const auto &keys : {QByteArray("[\"text/uri-list\", \"text/plain\"]"), QByteArray()}) {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nimport Kadron\nItem {\n width: 700; height: 300\n"
                          " property alias board: fileBoard\n"
                          " FileBoard { id: fileBoard; anchors.fill: parent }\n"
                          " DropArea { anchors.fill: parent; z: 10" + (keys.isEmpty() ? QByteArray() : "; keys: " + keys) + " }\n}\n",
                          QUrl::fromLocalFile(QDir::tempPath() + "/kadron_board_test.qml"));
        QTRY_VERIFY2(!component.isLoading(), "loading");
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        auto *root = qobject_cast<QQuickItem *>(object.get());
        auto *board = root->property("board").value<QQuickItem *>();
        board->setProperty("files", QVariantList{QUrl("file:///a.pdf"), QUrl("file:///b.pdf"), QUrl("file:///c.pdf")});
        QQuickWindow window;
        window.setGeometry(50, 50, 700, 300);
        root->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSignalSpy reordered(board, signalOf(board, "reordered(QVariant)"));
        // Cards are 168 px apart; drag the first to the third slot.
        QTest::mousePress(&window, Qt::LeftButton, {}, QPoint(84, 60));
        for (int x = 90; x <= 84 + 2 * 168; x += 12) {
            QTest::mouseMove(&window, QPoint(x, 60));
            QTest::qWait(5);
        }
        // Like a hand, rest over the target once the displaced cards settle;
        // a slot only takes the card on a move over its final place.
        QTest::qWait(400);
        QTest::mouseMove(&window, QPoint(84 + 2 * 168 + 1, 60));
        QTest::qWait(20);
        QTest::mouseRelease(&window, Qt::LeftButton, {}, QPoint(84 + 2 * 168, 60));
        QTRY_VERIFY_WITH_TIMEOUT(reordered.count() > 0, 2000);
        const auto order = reordered.last().first().toList();
        // A DropArea without keys swallows the card's own drag: nothing moves.
        if (keys.isEmpty()) {
            QVERIFY(order.at(0).toString().endsWith("a.pdf"));
            continue;
        }
        QVERIFY2(order.at(0).toString().endsWith("b.pdf") && order.at(2).toString().endsWith("a.pdf"),
                 qPrintable(order.at(0).toString() + " " + order.at(1).toString() + " " + order.at(2).toString()));
    }
}

#include "ui_tests.moc"
