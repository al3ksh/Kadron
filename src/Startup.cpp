#include "Startup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QQuickGraphicsConfiguration>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QThreadPool>
#include <QtConcurrent>
#include <QtGlobal>

#ifdef Q_OS_WIN
#include <d3d11.h>

static QFuture<ID3D11Device *> &warmDevice()
{
    static QFuture<ID3D11Device *> device;
    return device;
}
#endif

void warmUpGraphics()
{
#ifdef Q_OS_WIN
    // Only when Qt will use Direct3D 11 itself, its default here.
    const auto backend = qgetenv("QSG_RHI_BACKEND");
    if ((!backend.isEmpty() && backend != "d3d11") || qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        return;
    warmDevice() = QtConcurrent::run([] {
        ID3D11Device *device = nullptr;
        D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                          D3D11_SDK_VERSION, &device, nullptr, nullptr);
        return device;
    });
#endif
}

void keepCompiledShaders(QQuickWindow *window, const QString &name)
{
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (folder.isEmpty() || !QDir().mkpath(folder))
        return;
    const auto file = folder + QLatin1Char('/') + name;
    auto configuration = window->graphicsConfiguration();
    if (QFileInfo::exists(file))
        configuration.setPipelineCacheLoadFile(file);
    configuration.setPipelineCacheSaveFile(file);
    window->setGraphicsConfiguration(configuration);
}

// The first MediaPlayer loads this plugin and the FFmpeg libraries behind it on
// the UI thread; once they are in memory that takes no time.
static void loadMultimediaLibraries()
{
#ifdef Q_OS_WIN
    for (const auto &path : QCoreApplication::libraryPaths()) {
        // QLibrary looks for FFmpeg where Qt will: next to kadron.exe.
        QLibrary plugin(path + QStringLiteral("/multimedia/ffmpegmediaplugin.dll"));
        if (QFileInfo::exists(plugin.fileName())) {
            plugin.load();
            return;
        }
    }
#endif
}

void finishStartup(QQuickWindow *window)
{
#ifdef Q_OS_WIN
    if (warmDevice().isValid()) {
        QThreadPool::globalInstance()->start([warm = std::exchange(warmDevice(), {})] {
            if (auto *device = warm.result())
                device->Release();
        });
    }
#endif
    QtConcurrent::run(loadMultimediaLibraries).then(window, [window] {
        QMetaObject::invokeMethod(window, "preloadParts");
    });
}

#if defined(Q_OS_WIN) && defined(KADRON_QT_PRIVATE_FONTS)
#include <QGuiApplication>
#include <QtGui/private/qguiapplication_p.h>
#include <QtGui/private/qfontdatabase_p.h>
#include <QtGui/private/qwindowsdirectwritefontdatabase_p.h>
#include <QtGui/qpa/qplatformintegration.h>
#include <dwrite_1.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {
// The interface and the caption styles (TextOverlayLayer.qml) first, then a
// font for each script Windows ships one for; Qt falls back in this set.
constexpr const wchar_t *kFamilies[] = {
    L"Segoe UI", L"Impact", L"Arial Black", L"Georgia", L"Consolas",
    L"Arial", L"Tahoma", L"Segoe UI Emoji", L"Segoe UI Symbol", L"Segoe UI Historic",
    L"Microsoft YaHei UI", L"SimSun", L"SimSun-ExtB", L"SimSun-ExtG", L"Microsoft JhengHei UI", L"MingLiU-ExtB",
    L"Yu Gothic UI", L"Meiryo UI", L"MS UI Gothic", L"Malgun Gothic",
    L"Nirmala UI", L"Leelawadee UI", L"Ebrima", L"Gadugi", L"Sylfaen", L"MV Boli",
    L"Myanmar Text", L"Javanese Text", L"Mongolian Baiti", L"Microsoft Himalaya", L"Microsoft Yi Baiti",
    L"Microsoft Tai Le", L"Microsoft New Tai Lue", L"Microsoft PhagsPa", L"Cambria Math",
};

QSupportedWritingSystems writingSystems(IDWriteFontFace *face)
{
    QSupportedWritingSystems systems;
    systems.setSupported(QFontDatabase::Any);
    const void *table = nullptr;
    void *context = nullptr;
    UINT32 size = 0;
    BOOL exists = FALSE;
    if (SUCCEEDED(face->TryGetFontTable(DWRITE_MAKE_OPENTYPE_TAG('O', 'S', '/', '2'), &table, &size, &context, &exists)) && exists) {
        systems = QPlatformFontDatabase::writingSystemsFromOS2Table(static_cast<const char *>(table), size);
        face->ReleaseFontTable(context);
    }
    return systems;
}

void registerFamily(IDWriteFontCollection *collection, const wchar_t *name)
{
    UINT32 index = 0;
    BOOL exists = FALSE;
    ComPtr<IDWriteFontFamily> family;
    if (FAILED(collection->FindFamilyName(name, &index, &exists)) || !exists || FAILED(collection->GetFontFamily(index, &family)))
        return;
    const auto familyName = QString::fromWCharArray(name);
    for (UINT32 i = 0; i < family->GetFontCount(); ++i) {
        ComPtr<IDWriteFont> font;
        ComPtr<IDWriteFont1> details;
        ComPtr<IDWriteFontFace> face;
        // Qt slants and thickens faces itself, so DirectWrite's simulated ones are left out.
        if (FAILED(family->GetFont(i, &font)) || font->GetSimulations() != DWRITE_FONT_SIMULATIONS_NONE
            || FAILED(font.As(&details)) || FAILED(font->CreateFontFace(&face)))
            continue;
        // The constructor that takes a face isn't exported; Qt frees the handle and lets go of the face.
        auto *handle = new QWindowsFontDatabase::FontHandle(familyName);
        face.CopyTo(&handle->fontFace);
        QPlatformFontDatabase::registerFont(familyName, QString(), QString(),
                                            QWindowsDirectWriteFontDatabase::fromDirectWriteWeight(font->GetWeight()),
                                            QWindowsDirectWriteFontDatabase::fromDirectWriteStyle(font->GetStyle()),
                                            QWindowsDirectWriteFontDatabase::fromDirectWriteStretch(font->GetStretch()),
                                            false, true, 0xffff, details->IsMonospacedFont(),
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
                                            familyName == QLatin1String("Segoe UI Emoji"),
#endif
                                            writingSystems(face.Get()), handle);
    }
}

void registerFamilies()
{
    auto *database = QFontDatabasePrivate::instance();
    auto *integration = QGuiApplicationPrivate::platformIntegration();
    if (database->populated || !integration || !dynamic_cast<QWindowsDirectWriteFontDatabase *>(integration->fontDatabase()))
        return;
    ComPtr<IDWriteFactory> factory;
    ComPtr<IDWriteFontCollection> collection;
    UINT32 index = 0;
    BOOL exists = FALSE;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown **>(factory.GetAddressOf())))
        || FAILED(factory->GetSystemFontCollection(&collection)) || FAILED(collection->FindFamilyName(kFamilies[0], &index, &exists)) || !exists)
        return;
    for (const auto *name : kFamilies)
        registerFamily(collection.Get(), name);
    database->populated = true;
}
}

void registerKadronFonts()
{
    if (qEnvironmentVariableIsSet("KADRON_ALL_FONTS"))
        return;
    registerFamilies();
    // Qt forgets its fonts when one is installed or removed while Kadron runs.
    QObject::connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, qGuiApp, registerFamilies);
}
#else
void registerKadronFonts()
{
}
#endif
