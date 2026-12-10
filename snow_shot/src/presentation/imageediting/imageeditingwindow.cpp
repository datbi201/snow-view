// SPDX-License-Identifier: GPL-3.0-or-later
#include "snow_shot/presentation/imageeditingwindow.h"
#include "snowimageqtcodec.h"
#include "snow_shot/presentation/screenshotexportcoordinator.h"
#include "snow_shot/presentation/components/windowconfirmation.h"
#include "snow_shot/shortcuts/annotationoptionshortcut.h"
#include "snow_shot/presentation/canvasdrawingpreferences.h"
#include "imageeditingexportcontroller.h"
#include "snow_draw_engine_qt/snow_canvas_image.h"
#include "snow_shot/presentation/imageeditingcanvas.h"
#include "snow_shot/presentation/components/actionpopupmenu.h"
#include "snow_shot/presentation/components/canvasactiontoolbar.h"
#include "snow_shot/presentation/components/imagedropsurface.h"
#include "snow_shot/presentation/collagedocument.h"
#include "snow_shot/presentation/screenshotclipboardcontent.h"
#include "snow_shot/presentation/components/icons/snowshoticons.h"
#include "snow_shot/presentation/styles/thememanager.h"
#include "snow_shot/presentation/screenshotdrawingtoolbaroptions.h"
#include "snow_shot/presentation/screenshotcanvascolorsampler.h"
#include "snow_shot/presentation/screenshotcanvascolorsamplerwindow.h"
#include "widgets/color_picker.h"
#include "widgets/select.h"
#include <QKeyEvent>
#include <QKeySequence>
#include <QtMath>
#include <QMouseEvent>
#include "snow_shot/presentation/screenshotcanvasoperations.h"
#include "snow_shot/presentation/screenshotcanvastoolstyles.h"
#include "snow_shot/presentation/screenshotcanvastools.h"
#include "snow_shot/presentation/screenshotstylebinding.h"
#include "snow_shot/presentation/screenshotfloatingtoolpalettewindow.h"
#include "snow_shot/presentation/pinnedgeometry.h"
#include "snow_shot/presentation/screenshottoolpalettehost.h"
#include "snow_shot/presentation/screenshotrecognitionsessioncontroller.h"
#include "snow_shot/presentation/screenshotrecognitionwindow.h"
#include "snow_shot/presentation/screenshotmessageservice.h"
#include "snow_shot/presentation/screenshotautofiltercontroller.h"
#include "snow_shot/presentation/canvashistoryshortcuts.h"
#include "snow_shot/storage/applicationstorage.h"
#include "snow_shot/storage/configurationstore.h"
#include "widgets/modal.h"
#include "widgets/message.h"
#include "icon_renderer.h"
#include "widgets/button.h"
#include "widgets/input_number.h"
#include "widgets/slider.h"
#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QColorSpace>
#include <QContextMenuEvent>
#include <QCursor>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QScreen>
#include <QScopedValueRollback>
#include <QScopeGuard>
#include <QScrollArea>
#include <QSettings>
#include <QStandardPaths>
#include <tuple>
#include <QSignalBlocker>
#include <QThread>
#include <QStackedLayout>
#include <QDateTime>
#include <QDir>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPixmap>
#include <QScrollBar>
#include <QSlider>
#include <QStackedWidget>
#include <QTransform>
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QDataStream>
#include <QCryptographicHash>
#include <algorithm>
#include <limits>
#include <utility>

namespace snow_shot::presentation {
using adqt::widgets::AdButton;
using adqt::widgets::AdInputNumber;
using adqt::widgets::AdMessage;
using adqt::widgets::AdMessageHandle;
using adqt::widgets::AdMessageService;
using adqt::widgets::AdModal;
using adqt::widgets::AdSlider;
using Session = ScreenshotRecognitionSessionController;
using Tool = ScreenshotToolPalette::Tool;
using ExportOperation = ImageEditingExportController::Operation;
namespace {
const char* selectedFileErrorSource(platform::SelectedFileError error) {
    switch (error) {
    case platform::SelectedFileError::PermissionDenied:
        return QT_TRANSLATE_NOOP("ImageEditingWindow",
                                 "Allow Snow Shot to access Finder in System Settings > Privacy & "
                                 "Security > Automation, then try again");
    case platform::SelectedFileError::Timeout:
        return QT_TRANSLATE_NOOP("ImageEditingWindow",
                                 "The file manager took too long to return the selected files. "
                                 "Please try again");
    case platform::SelectedFileError::Unavailable:
        return QT_TRANSLATE_NOOP("ImageEditingWindow",
                                 "The file manager is unavailable. Open it and try again");
    case platform::SelectedFileError::QueryFailed:
    case platform::SelectedFileError::None:
        return QT_TRANSLATE_NOOP("ImageEditingWindow",
                                 "Could not read the selected image files. Please try again");
    }
    return nullptr;
}

QStringList imageFilePaths(const QStringList& paths,
                           const ScreenshotClipboardContentReader::CancellationCheck& cancelled) {
    QStringList images;
    const auto extensions = ScreenshotClipboardContentReader::supportedImageFileExtensions();
    for (const auto& path : paths) {
        if (extensions.contains(QFileInfo(path).suffix().toLower()))
            images.append(path);
    }
    QStringList result;
    for (const auto& file : ScreenshotClipboardContentReader::snapshotLocalFiles(
             images, cancelled, ScreenshotClipboardContentReader::FilePurpose::ImageImport))
        result.append(file.absolutePath);
    return result;
}

QString imageFileFilter() {
    QStringList patterns;
    for (const auto& suffix : ScreenshotClipboardContentReader::supportedImageFileExtensions())
        patterns.append(QStringLiteral("*.") + suffix);
    return ImageEditingWindow::tr("Images") + QStringLiteral(" (%1)").arg(patterns.join(u' '));
}

class PreviewSurface final : public QWidget {
  public:
    explicit PreviewSurface(ImageEditingDocument& document, QWidget* parent = nullptr)
        : QWidget(parent), m_document(document) {
        connect(&styles::ThemeManager::instance(), &styles::ThemeManager::themeChanged, this,
                [this] { update(); });
        connect(&document, &ImageEditingDocument::baseImageChanged, this, [this] { update(); });
    }
    void paintEvent(QPaintEvent*) override {
        if (m_document.image().isNull())
            return;
        QPainter painter(this);
        const auto theme = styles::ThemeManager::instance().themeColorScheme().map;
        constexpr int tile = 10;
        if (m_background != theme.colorBgContainer || m_foreground != theme.colorFillSecondary ||
            m_checkerboard.style() == Qt::NoBrush) {
            m_background = theme.colorBgContainer;
            m_foreground = theme.colorFillSecondary;
            QPixmap pattern(tile * 2, tile * 2);
            pattern.fill(m_background);
            QPainter patternPainter(&pattern);
            patternPainter.fillRect(QRect(tile, 0, tile, tile), m_foreground);
            patternPainter.fillRect(QRect(0, tile, tile, tile), m_foreground);
            patternPainter.end();
            m_checkerboard = QBrush(pattern);
        }
        painter.fillRect(rect(), m_checkerboard);
    }

  private:
    const ImageEditingDocument& m_document;
    QBrush m_checkerboard;
    QColor m_background;
    QColor m_foreground;
};
ScreenshotToolPalette::Options editorOptions() {
    auto options = screenshotDrawingToolbarOptions();
    options.moveToolPresentation = ScreenshotToolPalette::MoveToolPresentation::Pan;
    options.showImageEditingStripTools = true;
    options.showAirDropButton = true;
    options.actions = ScreenshotToolPalette::CopyAction | ScreenshotToolPalette::PinAction;
    options.copyButtonWithNeutralIcon = false;
    options.separatorBeforeConfirm = false;
    options.showDrawingModeShortcutOnConfirm = false;
    // SnowView 1.6.9-0.5: the annotation bar is docked above the filmstrip (no drag handle), and
    // Save / Save As / Print / Copy live on the viewer's right toolbar instead.
    options.showDragHandle = false;
    options.excludedActionItems = {QStringLiteral("save"), QStringLiteral("save-as-file"),
                                   QStringLiteral("print"), QStringLiteral("copy")};
    return options;
}
struct EditingFileImport {
    ImageEditingSource source;
    std::shared_ptr<ImageStitchingImportReservation> reservation;
    bool rejected = false;
};

ScreenshotExportCoordinator::Work readEditingFile(QString path,
                                                  const std::shared_ptr<EditingFileImport>& file) {
    return [path = std::move(path), file](const auto& cancellation) {
        const auto cancelled = [&cancellation] { return cancellation.isCancellationRequested(); };
        file->source.originalFileName = QFileInfo(path).fileName();
        file->reservation = reserveImageStitchingImport(0);
        file->rejected = !file->reservation;
        const auto files = ScreenshotClipboardContentReader::snapshotLocalFiles(
            {path}, cancelled, ScreenshotClipboardContentReader::FilePurpose::ImageImport);
        if (!file->rejected && !files.isEmpty()) {
            file->source.image = ScreenshotClipboardContentReader::decodeImageFile(
                files.first(), cancelled, [file](qint64 bytes) {
                    if (!file->reservation->resize(bytes)) {
                        file->rejected = true;
                        return false;
                    }
                    return true;
                });
            if (!file->source.image.isNull()) {
                const auto bytes = imageStitchingImageImportBytes(file->source.image.size());
                file->rejected =
                    bytes == 0 ||
                    !file->reservation->resize(std::max(bytes, file->source.image.sizeInBytes()));
                if (file->rejected)
                    file->source.image = {};
            }
        }
        file->source.pixelSize = file->source.image.size();
        file->source.canvasRect = QRectF(QPointF(), QSizeF(file->source.pixelSize));
        file->source.flattened = true;
        return ScreenshotExportTaskResult{};
    };
}
} // namespace

namespace {
// SnowView Rev0.1: whole-raster color adjustment behind the image toolbar.
// brightness/contrast/saturation take -100..100, sharpen takes 0..100.
QImage snowViewAdjustedImage(const QImage& source, int brightness, int contrast, int saturation,
                             int sharpen) {
    if (source.isNull())
        return {};
    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    const double offset = brightness * 2.55;
    const double factor = 1.0 + contrast / 100.0;
    const double saturationFactor = 1.0 + saturation / 100.0;
    uchar table[256];
    for (int i = 0; i < 256; ++i)
        table[i] = static_cast<uchar>(std::clamp((i - 128) * factor + 128 + offset, 0.0, 255.0));
    for (int y = 0; y < image.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = line[x];
            int red = table[qRed(pixel)];
            int green = table[qGreen(pixel)];
            int blue = table[qBlue(pixel)];
            if (saturation != 0) {
                const int gray = qGray(red, green, blue);
                red = std::clamp(qRound(gray + (red - gray) * saturationFactor), 0, 255);
                green = std::clamp(qRound(gray + (green - gray) * saturationFactor), 0, 255);
                blue = std::clamp(qRound(gray + (blue - gray) * saturationFactor), 0, 255);
            }
            line[x] = qRgba(red, green, blue, qAlpha(pixel));
        }
    }
    if (sharpen > 0 && image.width() > 2 && image.height() > 2) {
        const double k = sharpen / 100.0 * 0.75;
        const QImage original = image;
        const auto sharpened = [k](int center, int up, int down, int left, int right) {
            return std::clamp(qRound(center * (1.0 + 4.0 * k) - k * (up + down + left + right)), 0,
                              255);
        };
        for (int y = 1; y < image.height() - 1; ++y) {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
            const auto* above = reinterpret_cast<const QRgb*>(original.constScanLine(y - 1));
            const auto* mid = reinterpret_cast<const QRgb*>(original.constScanLine(y));
            const auto* below = reinterpret_cast<const QRgb*>(original.constScanLine(y + 1));
            for (int x = 1; x < image.width() - 1; ++x) {
                line[x] = qRgba(sharpened(qRed(mid[x]), qRed(above[x]), qRed(below[x]),
                                          qRed(mid[x - 1]), qRed(mid[x + 1])),
                                sharpened(qGreen(mid[x]), qGreen(above[x]), qGreen(below[x]),
                                          qGreen(mid[x - 1]), qGreen(mid[x + 1])),
                                sharpened(qBlue(mid[x]), qBlue(above[x]), qBlue(below[x]),
                                          qBlue(mid[x - 1]), qBlue(mid[x + 1])),
                                qAlpha(mid[x]));
            }
        }
    }
    return image;
}

// SnowView Rev0.1: per-channel histogram stretch (outer 1% clipped) plus mild sharpening.
QImage snowViewAutoEnhancedImage(const QImage& source) {
    if (source.isNull())
        return {};
    const QImage image = source.convertToFormat(QImage::Format_ARGB32);
    int low[3] = {0, 0, 0};
    int high[3] = {255, 255, 255};
    const qint64 clip =
        std::max<qint64>(1, static_cast<qint64>(image.width()) * image.height() / 100);
    for (int channel = 0; channel < 3; ++channel) {
        qint64 histogram[256] = {};
        for (int y = 0; y < image.height(); ++y) {
            const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for (int x = 0; x < image.width(); ++x)
                ++histogram[channel == 0   ? qRed(line[x])
                            : channel == 1 ? qGreen(line[x])
                                           : qBlue(line[x])];
        }
        qint64 seen = 0;
        for (int i = 0; i < 256; ++i) {
            seen += histogram[i];
            if (seen >= clip) {
                low[channel] = i;
                break;
            }
        }
        seen = 0;
        for (int i = 255; i >= 0; --i) {
            seen += histogram[i];
            if (seen >= clip) {
                high[channel] = i;
                break;
            }
        }
    }
    QImage stretched = image;
    for (int y = 0; y < stretched.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(stretched.scanLine(y));
        for (int x = 0; x < stretched.width(); ++x) {
            const auto stretch = [](int value, int lo, int hi) {
                return hi <= lo ? value : std::clamp((value - lo) * 255 / (hi - lo), 0, 255);
            };
            line[x] = qRgba(stretch(qRed(line[x]), low[0], high[0]),
                            stretch(qGreen(line[x]), low[1], high[1]),
                            stretch(qBlue(line[x]), low[2], high[2]), qAlpha(line[x]));
        }
    }
    return snowViewAdjustedImage(stretched, 0, 0, 0, 25);
}

// SnowView Rev0.2: map image extensions to snow_image formats and decode thumbnails
// via snow_shot::image_codec::decodeThumbnail so static Qt builds display JPEG/WebP/HEIC/AVIF/JXL.
snow::image::Format snowViewFormatForPath(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("png") || suffix == QStringLiteral("apng"))
        return snow::image::Format::png;
    if (suffix == QStringLiteral("jpg") || suffix == QStringLiteral("jpeg"))
        return snow::image::Format::jpeg;
    if (suffix == QStringLiteral("bmp"))
        return snow::image::Format::bmp;
    if (suffix == QStringLiteral("gif"))
        return snow::image::Format::gif;
    if (suffix == QStringLiteral("webp"))
        return snow::image::Format::webp;
    if (suffix == QStringLiteral("tif") || suffix == QStringLiteral("tiff"))
        return snow::image::Format::tiff;
    if (suffix == QStringLiteral("avif"))
        return snow::image::Format::avif;
    if (suffix == QStringLiteral("heic") || suffix == QStringLiteral("heif"))
        return snow::image::Format::heif;
    if (suffix == QStringLiteral("jxl"))
        return snow::image::Format::jxl;
    return snow::image::Format::unknown;
}

QImage snowViewDecodeThumbnail(const QString& path, QSize targetPixelSize,
                               const std::function<bool()>& cancelled) {
    constexpr qint64 kMaxThumbInputBytes = 128LL * 1024LL * 1024LL;
    if (targetPixelSize.isEmpty() || (cancelled && cancelled()))
        return {};
    QFile file(path);
    const qint64 fileSize = file.size();
    if (fileSize <= 0 || fileSize > kMaxThumbInputBytes || !file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray bytes = file.read(fileSize + 1);
    if (bytes.isEmpty() || bytes.size() != fileSize || (cancelled && cancelled()))
        return {};
    QImage decoded = snow_shot::image_codec::decodeThumbnail(bytes, snowViewFormatForPath(path),
                                                             targetPixelSize, nullptr, cancelled);
    if (!decoded.isNull())
        return decoded;
    if (cancelled && cancelled())
        return {};
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (const QSize size = reader.size(); size.isValid())
        reader.setScaledSize(size.scaled(targetPixelSize, Qt::KeepAspectRatio));
    return reader.read();
}

// SnowView Rev0.3 (1.6.5-0.3): 10 curated color filter presets with adjustable blend intensity.
enum class SnowViewColorFilterPreset {
    Grayscale,
    BwContrast,
    Sepia,
    Nostalgia,
    Vintage,
    Warm,
    Cool,
    Fade,
    Vivid,
    Negative,
};

QImage snowViewApplyColorFilter(const QImage& source, SnowViewColorFilterPreset preset,
                                int intensity = 100) {
    if (source.isNull())
        return {};
    const int clampedIntensity = std::clamp(intensity, 0, 100);
    if (clampedIntensity == 0)
        return source;
    const double blend = clampedIntensity / 100.0;
    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    const auto sCurve = [](int value, double factor) {
        return std::clamp(qRound((value - 128) * factor + 128.0), 0, 255);
    };
    const auto saturate = [](int r, int g, int b, double factor) {
        const int gray = qGray(r, g, b);
        return std::tuple<int, int, int>{
            std::clamp(qRound(gray + (r - gray) * factor), 0, 255),
            std::clamp(qRound(gray + (g - gray) * factor), 0, 255),
            std::clamp(qRound(gray + (b - gray) * factor), 0, 255),
        };
    };
    for (int y = 0; y < image.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = line[x];
            const int r0 = qRed(pixel);
            const int g0 = qGreen(pixel);
            const int b0 = qBlue(pixel);
            int r = r0;
            int g = g0;
            int b = b0;
            switch (preset) {
            case SnowViewColorFilterPreset::Grayscale: {
                const int luma =
                    std::clamp(qRound(0.2126 * r0 + 0.7152 * g0 + 0.0722 * b0), 0, 255);
                r = g = b = luma;
                break;
            }
            case SnowViewColorFilterPreset::BwContrast: {
                const int luma =
                    std::clamp(qRound(0.2126 * r0 + 0.7152 * g0 + 0.0722 * b0), 0, 255);
                r = g = b = sCurve(luma, 1.35);
                break;
            }
            case SnowViewColorFilterPreset::Sepia:
                r = std::clamp(qRound(0.393 * r0 + 0.769 * g0 + 0.189 * b0), 0, 255);
                g = std::clamp(qRound(0.349 * r0 + 0.686 * g0 + 0.168 * b0), 0, 255);
                b = std::clamp(qRound(0.272 * r0 + 0.534 * g0 + 0.131 * b0), 0, 255);
                break;
            case SnowViewColorFilterPreset::Nostalgia: {
                auto [sr, sg, sb] = saturate(r0, g0, b0, 0.75);
                r = std::clamp(qRound(12.0 + (sr + 12) * (243.0 / 255.0)), 0, 255);
                g = std::clamp(qRound(12.0 + (sg + 4) * (243.0 / 255.0)), 0, 255);
                b = std::clamp(qRound(12.0 + (sb - 10) * (243.0 / 255.0)), 0, 255);
                break;
            }
            case SnowViewColorFilterPreset::Vintage: {
                const int cr = sCurve(r0, 0.90);
                const int cg = sCurve(g0, 0.90);
                const int cb = sCurve(b0, 0.90);
                r = std::clamp(qRound(cr + 10.0 * (cr / 255.0)), 0, 255);
                g = std::clamp(qRound(cg + 6.0 * (cg / 255.0)), 0, 255);
                b = std::clamp(qRound(cb + 8.0 * (1.0 - cb / 255.0)), 0, 255);
                break;
            }
            case SnowViewColorFilterPreset::Warm: {
                auto [sr, sg, sb] = saturate(r0, g0, b0, 1.10);
                r = std::clamp(sr + 14, 0, 255);
                g = std::clamp(sg + 5, 0, 255);
                b = std::clamp(sb - 12, 0, 255);
                break;
            }
            case SnowViewColorFilterPreset::Cool:
                r = std::clamp(sCurve(r0, 1.06) - 10, 0, 255);
                g = std::clamp(sCurve(g0, 1.06) + 2, 0, 255);
                b = std::clamp(sCurve(b0, 1.06) + 14, 0, 255);
                break;
            case SnowViewColorFilterPreset::Fade: {
                const int fr = std::clamp(qRound(22.0 + r0 * 0.88), 0, 255);
                const int fg = std::clamp(qRound(22.0 + g0 * 0.88), 0, 255);
                const int fb = std::clamp(qRound(22.0 + b0 * 0.88), 0, 255);
                std::tie(r, g, b) = saturate(fr, fg, fb, 0.85);
                break;
            }
            case SnowViewColorFilterPreset::Vivid:
                std::tie(r, g, b) =
                    saturate(sCurve(r0, 1.12), sCurve(g0, 1.12), sCurve(b0, 1.12), 1.25);
                break;
            case SnowViewColorFilterPreset::Negative:
                r = 255 - r0;
                g = 255 - g0;
                b = 255 - b0;
                break;
            }
            if (clampedIntensity < 100) {
                r = std::clamp(qRound(r0 + (r - r0) * blend), 0, 255);
                g = std::clamp(qRound(g0 + (g - g0) * blend), 0, 255);
                b = std::clamp(qRound(b0 + (b - b0) * blend), 0, 255);
            }
            line[x] = qRgba(r, g, b, qAlpha(pixel));
        }
    }
    return image;
}

class SnowViewFilterCardButton final : public QAbstractButton {
  public:
    explicit SnowViewFilterCardButton(QWidget* parent = nullptr) : QAbstractButton(parent) {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setFixedSize(118, 86);
        setMouseTracking(true);
        connect(&adqt::theme::ThemeManager::instance(), &adqt::theme::ThemeManager::themeChanged,
                this, [this] { update(); });
    }

    void setPreviewImage(const QImage& image) {
        m_preview = image;
        update();
    }

  protected:
    void paintEvent(QPaintEvent*) override {
        const auto theme = adqt::theme::ThemeManager::instance().resolveTheme(this);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRectF cardRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor fill = isChecked()    ? theme.colorPrimaryBg
                            : underMouse() ? theme.colorFillTertiary
                                           : theme.colorFillQuaternary;
        const QColor border =
            isChecked() || hasFocus() ? theme.colorPrimary : theme.colorBorderSecondary;
        painter.setPen(QPen(border, isChecked() ? 1.5 : 1.0));
        painter.setBrush(fill);
        painter.drawRoundedRect(cardRect, theme.borderRadiusSM, theme.borderRadiusSM);

        const QRectF thumbArea(8.0, 6.0, width() - 16.0, 52.0);
        if (!m_preview.isNull()) {
            QPainterPath clip;
            clip.addRoundedRect(thumbArea, 4.0, 4.0);
            painter.save();
            painter.setClipPath(clip);
            const QSizeF scaled =
                QSizeF(m_preview.size()).scaled(thumbArea.size(), Qt::KeepAspectRatioByExpanding);
            const QRectF drawRect(thumbArea.center().x() - scaled.width() * 0.5,
                                  thumbArea.center().y() - scaled.height() * 0.5, scaled.width(),
                                  scaled.height());
            painter.drawImage(drawRect, m_preview);
            painter.restore();
        } else {
            painter.fillRect(thumbArea, theme.colorBgLayout);
        }

        const QRectF textRect(6.0, 61.0, width() - 12.0, 20.0);
        painter.setPen(isChecked() ? theme.colorPrimaryText : theme.colorText);
        QFont f = font();
        f.setPixelSize(11);
        f.setWeight(isChecked() ? QFont::DemiBold : QFont::Normal);
        painter.setFont(f);
        painter.drawText(textRect, Qt::AlignCenter | Qt::TextSingleLine, text());
    }

  private:
    QImage m_preview;
};

// SnowView Rev0.3: theme-aware right-side docked Task Pane for Crop, Adjust, and Color Filters.
class SnowViewTaskPanePanel final : public QWidget {
  public:
    explicit SnowViewTaskPanePanel(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("snowViewTaskPane"));
        setFixedWidth(280);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        connect(&adqt::theme::ThemeManager::instance(), &adqt::theme::ThemeManager::themeChanged,
                this, [this] { update(); });
    }

  protected:
    void paintEvent(QPaintEvent*) override {
        const auto theme = adqt::theme::ThemeManager::instance().resolveTheme(this);
        QPainter painter(this);
        painter.fillRect(rect(), theme.colorBgContainer);
        painter.setPen(QPen(theme.colorBorderSecondary, 1.0));
        painter.drawLine(QPointF(0.5, 0.0), QPointF(0.5, static_cast<qreal>(height())));
    }
};

struct SnowViewExternalEditor {
    QString id;
    QString label;
    QString executablePath;
};

QString snowViewNormalizeExecutableCandidate(QString raw) {
    raw = raw.trimmed();
    if (raw.startsWith(QLatin1Char('"')) && raw.endsWith(QLatin1Char('"')) && raw.size() >= 2)
        raw = raw.mid(1, raw.size() - 2);
    if (raw.isEmpty())
        return {};
    const QFileInfo info(raw);
    return (info.exists() && info.isFile()) ? QDir::toNativeSeparators(info.absoluteFilePath())
                                            : QString{};
}

QString snowViewFindRegistryAppPath(const QString& exeName) {
#ifdef Q_OS_WIN
    const QStringList roots = {
        QStringLiteral(
            "HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") +
            exeName,
        QStringLiteral(
            "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") +
            exeName,
    };
    for (const QString& root : roots) {
        const QSettings reg(root, QSettings::NativeFormat);
        if (const QString resolved =
                snowViewNormalizeExecutableCandidate(reg.value(QStringLiteral(".")).toString());
            !resolved.isEmpty())
            return resolved;
        const QString dirPath = reg.value(QStringLiteral("Path")).toString().trimmed();
        if (!dirPath.isEmpty()) {
            if (const QString combined =
                    snowViewNormalizeExecutableCandidate(QDir(dirPath).filePath(exeName));
                !combined.isEmpty())
                return combined;
        }
    }
#else
    Q_UNUSED(exeName);
#endif
    return {};
}

QString snowViewFirstExistingExecutable(const QStringList& candidates) {
    for (const QString& candidate : candidates) {
        if (const QString resolved = snowViewNormalizeExecutableCandidate(candidate);
            !resolved.isEmpty())
            return resolved;
    }
    return {};
}

QVector<SnowViewExternalEditor> snowViewDiscoverExternalEditors() {
    QVector<SnowViewExternalEditor> editors;
#ifdef Q_OS_WIN
    const QString systemRoot = qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"));
    const QString localAppData =
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString programFiles =
        qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files"));
    const QString programFilesX86 =
        qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"));

    if (const QString paint = snowViewFirstExistingExecutable({
            snowViewFindRegistryAppPath(QStringLiteral("mspaint.exe")),
            QStandardPaths::findExecutable(QStringLiteral("mspaint.exe")),
            QDir(localAppData).filePath(QStringLiteral("Microsoft/WindowsApps/mspaint.exe")),
            QDir(systemRoot).filePath(QStringLiteral("System32/mspaint.exe")),
        });
        !paint.isEmpty()) {
        editors.push_back({QStringLiteral("paint"),
                           QCoreApplication::translate("ImageEditingWindow", "Paint"), paint});
    }

    QStringList photoshopCandidates = {
        snowViewFindRegistryAppPath(QStringLiteral("Photoshop.exe")),
        QStandardPaths::findExecutable(QStringLiteral("Photoshop.exe")),
    };
    for (const QString& pfRoot : {programFiles, programFilesX86}) {
        const QDir adobeDir(QDir(pfRoot).filePath(QStringLiteral("Adobe")));
        if (!adobeDir.exists())
            continue;
        const QStringList dirs =
            adobeDir.entryList({QStringLiteral("Adobe Photoshop*")},
                               QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
        for (const QString& dirName : dirs)
            photoshopCandidates.push_back(
                adobeDir.filePath(dirName + QStringLiteral("/Photoshop.exe")));
    }
    if (const QString photoshop = snowViewFirstExistingExecutable(photoshopCandidates);
        !photoshop.isEmpty()) {
        editors.push_back({QStringLiteral("photoshop"),
                           QCoreApplication::translate("ImageEditingWindow", "Photoshop"),
                           photoshop});
    }

    if (const QString photocraft = snowViewFirstExistingExecutable({
            snowViewFindRegistryAppPath(QStringLiteral("photocraft.exe")),
            QStandardPaths::findExecutable(QStringLiteral("photocraft.exe")),
            QDir(programFiles).filePath(QStringLiteral("PhotoCraft/photocraft.exe")),
            QDir(programFilesX86).filePath(QStringLiteral("PhotoCraft/photocraft.exe")),
            QDir(localAppData).filePath(QStringLiteral("Programs/PhotoCraft/photocraft.exe")),
        });
        !photocraft.isEmpty()) {
        editors.push_back({QStringLiteral("photocraft"),
                           QCoreApplication::translate("ImageEditingWindow", "PhotoCraft"),
                           photocraft});
    }
#endif
    return editors;
}
} // namespace

struct ImageEditingWindow::Impl {
    ImageEditingWindow& q;
    ImageEditingServices services;
    ImageEditingDocument document;
    AdModal* modal;
    PreviewSurface* surface;
    ImageEditingCanvas* canvas;
    QStackedLayout* stack;
    components::ImageDropSurface* emptyState;
    components::ImageDropSurface* dropHint;
    AdButton* addImages;
    QPointer<QFileDialog> fileDialog;
    bool choosingFiles = false;
    ScreenshotFloatingToolPaletteWindow* floating;
    QPointer<QWidget> editorWindow;
    ScreenshotToolPaletteHost* host;
    ScreenshotToolPalette* palette;
    AdButton *fit, *actual;
    // SnowView Rev0.3 (1.6.5-0.2): docked right Task Pane for Crop & Adjust, rotated-image crop,
    // extended canvas fill, annotation flatten confirmation with 10-step vector undo, and save path
    // defaults.
    QWidget* contentPane = nullptr;
    QWidget* workArea = nullptr;
    QListWidget* filmstrip = nullptr;
    QLabel* metadataBar = nullptr;
    QString currentFilePath;
    QString filmstripDirPath;
    bool filmstripSyncing = false;
    ScreenshotExportQueue filmstripQueue;
    quint64 filmstripGeneration = 0;
    // SnowView 1.6.9-0.5: lazy thumbnails. The folder is listed off the GUI thread, at most
    // kFilmstripInitialThumbnails around the open image are decoded, and scrolling decodes the
    // rows that come into view (debounced).
    static constexpr int kFilmstripInitialThumbnails = 50;
    static constexpr int kFilmstripRequestedRole = Qt::UserRole + 1;
    quint64 filmstripThumbRound = 0;
    QTimer filmstripLazyTimer;
    components::CanvasActionToolbar* imageToolbar = nullptr;
    // SnowView 1.6.9-0.5: the docked column scrolls when the window is shorter than the toolbar,
    // so 15 enlarged buttons never force a minimum window height.
    QScrollArea* imageToolbarScroll = nullptr;
    AdButton* flipHorizontalButton = nullptr;
    AdButton* flipVerticalButton = nullptr;
    AdButton* rotateClockwiseButton = nullptr;
    AdButton* rotateCounterclockwiseButton = nullptr;
    AdButton* cropButton = nullptr;
    AdButton* adjustButton = nullptr;
    AdButton* autoEnhanceButton = nullptr;
    AdButton* grayscaleButton = nullptr;
    AdButton* editWithButton = nullptr;
    ActionPopupMenu* editWithMenu = nullptr;
    // SnowView 1.6.9-0.5: file actions on the docked right toolbar, and the strip that holds the
    // annotation bar above the filmstrip.
    AdButton* saveButton = nullptr;
    AdButton* saveAsButton = nullptr;
    AdButton* printButton = nullptr;
    AdButton* copyButton = nullptr;
    QWidget* annotationDock = nullptr;
    struct DiskFileStamp {
        QDateTime lastModified;
        qint64 size = -1;
        bool valid = false;
    };
    DiskFileStamp diskFileStamp;
    struct ExternalEditorTarget {
        QString executablePath;
        QString label;
        bool chooseAnotherApp = false;
    };
    std::optional<ExternalEditorTarget> pendingExternalEditor;
    QPointer<AdModal> externalEditModal;
    QPointer<AdModal> externalReloadModal;
    SnowViewTaskPanePanel* taskPane = nullptr;
    QStackedWidget* taskStack = nullptr;
    QWidget* cropTaskPage = nullptr;
    QLabel* cropPaneTitle = nullptr;
    QLabel* cropRatioLabel = nullptr;
    QLabel* cropAngleLabel = nullptr;
    QLabel* cropFillLabel = nullptr;
    AdSlider* cropAngleSlider = nullptr;
    AdInputNumber* cropAngleInput = nullptr;
    QLabel* cropSizeLabel = nullptr;
    AdButton* cropResetButton = nullptr;
    AdButton* cropSwapButton = nullptr;
    AdButton* cropCancelButton = nullptr;
    AdButton* cropApplyButton = nullptr;
    enum class CropRatioPreset { Free, Original, Square, Ratio4x3, Ratio16x9, Ratio3x2 };
    enum class CropFillMode { Auto, White, Transparent };
    CropRatioPreset cropPreset = CropRatioPreset::Free;
    CropFillMode cropFillMode = CropFillMode::Auto;
    bool cropRatioSwapped = false;
    bool cropFlattenPending = false;
    QImage cropFlattenSource;
    std::array<AdButton*, 6> cropPresetButtons{};
    std::array<AdButton*, 3> cropFillButtons{};
    QWidget* adjustTaskPage = nullptr;
    QLabel* adjustPaneTitle = nullptr;
    std::array<QLabel*, 4> adjustNameLabels{};
    std::array<QLabel*, 4> adjustValueLabels{};
    std::array<AdSlider*, 4> adjustSliders{};
    AdButton* adjustResetButton = nullptr;
    AdButton* adjustCancelButton = nullptr;
    AdButton* adjustApplyButton = nullptr;
    bool adjustActive = false;
    QImage adjustBaseImage;
    QImage adjustPreviewBase;
    QTimer adjustPreviewTimer;
    QWidget* filterTaskPage = nullptr;
    QLabel* filterPaneTitle = nullptr;
    QScrollArea* filterScrollArea = nullptr;
    std::array<SnowViewFilterCardButton*, 10> filterButtons{};
    QLabel* filterIntensityLabel = nullptr;
    QLabel* filterIntensityValueLabel = nullptr;
    AdSlider* filterIntensitySlider = nullptr;
    AdButton* filterResetButton = nullptr;
    AdButton* filterCancelButton = nullptr;
    AdButton* filterApplyButton = nullptr;
    bool filterActive = false;
    SnowViewColorFilterPreset filterPreset = SnowViewColorFilterPreset::Grayscale;
    QImage filterBaseImage;
    QImage filterPreviewBase;
    QTimer filterPreviewTimer;
    enum class ToolbarSnapEdge { None, Top, Bottom, Left, Right };
    ToolbarSnapEdge imageToolbarEdge = ToolbarSnapEdge::Right;
    double imageToolbarAnchor = 0.5;
    QPoint imageToolbarFreePos;
    bool draggingImageToolbar = false;
    QPoint imageToolbarDragStartGlobal;
    QPoint imageToolbarDragStartTopLeft;
    ToolbarSnapEdge floatingSnapEdge = ToolbarSnapEdge::Bottom;
    double floatingSnapAnchor = 0.5;
    bool floatingDragActive = false;
    QPointer<AdModal> flattenConfirmation;
    QPointer<AdMessageHandle> statusMessage;
    WindowShortcutManager shortcuts;
    QVector<WindowShortcutManager::BindingHandle> commandBindings;
    ScreenshotAutoFilterController* autoFilter;
    ScreenshotRecognitionWindow* recognitionView = nullptr;
    bool recognitionVisible = false;
    QPointer<Session> session;
    struct RecognitionState {
        QPointer<Session> controller;
        QHash<QString, QByteArray> saved;
    };
    QHash<quint64, RecognitionState> sessions;
    QPointer<AdModal> confirmation;
    ScreenshotExportJobHandle loadJob, stripJob;
    std::shared_ptr<ScreenshotExportArtifact> loadArtifact;
    ImageEditingExportController exporter;
    WheelStepAccumulator angleWheelSteps;
    QPoint toolbarOffset;
    bool manuallyPlaced = false;
    bool placingToolbar = false, draggingToolbar = false;
    bool windowInteractionActive = false;
    bool loading = false, stripBusy = false, closing = false;
    bool translateWhenReady = false;
    ScreenshotRecognitionResults initialRecognition;
    std::unique_ptr<ScreenshotCanvasColorSamplingSession> colorSampling;
    std::shared_ptr<ScreenshotExportArtifact> colorArtifact;
    QImage colorImage;
    quint64 colorGeneration = 0;
    quint64 loadGeneration = 0;
    quint64 stripJobGeneration = 0;
    enum class Notice { None, Loading, LoadError, Exporting, Exported };
    Notice notice = Notice::None;
    const char* errorSource = nullptr;

    Impl(ImageEditingWindow& owner, ImageEditingServices service)
        : q(owner), services(std::move(service)), document(&q),
          modal(new AdModal(&q, AdModal::WindowTitleBar::Platform)),
          surface(new PreviewSurface(document)), canvas(new ImageEditingCanvas(document, surface)),
          stack(new QStackedLayout(surface)),
          floating(new ScreenshotFloatingToolPaletteWindow(editorOptions())),
          host(floating->paletteHost()), palette(host->palette()),
          filmstripQueue(ScreenshotExportCoordinator::shared(), &q), shortcuts(&q),
          autoFilter(new ScreenshotAutoFilterController(
              [this] { return document.bounds(); }, [this](auto done) { done(document.image()); },
              &q)),
          exporter(services.printing, &q, services.pin, services.airDrop) {
        surface->setObjectName(QStringLiteral("imageEditingPreview"));
        surface->installEventFilter(&q);
        canvas->installEventFilter(&q);
        surface->setAcceptDrops(true);
        stack->setContentsMargins(0, 0, 0, 0);
        stack->addWidget(canvas);
        emptyState = new components::ImageDropSurface(false, surface);
        emptyState->setObjectName(QStringLiteral("imageEditingEmptyState"));
        addImages = emptyState->addImageButton();
        addImages->setObjectName(QStringLiteral("imageEditingAddImages"));
        stack->addWidget(emptyState);
        stack->setCurrentWidget(emptyState);
        dropHint = new components::ImageDropSurface(true, surface);
        dropHint->setObjectName(QStringLiteral("imageEditingDropHint"));
        dropHint->hide();
        QObject::connect(addImages, &AdButton::clicked, &q, [this] { chooseImages(); });
        QObject::connect(&styles::ThemeManager::instance(), &styles::ThemeManager::themeChanged, &q,
                         [this] {
                             emptyState->refreshTheme();
                             dropHint->refreshTheme();
                         });
        // SnowView Rev0.3 (1.6.5-0.3): enlarged +50% image toolbar (48x48 buttons, 26x26 icons)
        // + 10 color filter presets + non-flattening color edits.
        // SnowView 1.6.9-0.5: the toolbar is a fixed column on the right edge of the work area
        // (between the canvas and the task pane), with the file actions at its bottom.
        imageToolbar = new components::CanvasActionToolbar(nullptr, QSize(48, 48), QSize(26, 26));
        imageToolbar->setObjectName(QStringLiteral("snowViewImageToolbar"));
        imageToolbar->setOrientation(Qt::Vertical);
        flipHorizontalButton = imageToolbar->addAction(icons::custom::outlined::FlipHorizontal(),
                                                       "snowViewFlipHorizontal");
        flipVerticalButton = imageToolbar->addAction(icons::custom::outlined::FlipVertical(),
                                                     "snowViewFlipVertical");
        rotateClockwiseButton = imageToolbar->addAction(adqt::icons::antd::outlined::RotateRight(),
                                                        "snowViewRotateClockwise");
        rotateCounterclockwiseButton = imageToolbar->addAction(
            adqt::icons::antd::outlined::RotateLeft(), "snowViewRotateCounterclockwise");
        cropButton = imageToolbar->addAction(icons::custom::outlined::Crop(), "snowViewCrop");
        cropButton->setCheckable(true);
        imageToolbar->addSeparator();
        adjustButton =
            imageToolbar->addAction(adqt::icons::antd::outlined::Control(), "snowViewAdjust");
        adjustButton->setCheckable(true);
        autoEnhanceButton = imageToolbar->addAction(adqt::icons::antd::outlined::Thunderbolt(),
                                                    "snowViewAutoEnhance");
        grayscaleButton =
            imageToolbar->addAction(adqt::icons::antd::outlined::BgColors(), "snowViewGrayscale");
        grayscaleButton->setCheckable(true);
        imageToolbar->addSeparator();
        fit = imageToolbar->addAction(icons::custom::outlined::FitToWindow(), "imageEditingFit");
        actual = imageToolbar->addAction(icons::custom::outlined::ActualSize(),
                                         "imageEditingActualSize");
        imageToolbar->addStretch();
        saveButton = imageToolbar->addAction(icons::custom::outlined::Save(), "snowViewSave");
        saveAsButton =
            imageToolbar->addAction(adqt::icons::antd::outlined::FileAdd(), "snowViewSaveAs");
        editWithButton =
            imageToolbar->addAction(adqt::icons::antd::outlined::Edit(), "snowViewEditWith");
        editWithMenu = new ActionPopupMenu(
            editWithButton, [this] { return createEditWithMenu(); },
            ActionPopupMenu::Placement::BottomLeft, ActionPopupMenu::Surface::Widget);
        printButton =
            imageToolbar->addAction(adqt::icons::antd::outlined::Printer(), "snowViewPrint");
        copyButton = imageToolbar->addAction(adqt::icons::antd::outlined::Copy(), "snowViewCopy");
        imageToolbar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        imageToolbarScroll = new QScrollArea;
        imageToolbarScroll->setObjectName(QStringLiteral("snowViewImageToolbarScroll"));
        imageToolbarScroll->setFrameShape(QFrame::NoFrame);
        imageToolbarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        imageToolbarScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        imageToolbarScroll->setWidgetResizable(true);
        imageToolbarScroll->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
        imageToolbarScroll->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        imageToolbarScroll->setAutoFillBackground(false);
        imageToolbarScroll->viewport()->setAutoFillBackground(false);
        imageToolbarScroll->setWidget(imageToolbar);
        imageToolbarScroll->hide();
        floating->setObjectName(QStringLiteral("imageEditingToolbar"));
        floating->installEventFilter(&q);
        modal->setObjectName(QStringLiteral("imageEditingModal"));
        modal->setMode(AdModal::Mode::Window);
        modal->setCentered(true);
        modal->setWindowModeDetached(true);
        modal->setWindowModality(Qt::NonModal);
        modal->setWindowResizable(true);
        modal->setWindowTaskbarVisible(true);
        modal->setWindowMinimizeButtonVisible(true);
        modal->setWindowMaximizeButtonVisible(true);
        modal->setWindowAlwaysOnTopButtonVisible(true);
        modal->setWindowAlwaysOnTop(true);
        modal->setWindowIcon(adqt::icons::makeIcon(icons::custom::app::ApplicationIcon()));
        modal->setFooterVisible(false);
        modal->setCloseOnEscape(false);
        modal->setClosePolicy(AdModal::ClosePolicy::Manual);
        modal->setCloseOnMaskClick(false);
        // SnowView Rev0.3: wrap [surface | docked right taskPane] above filmstrip and metadata bar.
        contentPane = new QWidget;
        contentPane->setObjectName(QStringLiteral("snowViewContentPane"));
        auto* paneLayout = new QVBoxLayout(contentPane);
        paneLayout->setContentsMargins(0, 0, 0, 0);
        paneLayout->setSpacing(0);
        workArea = new QWidget(contentPane);
        workArea->setObjectName(QStringLiteral("snowViewWorkArea"));
        auto* workLayout = new QHBoxLayout(workArea);
        workLayout->setContentsMargins(0, 0, 0, 0);
        workLayout->setSpacing(0);
        workLayout->addWidget(surface, 1);
        workLayout->addWidget(imageToolbarScroll, 0);

        taskPane = new SnowViewTaskPanePanel(workArea);
        auto* taskPaneOuter = new QVBoxLayout(taskPane);
        taskPaneOuter->setContentsMargins(14, 14, 14, 14);
        taskPaneOuter->setSpacing(10);
        taskStack = new QStackedWidget(taskPane);
        taskStack->setObjectName(QStringLiteral("snowViewTaskStack"));
        taskPaneOuter->addWidget(taskStack, 1);

        // Page 0: Crop & Straighten right Task Pane
        cropTaskPage = new QWidget(taskStack);
        cropTaskPage->setObjectName(QStringLiteral("snowViewCropPane"));
        auto* cropLayout = new QVBoxLayout(cropTaskPage);
        cropLayout->setContentsMargins(0, 0, 0, 0);
        cropLayout->setSpacing(12);
        auto* cropHeader = new QHBoxLayout;
        cropHeader->setContentsMargins(0, 0, 0, 0);
        cropPaneTitle = new QLabel(cropTaskPage);
        cropPaneTitle->setObjectName(QStringLiteral("snowViewCropPaneTitle"));
        QFont titleFont = cropPaneTitle->font();
        titleFont.setPixelSize(14);
        titleFont.setWeight(QFont::DemiBold);
        cropPaneTitle->setFont(titleFont);
        cropSizeLabel = new QLabel(cropTaskPage);
        cropSizeLabel->setObjectName(QStringLiteral("snowViewCropSizeLabel"));
        cropSizeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        cropHeader->addWidget(cropPaneTitle, 1);
        cropHeader->addWidget(cropSizeLabel, 0);
        cropLayout->addLayout(cropHeader);

        cropRatioLabel = new QLabel(cropTaskPage);
        cropRatioLabel->setObjectName(QStringLiteral("snowViewCropRatioLabel"));
        cropLayout->addWidget(cropRatioLabel);
        auto* ratioGrid = new QGridLayout;
        ratioGrid->setContentsMargins(0, 0, 0, 0);
        ratioGrid->setSpacing(6);
        const std::array<const char*, 6> presetNames = {"snowViewCropFree", "snowViewCropOriginal",
                                                        "snowViewCrop1x1",  "snowViewCrop4x3",
                                                        "snowViewCrop16x9", "snowViewCrop3x2"};
        for (std::size_t i = 0; i < cropPresetButtons.size(); ++i) {
            auto* btn = new AdButton(cropTaskPage);
            btn->setObjectName(QString::fromLatin1(presetNames[i]));
            btn->setSizeClass(AdButton::SizeClass::Small);
            btn->setButtonStyle(AdButton::ButtonStyle::Text);
            btn->setCheckable(true);
            btn->setFocusPolicy(Qt::StrongFocus);
            ratioGrid->addWidget(btn, static_cast<int>(i / 3), static_cast<int>(i % 3));
            cropPresetButtons[i] = btn;
            const auto presetValue = static_cast<CropRatioPreset>(i);
            QObject::connect(btn, &AdButton::clicked, &q,
                             [this, presetValue] { setCropRatioPreset(presetValue); });
        }
        cropLayout->addLayout(ratioGrid);

        cropSwapButton = new AdButton(cropTaskPage);
        cropSwapButton->setObjectName(QStringLiteral("snowViewCropSwap"));
        cropSwapButton->setIconRef(adqt::icons::antd::outlined::Swap());
        cropSwapButton->setSizeClass(AdButton::SizeClass::Small);
        cropSwapButton->setButtonStyle(AdButton::ButtonStyle::Outline);
        cropSwapButton->setReferenceIconSize({14, 14});
        cropSwapButton->setFocusPolicy(Qt::StrongFocus);
        cropLayout->addWidget(cropSwapButton);

        auto* angleRow = new QHBoxLayout;
        angleRow->setContentsMargins(0, 0, 0, 0);
        cropAngleLabel = new QLabel(cropTaskPage);
        cropAngleLabel->setObjectName(QStringLiteral("snowViewCropAngleLabel"));
        cropAngleInput = new AdInputNumber(cropTaskPage);
        cropAngleInput->setObjectName(QStringLiteral("snowViewCropAngleInput"));
        cropAngleInput->setControlSize(AdInputNumber::ControlSize::Small);
        cropAngleInput->setDecimals(0);
        cropAngleInput->setRange(-180, 180);
        cropAngleInput->setSingleStep(1);
        cropAngleInput->setStepButtonLayout(AdInputNumber::StepButtonLayout::Compact);
        cropAngleInput->setSuffixText(QStringLiteral("°"));
        cropAngleInput->setKeyboardTracking(false);
        cropAngleInput->setWheelStepEnabled(true);
        cropAngleInput->setFixedWidth(84);
        cropAngleInput->setValue(0);
        angleRow->addWidget(cropAngleLabel, 1);
        angleRow->addWidget(cropAngleInput, 0);
        cropLayout->addLayout(angleRow);

        cropAngleSlider = new AdSlider(cropTaskPage);
        cropAngleSlider->setObjectName(QStringLiteral("snowViewCropAngleSlider"));
        cropAngleSlider->setRange(-45, 45);
        cropAngleSlider->setSingleStep(1);
        cropAngleSlider->setPageStep(5);
        cropAngleSlider->setTracking(true);
        cropAngleSlider->setWheelEnabled(true);
        cropAngleSlider->setTooltipEnabled(false);
        cropAngleSlider->setValue(0);
        cropLayout->addWidget(cropAngleSlider);

        cropFillLabel = new QLabel(cropTaskPage);
        cropFillLabel->setObjectName(QStringLiteral("snowViewCropFillLabel"));
        cropLayout->addWidget(cropFillLabel);
        auto* fillRow = new QHBoxLayout;
        fillRow->setContentsMargins(0, 0, 0, 0);
        fillRow->setSpacing(6);
        const std::array<const char*, 3> fillNames = {
            "snowViewCropFillAuto", "snowViewCropFillWhite", "snowViewCropFillTransparent"};
        for (std::size_t i = 0; i < cropFillButtons.size(); ++i) {
            auto* btn = new AdButton(cropTaskPage);
            btn->setObjectName(QString::fromLatin1(fillNames[i]));
            btn->setSizeClass(AdButton::SizeClass::Small);
            btn->setButtonStyle(AdButton::ButtonStyle::Text);
            btn->setCheckable(true);
            btn->setFocusPolicy(Qt::StrongFocus);
            fillRow->addWidget(btn, 1);
            cropFillButtons[i] = btn;
            const auto modeValue = static_cast<CropFillMode>(i);
            QObject::connect(btn, &AdButton::clicked, &q, [this, modeValue] {
                cropFillMode = modeValue;
                syncCropFillUi();
            });
        }
        cropLayout->addLayout(fillRow);
        cropLayout->addStretch(1);

        auto* cropFooter = new QHBoxLayout;
        cropFooter->setContentsMargins(0, 0, 0, 0);
        cropFooter->setSpacing(6);
        cropResetButton = new AdButton(cropTaskPage);
        cropResetButton->setObjectName(QStringLiteral("snowViewCropReset"));
        cropResetButton->setIconRef(adqt::icons::antd::outlined::Undo());
        cropResetButton->setSizeClass(AdButton::SizeClass::Small);
        cropResetButton->setButtonStyle(AdButton::ButtonStyle::Text);
        cropResetButton->setReferenceIconSize({14, 14});
        cropResetButton->setFocusPolicy(Qt::StrongFocus);
        cropCancelButton = new AdButton(cropTaskPage);
        cropCancelButton->setObjectName(QStringLiteral("snowViewCropCancel"));
        cropCancelButton->setSizeClass(AdButton::SizeClass::Small);
        cropCancelButton->setButtonStyle(AdButton::ButtonStyle::Text);
        cropCancelButton->setFocusPolicy(Qt::StrongFocus);
        cropApplyButton = new AdButton(cropTaskPage);
        cropApplyButton->setObjectName(QStringLiteral("snowViewCropApply"));
        cropApplyButton->setSizeClass(AdButton::SizeClass::Small);
        cropApplyButton->setButtonStyle(AdButton::ButtonStyle::Solid);
        cropApplyButton->setAccentRole(AdButton::AccentRole::Primary);
        cropApplyButton->setFocusPolicy(Qt::StrongFocus);
        cropFooter->addWidget(cropResetButton);
        cropFooter->addStretch(1);
        cropFooter->addWidget(cropCancelButton);
        cropFooter->addWidget(cropApplyButton);
        cropLayout->addLayout(cropFooter);
        taskStack->addWidget(cropTaskPage);

        // Page 1: Live Adjust image right Task Pane
        adjustTaskPage = new QWidget(taskStack);
        adjustTaskPage->setObjectName(QStringLiteral("snowViewAdjustPane"));
        auto* adjustLayout = new QVBoxLayout(adjustTaskPage);
        adjustLayout->setContentsMargins(0, 0, 0, 0);
        adjustLayout->setSpacing(12);
        adjustPaneTitle = new QLabel(adjustTaskPage);
        adjustPaneTitle->setObjectName(QStringLiteral("snowViewAdjustPaneTitle"));
        adjustPaneTitle->setFont(titleFont);
        adjustLayout->addWidget(adjustPaneTitle);

        const std::array<const char*, 4> sliderNames = {
            "snowViewAdjustBrightnessSlider", "snowViewAdjustContrastSlider",
            "snowViewAdjustSaturationSlider", "snowViewAdjustSharpenSlider"};
        const std::array<const char*, 4> valueNames = {
            "snowViewAdjustBrightnessValue", "snowViewAdjustContrastValue",
            "snowViewAdjustSaturationValue", "snowViewAdjustSharpenValue"};
        for (int i = 0; i < 4; ++i) {
            auto* rowHeader = new QHBoxLayout;
            rowHeader->setContentsMargins(0, 0, 0, 0);
            auto* caption = new QLabel(adjustTaskPage);
            auto* valueLabel = new QLabel(QStringLiteral("0"), adjustTaskPage);
            valueLabel->setObjectName(QString::fromLatin1(valueNames[i]));
            valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            rowHeader->addWidget(caption, 1);
            rowHeader->addWidget(valueLabel, 0);
            adjustLayout->addLayout(rowHeader);

            auto* slider = new AdSlider(adjustTaskPage);
            slider->setObjectName(QString::fromLatin1(sliderNames[i]));
            slider->setRange(i == 3 ? 0 : -100, 100);
            slider->setSingleStep(1);
            slider->setPageStep(10);
            slider->setTracking(true);
            slider->setWheelEnabled(true);
            slider->setTooltipEnabled(false);
            slider->setValue(0);
            adjustLayout->addWidget(slider);
            adjustNameLabels[static_cast<std::size_t>(i)] = caption;
            adjustValueLabels[static_cast<std::size_t>(i)] = valueLabel;
            adjustSliders[static_cast<std::size_t>(i)] = slider;
            QObject::connect(slider, &AdSlider::valueChanged, &q, [this, i](double val) {
                const int rounded = qRound(val);
                if (auto* lbl = adjustValueLabels[static_cast<std::size_t>(i)]) {
                    lbl->setText(i != 3 && rounded > 0 ? QStringLiteral("+%1").arg(rounded)
                                                       : QString::number(rounded));
                }
                scheduleAdjustPreview();
            });
        }
        adjustLayout->addStretch(1);

        auto* adjustFooter = new QHBoxLayout;
        adjustFooter->setContentsMargins(0, 0, 0, 0);
        adjustFooter->setSpacing(6);
        adjustResetButton = new AdButton(adjustTaskPage);
        adjustResetButton->setObjectName(QStringLiteral("snowViewAdjustReset"));
        adjustResetButton->setIconRef(adqt::icons::antd::outlined::Undo());
        adjustResetButton->setSizeClass(AdButton::SizeClass::Small);
        adjustResetButton->setButtonStyle(AdButton::ButtonStyle::Text);
        adjustResetButton->setReferenceIconSize({14, 14});
        adjustResetButton->setFocusPolicy(Qt::StrongFocus);
        adjustCancelButton = new AdButton(adjustTaskPage);
        adjustCancelButton->setObjectName(QStringLiteral("snowViewAdjustCancel"));
        adjustCancelButton->setSizeClass(AdButton::SizeClass::Small);
        adjustCancelButton->setButtonStyle(AdButton::ButtonStyle::Text);
        adjustCancelButton->setFocusPolicy(Qt::StrongFocus);
        adjustApplyButton = new AdButton(adjustTaskPage);
        adjustApplyButton->setObjectName(QStringLiteral("snowViewAdjustApply"));
        adjustApplyButton->setSizeClass(AdButton::SizeClass::Small);
        adjustApplyButton->setButtonStyle(AdButton::ButtonStyle::Solid);
        adjustApplyButton->setAccentRole(AdButton::AccentRole::Primary);
        adjustApplyButton->setFocusPolicy(Qt::StrongFocus);
        adjustFooter->addWidget(adjustResetButton);
        adjustFooter->addStretch(1);
        adjustFooter->addWidget(adjustCancelButton);
        adjustFooter->addWidget(adjustApplyButton);
        adjustLayout->addLayout(adjustFooter);
        taskStack->addWidget(adjustTaskPage);

        // Page 2: 10-preset Color Filters right Task Pane
        filterTaskPage = new QWidget(taskStack);
        filterTaskPage->setObjectName(QStringLiteral("snowViewFilterPane"));
        auto* filterLayout = new QVBoxLayout(filterTaskPage);
        filterLayout->setContentsMargins(0, 0, 0, 0);
        filterLayout->setSpacing(10);
        filterPaneTitle = new QLabel(filterTaskPage);
        filterPaneTitle->setObjectName(QStringLiteral("snowViewFilterPaneTitle"));
        filterPaneTitle->setFont(titleFont);
        filterLayout->addWidget(filterPaneTitle);

        filterScrollArea = new QScrollArea(filterTaskPage);
        filterScrollArea->setObjectName(QStringLiteral("snowViewFilterScroll"));
        filterScrollArea->setWidgetResizable(true);
        filterScrollArea->setFrameShape(QFrame::NoFrame);
        filterScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        filterScrollArea->viewport()->setAutoFillBackground(false);
        auto* filterGridHost = new QWidget(filterScrollArea);
        filterGridHost->setAutoFillBackground(false);
        auto* filterGrid = new QGridLayout(filterGridHost);
        filterGrid->setContentsMargins(0, 0, 2, 0);
        filterGrid->setHorizontalSpacing(8);
        filterGrid->setVerticalSpacing(8);
        const std::array<const char*, 10> filterNames = {
            "snowViewFilterGrayscale", "snowViewFilterBwContrast", "snowViewFilterSepia",
            "snowViewFilterNostalgia", "snowViewFilterVintage",    "snowViewFilterWarm",
            "snowViewFilterCool",      "snowViewFilterFade",       "snowViewFilterVivid",
            "snowViewFilterNegative"};
        for (int i = 0; i < 10; ++i) {
            auto* card = new SnowViewFilterCardButton(filterGridHost);
            card->setObjectName(QString::fromLatin1(filterNames[static_cast<std::size_t>(i)]));
            filterButtons[static_cast<std::size_t>(i)] = card;
            filterGrid->addWidget(card, i / 2, i % 2);
            QObject::connect(card, &QAbstractButton::clicked, &q, [this, i] {
                selectFilterPreset(static_cast<SnowViewColorFilterPreset>(i));
            });
        }
        filterGrid->setRowStretch(5, 1);
        filterScrollArea->setWidget(filterGridHost);
        filterLayout->addWidget(filterScrollArea, 1);

        auto* intensityHeader = new QHBoxLayout;
        intensityHeader->setContentsMargins(0, 0, 0, 0);
        filterIntensityLabel = new QLabel(filterTaskPage);
        filterIntensityValueLabel = new QLabel(QStringLiteral("100%"), filterTaskPage);
        filterIntensityValueLabel->setObjectName(QStringLiteral("snowViewFilterIntensityValue"));
        filterIntensityValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        intensityHeader->addWidget(filterIntensityLabel, 1);
        intensityHeader->addWidget(filterIntensityValueLabel, 0);
        filterLayout->addLayout(intensityHeader);

        filterIntensitySlider = new AdSlider(filterTaskPage);
        filterIntensitySlider->setObjectName(QStringLiteral("snowViewFilterIntensitySlider"));
        filterIntensitySlider->setRange(0, 100);
        filterIntensitySlider->setSingleStep(1);
        filterIntensitySlider->setPageStep(10);
        filterIntensitySlider->setTracking(true);
        filterIntensitySlider->setWheelEnabled(true);
        filterIntensitySlider->setTooltipEnabled(false);
        filterIntensitySlider->setValue(100);
        filterLayout->addWidget(filterIntensitySlider);
        QObject::connect(filterIntensitySlider, &AdSlider::valueChanged, &q, [this](double val) {
            const int rounded = qRound(val);
            if (filterIntensityValueLabel)
                filterIntensityValueLabel->setText(QStringLiteral("%1%").arg(rounded));
            scheduleFilterPreview();
        });

        auto* filterFooter = new QHBoxLayout;
        filterFooter->setContentsMargins(0, 0, 0, 0);
        filterFooter->setSpacing(6);
        filterResetButton = new AdButton(filterTaskPage);
        filterResetButton->setObjectName(QStringLiteral("snowViewFilterReset"));
        filterResetButton->setIconRef(adqt::icons::antd::outlined::Undo());
        filterResetButton->setSizeClass(AdButton::SizeClass::Small);
        filterResetButton->setButtonStyle(AdButton::ButtonStyle::Text);
        filterResetButton->setReferenceIconSize({14, 14});
        filterResetButton->setFocusPolicy(Qt::StrongFocus);
        filterCancelButton = new AdButton(filterTaskPage);
        filterCancelButton->setObjectName(QStringLiteral("snowViewFilterCancel"));
        filterCancelButton->setSizeClass(AdButton::SizeClass::Small);
        filterCancelButton->setButtonStyle(AdButton::ButtonStyle::Text);
        filterCancelButton->setFocusPolicy(Qt::StrongFocus);
        filterApplyButton = new AdButton(filterTaskPage);
        filterApplyButton->setObjectName(QStringLiteral("snowViewFilterApply"));
        filterApplyButton->setSizeClass(AdButton::SizeClass::Small);
        filterApplyButton->setButtonStyle(AdButton::ButtonStyle::Solid);
        filterApplyButton->setAccentRole(AdButton::AccentRole::Primary);
        filterApplyButton->setFocusPolicy(Qt::StrongFocus);
        filterFooter->addWidget(filterResetButton);
        filterFooter->addStretch(1);
        filterFooter->addWidget(filterCancelButton);
        filterFooter->addWidget(filterApplyButton);
        filterLayout->addLayout(filterFooter);
        taskStack->addWidget(filterTaskPage);

        taskPane->hide();
        workLayout->addWidget(taskPane, 0);
        paneLayout->addWidget(workArea, 1);
        annotationDock = new QWidget(contentPane);
        annotationDock->setObjectName(QStringLiteral("snowViewAnnotationDock"));
        annotationDock->setFixedHeight(56);
        annotationDock->hide();
        paneLayout->addWidget(annotationDock);

        adjustPreviewTimer.setSingleShot(true);
        adjustPreviewTimer.setInterval(16);
        QObject::connect(&adjustPreviewTimer, &QTimer::timeout, &q,
                         [this] { applyAdjustPreviewNow(); });
        filterPreviewTimer.setSingleShot(true);
        filterPreviewTimer.setInterval(16);
        QObject::connect(&filterPreviewTimer, &QTimer::timeout, &q,
                         [this] { applyFilterPreviewNow(); });
        filmstrip = new QListWidget(contentPane);
        filmstrip->setObjectName(QStringLiteral("snowViewFilmstrip"));
        filmstrip->setViewMode(QListView::IconMode);
        filmstrip->setFlow(QListView::LeftToRight);
        filmstrip->setWrapping(false);
        filmstrip->setMovement(QListView::Static);
        filmstrip->setResizeMode(QListView::Adjust);
        filmstrip->setUniformItemSizes(true);
        filmstrip->setSpacing(6);
        filmstrip->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        filmstrip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        filmstrip->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        filmstrip->setSelectionMode(QAbstractItemView::SingleSelection);
        filmstrip->setIconSize(QSize(80, 56));
        filmstrip->installEventFilter(&q);
        filmstrip->viewport()->installEventFilter(&q);
        updateFilmstripMetrics();
        filmstrip->hide();
        paneLayout->addWidget(filmstrip);
        filmstripLazyTimer.setSingleShot(true);
        filmstripLazyTimer.setInterval(120);
        QObject::connect(&filmstripLazyTimer, &QTimer::timeout, &q,
                         [this] { requestVisibleFilmstripThumbnails(); });
        QObject::connect(filmstrip->horizontalScrollBar(), &QScrollBar::valueChanged, &q,
                         [this] { filmstripLazyTimer.start(); });
        QObject::connect(filmstrip->horizontalScrollBar(), &QScrollBar::rangeChanged, &q,
                         [this] { filmstripLazyTimer.start(); });
        metadataBar = new QLabel(contentPane);
        metadataBar->setObjectName(QStringLiteral("snowViewMetadataBar"));
        metadataBar->setContentsMargins(10, 4, 10, 4);
        metadataBar->hide();
        paneLayout->addWidget(metadataBar);
        modal->setContentWidget(contentPane);
        QObject::connect(filmstrip, &QListWidget::currentItemChanged, &q,
                         [this](QListWidgetItem* item, QListWidgetItem*) {
                             if (filmstripSyncing || !item)
                                 return;
                             navigateToFile(item->data(Qt::UserRole).toString());
                         });
        QObject::connect(&document, &ImageEditingDocument::baseImageChanged, &q, [this] {
            syncChrome();
            placeImageToolbar();
            refreshMetadata();
        });
        QObject::connect(modal, &AdModal::closeRequested, &q, [this](auto) { q.requestClose(); });
        QObject::connect(modal, &AdModal::windowInteractionStarted, &q,
                         [this] { beginWindowInteraction(); });
        QObject::connect(modal, &AdModal::windowInteractionFinished, &q,
                         [this] { endWindowInteraction(); });
        QObject::connect(host, &ScreenshotToolPaletteHost::visibleContentChanged, &q, [this] {
            // The shared window preserves a dragged/snapped anchor as its secondary row toggles.
            if (!manuallyPlaced || floatingSnapEdge != ToolbarSnapEdge::None)
                placeToolbar();
        });
        QObject::connect(floating, &ScreenshotFloatingToolPaletteWindow::dpiScaleCommitCompleted,
                         &q, [this] { placeToolbar(); });
        QObject::connect(host, &ScreenshotToolPaletteHost::dragStarted, &q, [this] {
            manuallyPlaced = true;
            draggingToolbar = true;
            floatingDragActive = true;
            floatingSnapEdge = ToolbarSnapEdge::None;
            rememberToolbarOffset();
        });
        QObject::connect(floating, &ScreenshotFloatingToolPaletteWindow::dragFinished, &q, [this] {
            const bool draggedByHandle = floatingDragActive;
            floatingDragActive = false;
            manuallyPlaced = true;
            draggingToolbar = false;
            if (annotationDockActive()) {
                // SnowView 1.6.9-0.5: the annotation bar stays docked above the filmstrip.
                manuallyPlaced = false;
                floatingSnapEdge = ToolbarSnapEdge::Bottom;
                placeToolbar();
            } else if (draggedByHandle) {
                snapFloatingToolbarToEdge();
            } else {
                floatingSnapEdge = ToolbarSnapEdge::None;
                rememberToolbarOffset();
            }
        });
        QObject::connect(palette, &ScreenshotToolPalette::imageEditingStripToolRequested, &q,
                         [this](ImageEditingMode mode) { drawing(mode); });
        QObject::connect(fit, &AdButton::clicked, canvas, [this] { canvas->fit(true); });
        QObject::connect(actual, &AdButton::clicked, canvas, &ImageEditingCanvas::actualSize);
        QObject::connect(saveButton, &AdButton::clicked, &q,
                         [this] { exportContent(ExportOperation::Save); });
        QObject::connect(saveAsButton, &AdButton::clicked, &q,
                         [this] { exportContent(ExportOperation::SaveAs); });
        QObject::connect(printButton, &AdButton::clicked, &q,
                         [this] { exportContent(ExportOperation::Print); });
        QObject::connect(copyButton, &AdButton::clicked, &q,
                         [this] { exportContent(ExportOperation::Copy); });
        // SnowView Rev0.1: base-image transform actions.
        QObject::connect(flipHorizontalButton, &AdButton::clicked, &q, [this] { flipImage(true); });
        QObject::connect(flipVerticalButton, &AdButton::clicked, &q, [this] { flipImage(false); });
        QObject::connect(rotateClockwiseButton, &AdButton::clicked, &q,
                         [this] { rotateImage(true); });
        QObject::connect(rotateCounterclockwiseButton, &AdButton::clicked, &q,
                         [this] { rotateImage(false); });
        QObject::connect(cropButton, &AdButton::clicked, &q, [this] { toggleCropMode(); });
        QObject::connect(cropSwapButton, &AdButton::clicked, &q, [this] {
            cropRatioSwapped = !cropRatioSwapped;
            applyCropRatioPreset();
        });
        QObject::connect(cropResetButton, &AdButton::clicked, &q, [this] {
            cropPreset = CropRatioPreset::Free;
            cropFillMode = CropFillMode::Auto;
            cropRatioSwapped = false;
            canvas->setCropAngleDegrees(0);
            syncCropFillUi();
            applyCropRatioPreset();
        });
        QObject::connect(cropAngleSlider, &AdSlider::valueChanged, &q,
                         [this](double value) { canvas->setCropAngleDegrees(qRound(value)); });
        QObject::connect(cropAngleInput, &AdInputNumber::valueChanged, &q,
                         [this](double value) { canvas->setCropAngleDegrees(qRound(value)); });
        QObject::connect(cropCancelButton, &AdButton::clicked, &q,
                         [this] { canvas->cancelCropRect(); });
        QObject::connect(cropApplyButton, &AdButton::clicked, &q, [this] { canvas->commitCrop(); });
        QObject::connect(adjustButton, &AdButton::clicked, &q, [this] { toggleAdjustMode(); });
        QObject::connect(adjustResetButton, &AdButton::clicked, &q,
                         [this] { resetAdjustSliders(); });
        QObject::connect(adjustCancelButton, &AdButton::clicked, &q,
                         [this] { exitAdjustMode(false); });
        QObject::connect(adjustApplyButton, &AdButton::clicked, &q,
                         [this] { exitAdjustMode(true); });
        QObject::connect(autoEnhanceButton, &AdButton::clicked, &q, [this] { autoEnhanceImage(); });
        QObject::connect(grayscaleButton, &AdButton::clicked, &q, [this] { toggleFilterMode(); });
        QObject::connect(filterResetButton, &AdButton::clicked, &q, [this] { resetFilterPane(); });
        QObject::connect(filterCancelButton, &AdButton::clicked, &q,
                         [this] { exitFilterMode(false); });
        QObject::connect(filterApplyButton, &AdButton::clicked, &q,
                         [this] { exitFilterMode(true); });
        canvas->cropRectChanged = [this](const QRect& rect, int angle) {
            updateCropReadout(rect, angle);
        };
        canvas->cropRectCommitted = [this](const QRectF& box, int angle) {
            applyCropRect(box, angle);
        };
        canvas->cropRectCancelled = [this] { drawing(ImageEditingCanvas::Mode::Pan); };
        QObject::connect(palette, &ScreenshotToolPalette::moveRequested, &q,
                         [this] { drawing(ImageEditingCanvas::Mode::Pan); });
        new ScreenshotStyleBinding(*palette, *canvas, &q);
        bindScreenshotCanvasOperations(palette, *canvas, &q);
        bindScreenshotCanvasToolRequests(*palette, q, [this](SnowCanvasTool tool) {
            drawing(ImageEditingCanvas::Mode::Draw);
            canvas->setCanvasTool(tool);
            if (tool == SnowCanvasTool::AutoFilter)
                autoFilter->validate();
        });
        palette->setDrawTemplateCallbacks(
            [this] { return document.runtime().serializeSelectedDrawTemplate(); },
            [this](const QByteArray& data) { canvas->insertDrawTemplate(data, canvas->center()); });
        QObject::connect(palette, &ScreenshotToolPalette::watermarkPreviewChanged, canvas,
                         &SnowCanvasWidget::previewCanvasWatermarkConfig);
        QObject::connect(palette, &ScreenshotToolPalette::spotlightPreviewChanged, canvas,
                         &SnowCanvasWidget::previewCanvasSpotlightConfig);
        QObject::connect(palette, &ScreenshotToolPalette::textStylePopupInteractionBegan, canvas,
                         &SnowCanvasWidget::beginTextStylePopupInteraction);
        QObject::connect(palette, &ScreenshotToolPalette::textStylePopupInteractionEnded, &q,
                         [this] { canvas->endTextStylePopupInteraction(surface); });
        QObject::connect(canvas, &SnowCanvasWidget::activeToolChanged, &q, [this] {
            angleWheelSteps.reset();
            if (canvas->mode() == ImageEditingCanvas::Mode::Draw)
                if (auto tool = paletteToolForCanvasTool(canvas->canvasTool()))
                    host->setActiveTool(*tool);
        });
        QObject::connect(canvas, &SnowCanvasWidget::styleToolbarStateChanged, &q,
                         [this] { syncPalette(); });
        QObject::connect(canvas, &SnowCanvasWidget::historyStateChanged, &q,
                         [this] { syncPalette(); });
        QObject::connect(&document, &ImageEditingDocument::changed, &q, [this] {
            pruneRecognitionSessions();
            syncPalette();
        });
        QObject::connect(&document, &ImageEditingDocument::baseImageChanged, &q, [this] {
            const QPointer<ImageEditingWindow> lifetime(&q);
            if (stripJob.isValid())
                cancelStripJob();
            if (!lifetime)
                return;
            const auto previous = session;
            if (previous) {
                previous->deactivate();
                if (!lifetime)
                    return;
                if (previous)
                    previous->cancelWorkflow();
                if (!lifetime)
                    return;
                if (previous)
                    previous->releaseTargetImage();
                if (session == previous)
                    session = nullptr;
            }
            autoFilter->resetSession();
            if (!lifetime)
                return;
            syncAvailability();
        });
        autoFilter->attachCanvas(canvas);
        QObject::connect(autoFilter, &ScreenshotAutoFilterController::availabilityChanged, palette,
                         &ScreenshotToolPalette::setAutoFilterAvailable);
        QObject::connect(palette, &ScreenshotToolPalette::autoFilterCategoryRequested, autoFilter,
                         &ScreenshotAutoFilterController::fillCategory);
        QObject::connect(autoFilter, &ScreenshotAutoFilterController::detectionFailed, &q,
                         [this](const QString& error) { message(error); });
        QObject::connect(canvas, &SnowCanvasWidget::angleAdjustmentTargetChanged, &q,
                         [this] { angleWheelSteps.reset(); });
        canvas->styleWheel = [this](const QWheelEvent& event) {
            return handleScreenshotStyleWheel(*palette, *canvas, event, angleWheelSteps);
        };
        canvas->historyRequested = [this](bool redo) { return undo(redo); };
        canvas->stripRequested = [this](auto strip, QPoint sample) { editStrip(strip, sample); };
        canvas->viewportChanged = [this] { syncRecognitionGeometry(); };
        QObject::connect(palette, &ScreenshotToolPalette::undoRequested, &q,
                         [this] { undo(false); });
        QObject::connect(palette, &ScreenshotToolPalette::redoRequested, &q,
                         [this] { undo(true); });
        new CanvasHistoryShortcuts(
            shortcuts, &q,
            [this](const auto&) {
                return !document.image().isNull() && !loading && !stripBusy &&
                       !canvas->hasActiveTextEditing() &&
                       !(colorSampling && colorSampling->active());
            },
            [this](const QString& action) {
                undo(action == QStringLiteral("redo"));
                return true;
            });
        WindowShortcutManager::Binding cancelStrip;
        cancelStrip.id = QStringLiteral("image-editing.cancel-strip");
        cancelStrip.keyCombinations = {QKeyCombination(Qt::Key_Escape)};
        cancelStrip.priority = WindowShortcutManager::StandardPriority::WindowCommand;
        cancelStrip.canActivate = [this](const auto&) { return canvas->stripDragActive(); };
        cancelStrip.activate = [this](const auto&) { return canvas->cancelStripDrag(); };
        static_cast<void>(shortcuts.addBinding(&q, std::move(cancelStrip)));
        bindCanvasDrawingPreferences(document.runtime(), q);
        reloadShortcuts();
        auto& storage = storage::ApplicationStorage::instance();
        if (storage.isInitialized()) {
            QObject::connect(
                &storage.configuration(), &storage::ConfigurationStore::valueChanged, &q,
                [this](const QString& key, const QJsonValue&) {
                    if (key == QStringLiteral("pin_to_screen/action_tools_layout")) {
                        palette->setActionToolsLayout(storage::ScreenshotToolbarSettings().layout(
                            storage::ScreenshotToolbarLayoutKind::PinnedActionTools));
                        placeToolbar();
                    } else if (key == QStringLiteral("screenshot_toolbar/layout")) {
                        palette->setToolbarLayout(storage::ScreenshotToolbarSettings().layout(
                            storage::ScreenshotToolbarLayoutKind::DrawingTools));
                        placeToolbar();
                    } else if (key == QStringLiteral("screenshot_ui/toolbar_size")) {
                        // The floating window commits its scale before this owner callback.
                        // Reanchor after that commit, rather than its intermediate host layout.
                        placeToolbar();
                    } else if (key.startsWith(QStringLiteral("drawing_shortcuts/")) ||
                               key.startsWith(QStringLiteral("screenshot_shortcuts/"))) {
                        reloadShortcuts();
                    }
                });
        }
        QObject::connect(
            palette, &ScreenshotToolPalette::canvasColorSamplingRequested, &q,
            [this](adqt::widgets::AdColorPicker* picker) { beginColorSampling(picker); });
        bindRecognition();
        QObject::connect(palette, &ScreenshotToolPalette::copyRequested, &q,
                         [this] { exportContent(ExportOperation::Copy); });
        QObject::connect(palette, &ScreenshotToolPalette::pinRequested, &q,
                         [this] { exportContent(ExportOperation::Pin); });
        QObject::connect(palette, &ScreenshotToolPalette::saveRequested, &q,
                         [this] { exportContent(ExportOperation::Save); });
        QObject::connect(palette, &ScreenshotToolPalette::saveAsRequested, &q,
                         [this] { exportContent(ExportOperation::SaveAs); });
        QObject::connect(palette, &ScreenshotToolPalette::printRequested, &q,
                         [this] { exportContent(ExportOperation::Print); });
        QObject::connect(palette, &ScreenshotToolPalette::cloudUploadRequested, &q,
                         [this] { exportContent(ExportOperation::Upload); });
#ifdef Q_OS_MACOS
        QObject::connect(palette, &ScreenshotToolPalette::airDropRequested, &q,
                         [this] { exportContent(ExportOperation::AirDrop); });
#endif
        WindowShortcutManager::Binding paste;
        paste.id = QStringLiteral("imageEditingPaste");
        for (const auto& sequence : QKeySequence::keyBindings(QKeySequence::Paste)) {
            if (sequence.count() == 1)
                paste.keyCombinations.append(sequence[0]);
        }
        paste.priority = WindowShortcutManager::StandardPriority::WindowCommand;
        paste.canActivate = [this](const auto& context) {
            const auto* receiver = qobject_cast<QWidget*>(context.receiver);
            return canPaste() && receiver &&
                   (receiver->window() == editorWindow || receiver->window() == floating) &&
                   !WindowShortcutManager::focusAcceptsTextInput(context.focusWidget) &&
                   !canvas->hasActiveTextEditing();
        };
        paste.activate = [this](const auto&) {
            q.paste();
            return true;
        };
        static_cast<void>(shortcuts.addBinding(&q, std::move(paste)));

        const auto addCropShortcut =
            [this](const char* id, QList<QKeyCombination> keys, Qt::KeyboardModifiers extraMods,
                   std::function<bool()> canRun, std::function<bool()> run) {
                WindowShortcutManager::Binding binding;
                binding.id = QString::fromLatin1(id);
                binding.keyCombinations = std::move(keys);
                binding.allowedAdditionalModifiers = extraMods;
                binding.priority = WindowShortcutManager::StandardPriority::WindowCommand;
                binding.canActivate = [this, canRun = std::move(canRun)](const auto& context) {
                    const auto* receiver = qobject_cast<QWidget*>(context.receiver);
                    return receiver &&
                           (receiver->window() == editorWindow || receiver->window() == floating) &&
                           !WindowShortcutManager::focusAcceptsTextInput(context.focusWidget) &&
                           !canvas->hasActiveTextEditing() && !shortcuts.inputSuspended() &&
                           !confirmation && !flattenConfirmation && canRun();
                };
                binding.activate = [run = std::move(run)](const auto&) { return run(); };
                static_cast<void>(shortcuts.addBinding(&q, std::move(binding)));
            };
        addCropShortcut(
            "snowViewCropToggle", {QKeyCombination(Qt::Key_C)}, Qt::NoModifier,
            [this] {
                return !document.image().isNull() && !loading && !stripBusy &&
                       !(colorSampling && colorSampling->active()) && !recognitionVisible;
            },
            [this] {
                toggleCropMode();
                return true;
            });
        addCropShortcut(
            "snowViewCropCommit", {QKeyCombination(Qt::Key_Return), QKeyCombination(Qt::Key_Enter)},
            Qt::KeypadModifier,
            [this] { return canvas->mode() == ImageEditingCanvas::Mode::CropRect; },
            [this] { return canvas->commitCrop(); });
        addCropShortcut(
            "snowViewCropCancel", {QKeyCombination(Qt::Key_Escape)}, Qt::NoModifier,
            [this] { return canvas->mode() == ImageEditingCanvas::Mode::CropRect; },
            [this] {
                canvas->cancelCropRect();
                return true;
            });
        addCropShortcut(
            "snowViewAdjustCommit",
            {QKeyCombination(Qt::Key_Return), QKeyCombination(Qt::Key_Enter)}, Qt::KeypadModifier,
            [this] { return adjustActive; },
            [this] {
                exitAdjustMode(true);
                return true;
            });
        addCropShortcut(
            "snowViewAdjustCancel", {QKeyCombination(Qt::Key_Escape)}, Qt::NoModifier,
            [this] { return adjustActive; },
            [this] {
                exitAdjustMode(false);
                return true;
            });
        addCropShortcut(
            "snowViewFilterCommit",
            {QKeyCombination(Qt::Key_Return), QKeyCombination(Qt::Key_Enter)}, Qt::KeypadModifier,
            [this] { return filterActive; },
            [this] {
                exitFilterMode(true);
                return true;
            });
        addCropShortcut(
            "snowViewFilterCancel", {QKeyCombination(Qt::Key_Escape)}, Qt::NoModifier,
            [this] { return filterActive; },
            [this] {
                exitFilterMode(false);
                return true;
            });
        addCropShortcut(
            "snowViewFilmstripPrev", {QKeyCombination(Qt::Key_Left)}, Qt::NoModifier,
            [this] {
                return canvas->mode() != ImageEditingCanvas::Mode::CropRect && !adjustActive &&
                       !filterActive && !document.image().isNull() && !loading && !stripBusy &&
                       filmstrip && filmstrip->count() > 1 &&
                       !(colorSampling && colorSampling->active());
            },
            [this] {
                stepFilmstrip(-1);
                return true;
            });
        addCropShortcut(
            "snowViewFilmstripNext", {QKeyCombination(Qt::Key_Right)}, Qt::NoModifier,
            [this] {
                return canvas->mode() != ImageEditingCanvas::Mode::CropRect && !adjustActive &&
                       !filterActive && !document.image().isNull() && !loading && !stripBusy &&
                       filmstrip && filmstrip->count() > 1 &&
                       !(colorSampling && colorSampling->active());
            },
            [this] {
                stepFilmstrip(1);
                return true;
            });
        retranslate();
    }
    bool canPaste() const {
        return modal->isOpen() && !closing && !loading && !choosingFiles && !stripBusy &&
               !exporter.busy() && !confirmation && !flattenConfirmation &&
               !shortcuts.inputSuspended() && !(colorSampling && colorSampling->active());
    }
    bool canImport() const {
        return !closing && !loading && !choosingFiles && document.image().isNull();
    }
    void chooseImages() {
        if (!canImport())
            return;
        choosingFiles = true;
        const QPointer<ImageEditingWindow> guard(&q);
        auto complete = [guard](QStringList paths) {
            if (!guard || guard->m_impl->closing)
                return;
            guard->m_impl->choosingFiles = false;
            guard->openFiles(paths);
        };
        if (services.chooseFiles) {
            services.chooseFiles(surface->window(), std::move(complete));
            return;
        }
        auto* dialog = new QFileDialog(surface->window());
        fileDialog = dialog;
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(ImageEditingWindow::tr("Add images"));
        dialog->setFileMode(QFileDialog::ExistingFiles);
        dialog->setNameFilter(imageFileFilter());
        QObject::connect(dialog, &QFileDialog::finished, &q,
                         [this, dialog, complete = std::move(complete)](int result) mutable {
                             fileDialog.clear();
                             complete(result == QDialog::Accepted ? dialog->selectedFiles()
                                                                  : QStringList{});
                         });
        dialog->open();
    }
    ~Impl() {
        filmstripQueue.cancel();
        if (editorWindow)
            editorWindow->removeEventFilter(&q);
        floating->removeEventFilter(&q);
        surface->removeEventFilter(&q);
        canvas->removeEventFilter(&q);
        if (filmstrip) {
            filmstrip->removeEventFilter(&q);
            if (filmstrip->viewport())
                filmstrip->viewport()->removeEventFilter(&q);
        }
        for (const auto& state : sessions)
            if (state.controller)
                delete state.controller;
        delete autoFilter;
        QObject::disconnect(canvas, nullptr, &q, nullptr);
        floating->setTransientOwnerWindow(nullptr);
        delete floating;
        QObject::disconnect(modal, nullptr, &q, nullptr);
        delete modal;
    }
    void reloadShortcuts() {
        for (const auto handle : commandBindings)
            static_cast<void>(shortcuts.removeBinding(handle));
        commandBindings.clear();
        const auto registerBindings = [this](const auto& settings, bool drawing) {
            for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
                if (!drawing &&
                    !QStringList{
                        QStringLiteral("table_recognition"), QStringLiteral("qr_code_recognition"),
                        QStringLiteral("text_recognition"), QStringLiteral("text_recognition_copy"),
                        QStringLiteral("text_translation"), QStringLiteral("copy_to_clipboard"),
                        QStringLiteral("save"), QStringLiteral("save_as_file"),
                        QStringLiteral("print"), QStringLiteral("upload_to_cloud"),
                        QStringLiteral("move_tool"), QStringLiteral("pin_to_screen")}
                         .contains(it.key()))
                    continue;
                WindowShortcutManager::Binding binding;
                binding.id = (drawing ? QStringLiteral("image-editing.drawing.")
                                      : QStringLiteral("image-editing.action.")) +
                             it.key();
                binding.shortcutBindings = it.value();
                binding.priority =
                    drawing ? WindowShortcutManager::StandardPriority::DrawingShortcut
                            : WindowShortcutManager::StandardPriority::ScreenshotShortcut;
                // SnowView 1.6.9-0.5: Save / Save As / Print / Copy live on the viewer toolbar,
                // not in the annotation palette, so their shortcuts run the export directly.
                // Ctrl+S overwrites the open file; Ctrl+Shift+S always asks for name/type/folder.
                const auto directExport = [](const QString& id) -> std::optional<ExportOperation> {
                    if (id == QStringLiteral("save"))
                        return ExportOperation::Save;
                    if (id == QStringLiteral("save_as_file"))
                        return ExportOperation::SaveAs;
                    if (id == QStringLiteral("print"))
                        return ExportOperation::Print;
                    if (id == QStringLiteral("copy_to_clipboard"))
                        return ExportOperation::Copy;
                    return std::nullopt;
                };
                const auto direct = drawing ? std::nullopt : directExport(it.key());
                binding.canActivate = [this, id = it.key(), drawing, direct](const auto& context) {
                    if (document.image().isNull() || loading || stripBusy || closing ||
                        (colorSampling && colorSampling->active()) ||
                        WindowShortcutManager::focusAcceptsTextInput(context.focusWidget) ||
                        canvas->hasActiveTextEditing())
                        return false;
                    if (direct)
                        return !exporter.busy();
                    if (id == snow_shot::shortcuts::kCycleAnnotationToolOptions &&
                        WindowShortcutManager::inputTargetsPopup(context))
                        return false;
                    return drawing ? palette->canActivateDrawingShortcut(id)
                                   : palette->canActivateScreenshotShortcut(id);
                };
                binding.activate = [this, id = it.key(), drawing, direct](const auto&) {
                    if (direct)
                        return exportContent(*direct);
                    if (id == QStringLiteral("text_recognition_copy")) {
                        activate(Session::Mode::Text, false,
                                 ScreenshotClipboardService::reservePublication(
                                     QApplication::clipboard()));
                        return true;
                    }
                    return drawing ? palette->activateDrawingShortcut(id)
                                   : palette->activateScreenshotShortcut(id);
                };
                commandBindings.append(shortcuts.addBinding(&q, std::move(binding)));
            }
        };
        registerBindings(storage::DrawingShortcutSettings().allShortcuts(), true);
        registerBindings(storage::ScreenshotShortcutSettings().allShortcuts(), false);
    }
    void cancelColorSampling() {
        ++colorGeneration;
        if (colorArtifact)
            colorArtifact->cancel();
        colorArtifact.reset();
        colorImage = {};
        if (colorSampling)
            colorSampling->end();
        canvas->setCursor(canvas->mode() == ImageEditingCanvas::Mode::Pan ? Qt::OpenHandCursor
                                                                          : Qt::CrossCursor);
    }
    void beginColorSampling(adqt::widgets::AdColorPicker* picker) {
        if (!picker || loading || stripBusy)
            return;
        cancelColorSampling();
        if (!colorSampling)
            colorSampling = std::make_unique<ScreenshotCanvasColorSamplingSession>(q);
        colorSampling->begin(picker, [this] { cancelColorSampling(); });
        canvas->setCursor(ScreenshotCanvasColorSamplerWindow::samplingCursor());
        canvas->setFocus();
        const auto source = document.exportSource();
        if (!source.isValid()) {
            cancelColorSampling();
            return;
        }
        colorArtifact = std::make_shared<ScreenshotExportArtifact>(source);
        const auto generation = colorGeneration;
        if (!colorArtifact->requestImage(&q, [this, generation](auto result) {
                if (generation != colorGeneration || closing)
                    return;
                colorImage = std::move(result.image);
                if (colorImage.isNull())
                    cancelColorSampling();
            }))
            cancelColorSampling();
    }
    bool colorEvent(QEvent* event) {
        if (!colorSampling || !colorSampling->active())
            return false;
        if (event->type() == QEvent::KeyPress) {
            if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
                cancelColorSampling();
            return true;
        }
        if (event->type() != QEvent::MouseMove && event->type() != QEvent::MouseButtonPress &&
            event->type() != QEvent::MouseButtonRelease)
            return event->type() == QEvent::Wheel || event->type() == QEvent::TabletPress ||
                   event->type() == QEvent::TabletMove || event->type() == QEvent::TabletRelease;
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::RightButton) {
            cancelColorSampling();
            return true;
        }
        const QPointF point = document.imagePixelAt(
            canvas->canvasToViewTransform().inverted().map(mouse->position()));
        const auto preview = ScreenshotCanvasColorSampler::previewFromPhysicalRaster(
            colorImage, colorImage.rect(), QPoint(qFloor(point.x()), qFloor(point.y())));
        if (!preview.isNull())
            colorSampling->updatePreview(preview, mouse->globalPosition().toPoint());
        else
            colorSampling->hidePreview();
        if (event->type() == QEvent::MouseButtonRelease && mouse->button() == Qt::LeftButton &&
            !preview.isNull())
            static_cast<void>(colorSampling->commit(preview, [this] { cancelColorSampling(); }));
        return true;
    }
    void showNotice(Notice value) {
        switch (value) {
        case Notice::Loading:
            message(ImageEditingWindow::tr("Loading image…"), AdMessage::Type::Loading);
            break;
        case Notice::LoadError:
            message(ImageEditingWindow::tr("The image could not be loaded"));
            break;
        case Notice::Exporting:
            message(ImageEditingWindow::tr("Exporting…"), AdMessage::Type::Loading);
            break;
        case Notice::Exported:
            message(ImageEditingWindow::tr("Export completed"), AdMessage::Type::Success);
            break;
        case Notice::None:
            message({});
            break;
        }
        notice = value;
    }
    void retranslate() {
        modal->setWindowTitle(QCoreApplication::translate("ImageEditingWindow", "Snow Shot"));
        floating->setWindowTitle(modal->windowTitle());
        fit->setToolTip(ImageEditingWindow::tr("Fit image to window"));
        fit->setAccessibleName(fit->toolTip());
        actual->setToolTip(ImageEditingWindow::tr("View at actual size (100%)"));
        actual->setAccessibleName(actual->toolTip());
        flipHorizontalButton->setToolTip(
            QCoreApplication::translate("ImageEditingWindow", "Flip horizontally"));
        flipHorizontalButton->setAccessibleName(flipHorizontalButton->toolTip());
        flipVerticalButton->setToolTip(
            QCoreApplication::translate("ImageEditingWindow", "Flip vertically"));
        flipVerticalButton->setAccessibleName(flipVerticalButton->toolTip());
        rotateClockwiseButton->setToolTip(
            QCoreApplication::translate("ImageEditingWindow", "Rotate clockwise"));
        rotateClockwiseButton->setAccessibleName(rotateClockwiseButton->toolTip());
        rotateCounterclockwiseButton->setToolTip(
            QCoreApplication::translate("ImageEditingWindow", "Rotate counterclockwise"));
        rotateCounterclockwiseButton->setAccessibleName(rotateCounterclockwiseButton->toolTip());
        cropButton->setToolTip(QCoreApplication::translate("ImageEditingWindow", "Crop image (C)"));
        cropButton->setAccessibleName(cropButton->toolTip());
        adjustButton->setToolTip(QCoreApplication::translate(
            "ImageEditingWindow", "Adjust brightness, contrast, saturation and sharpness"));
        adjustButton->setAccessibleName(adjustButton->toolTip());
        autoEnhanceButton->setToolTip(
            QCoreApplication::translate("ImageEditingWindow", "Auto enhance"));
        autoEnhanceButton->setAccessibleName(autoEnhanceButton->toolTip());
        grayscaleButton->setToolTip(
            QCoreApplication::translate("ImageEditingWindow", "Color filters"));
        grayscaleButton->setAccessibleName(grayscaleButton->toolTip());
        if (editWithButton) {
            editWithButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Edit with"));
            editWithButton->setAccessibleName(editWithButton->toolTip());
        }
        saveButton->setToolTip(QCoreApplication::translate("ImageEditingWindow", "Save (Ctrl+S)"));
        saveButton->setAccessibleName(saveButton->toolTip());
        saveAsButton->setToolTip(
            QCoreApplication::translate("ImageEditingWindow", "Save as (Ctrl+Shift+S)"));
        saveAsButton->setAccessibleName(saveAsButton->toolTip());
        printButton->setToolTip(QCoreApplication::translate("ImageEditingWindow", "Print"));
        printButton->setAccessibleName(printButton->toolTip());
        copyButton->setToolTip(QCoreApplication::translate("ImageEditingWindow", "Copy"));
        copyButton->setAccessibleName(copyButton->toolTip());
        if (cropTaskPage) {
            cropPaneTitle->setText(
                QCoreApplication::translate("ImageEditingWindow", "Crop & Straighten"));
            cropRatioLabel->setText(
                QCoreApplication::translate("ImageEditingWindow", "Aspect ratio"));
            cropAngleLabel->setText(
                QCoreApplication::translate("ImageEditingWindow", "Angle (1° step)"));
            cropFillLabel->setText(
                QCoreApplication::translate("ImageEditingWindow", "Extended canvas fill"));
            cropPresetButtons[0]->setText(
                QCoreApplication::translate("ImageEditingWindow", "Free"));
            cropPresetButtons[1]->setText(
                QCoreApplication::translate("ImageEditingWindow", "Original"));
            cropPresetButtons[2]->setText(QStringLiteral("1:1"));
            cropPresetButtons[3]->setText(QStringLiteral("4:3"));
            cropPresetButtons[4]->setText(QStringLiteral("16:9"));
            cropPresetButtons[5]->setText(QStringLiteral("3:2"));
            cropSwapButton->setText(
                QCoreApplication::translate("ImageEditingWindow", "Swap ratio"));
            cropSwapButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Swap width and height ratio"));
            cropSwapButton->setAccessibleName(cropSwapButton->toolTip());
            cropAngleSlider->setToolTip(QCoreApplication::translate(
                "ImageEditingWindow", "Rotate image under crop frame (-45° to +45°, 1° step)"));
            cropAngleSlider->setAccessibleName(cropAngleSlider->toolTip());
            cropAngleInput->setToolTip(QCoreApplication::translate(
                "ImageEditingWindow", "Image rotation angle (-180° to +180°, 1° step)"));
            cropAngleInput->setAccessibleName(cropAngleInput->toolTip());
            cropFillButtons[0]->setText(QCoreApplication::translate("ImageEditingWindow", "Auto"));
            cropFillButtons[1]->setText(QCoreApplication::translate("ImageEditingWindow", "White"));
            cropFillButtons[2]->setText(QCoreApplication::translate("ImageEditingWindow", "Empty"));
            cropFillButtons[0]->setToolTip(QCoreApplication::translate(
                "ImageEditingWindow", "White for JPEG/BMP, transparent for PNG"));
            cropFillButtons[1]->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Fill extended area with white"));
            cropFillButtons[2]->setToolTip(QCoreApplication::translate(
                "ImageEditingWindow", "Leave extended area transparent"));
            cropResetButton->setText(QCoreApplication::translate("ImageEditingWindow", "Reset"));
            cropResetButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Reset crop box"));
            cropCancelButton->setText(QCoreApplication::translate("ImageEditingWindow", "Cancel"));
            cropCancelButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Cancel crop (Esc)"));
            cropApplyButton->setText(QCoreApplication::translate("ImageEditingWindow", "Apply"));
            cropApplyButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Apply crop (Enter)"));
        }
        if (adjustTaskPage) {
            adjustPaneTitle->setText(
                QCoreApplication::translate("ImageEditingWindow", "Adjust image"));
            adjustNameLabels[0]->setText(
                QCoreApplication::translate("ImageEditingWindow", "Brightness"));
            adjustNameLabels[1]->setText(
                QCoreApplication::translate("ImageEditingWindow", "Contrast"));
            adjustNameLabels[2]->setText(
                QCoreApplication::translate("ImageEditingWindow", "Saturation"));
            adjustNameLabels[3]->setText(
                QCoreApplication::translate("ImageEditingWindow", "Sharpen"));
            adjustResetButton->setText(QCoreApplication::translate("ImageEditingWindow", "Reset"));
            adjustCancelButton->setText(
                QCoreApplication::translate("ImageEditingWindow", "Cancel"));
            adjustCancelButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Cancel adjust (Esc)"));
            adjustApplyButton->setText(QCoreApplication::translate("ImageEditingWindow", "Apply"));
            adjustApplyButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Apply adjust (Enter)"));
        }
        if (filterTaskPage) {
            filterPaneTitle->setText(
                QCoreApplication::translate("ImageEditingWindow", "Color filters"));
            const std::array<const char*, 10> labels = {
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Grayscale"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "B&W Contrast"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Sepia"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Nostalgia"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Vintage"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Warm"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Cool"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Fade"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Vivid"),
                QT_TRANSLATE_NOOP("ImageEditingWindow", "Negative"),
            };
            for (std::size_t i = 0; i < filterButtons.size(); ++i) {
                if (!filterButtons[i])
                    continue;
                const QString text = QCoreApplication::translate("ImageEditingWindow", labels[i]);
                filterButtons[i]->setText(text);
                filterButtons[i]->setToolTip(text);
                filterButtons[i]->setAccessibleName(text);
            }
            filterIntensityLabel->setText(
                QCoreApplication::translate("ImageEditingWindow", "Intensity"));
            filterResetButton->setText(QCoreApplication::translate("ImageEditingWindow", "Reset"));
            filterCancelButton->setText(
                QCoreApplication::translate("ImageEditingWindow", "Cancel"));
            filterCancelButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Cancel filter (Esc)"));
            filterApplyButton->setText(QCoreApplication::translate("ImageEditingWindow", "Apply"));
            filterApplyButton->setToolTip(
                QCoreApplication::translate("ImageEditingWindow", "Apply filter (Enter)"));
        }
        emptyState->title->setText(ImageEditingWindow::tr("Add images to start image editing"));
        emptyState->description->setText(
            ImageEditingWindow::tr("Drag image files here, or choose add images"));
        emptyState->setAccessibleName(emptyState->title->text());
        emptyState->setAccessibleDescription(emptyState->description->text());
        addImages->setText(ImageEditingWindow::tr("Add images"));
        addImages->setAccessibleName(addImages->text());
        dropHint->title->setText(ImageEditingWindow::tr("Drop images to edit"));
        dropHint->description->setText(ImageEditingWindow::tr("Open each image in its own window"));
        dropHint->setAccessibleName(dropHint->title->text());
        dropHint->setAccessibleDescription(dropHint->description->text());
        if (fileDialog) {
            fileDialog->setWindowTitle(ImageEditingWindow::tr("Add images"));
            fileDialog->setNameFilter(imageFileFilter());
        }
        if (notice != Notice::None)
            showNotice(notice);
        else if (errorSource)
            sourceError(errorSource);
        if (confirmation)
            translateConfirmation();
        if (flattenConfirmation)
            translateFlattenConfirmation();
        placeToolbar();
    }
    void message(QString text, AdMessage::Type type = AdMessage::Type::Error) {
        notice = Notice::None;
        errorSource = nullptr;
        if (text.isEmpty()) {
            if (statusMessage)
                statusMessage->close();
            statusMessage.clear();
            return;
        }
        AdMessage::Request request;
        request.key = QStringLiteral("imageEditingStatus");
        request.type = type;
        request.content = std::move(text);
        if (type == AdMessage::Type::Loading)
            request.durationMs = 0;
        statusMessage = AdMessageService::instance(surface->window())->open(std::move(request));
    }
    void sourceError(const char* source) {
        message(QCoreApplication::translate("ImageEditingWindow", source));
        errorSource = source;
    }
    void cancelLoading() {
        loadJob.cancel();
        if (loadArtifact)
            loadArtifact->cancel();
        loadArtifact.reset();
    }
    void syncChrome() {
        const bool showChrome = !document.image().isNull() || loading;
        if (imageToolbarScroll) {
            imageToolbarScroll->setVisible(showChrome);
            imageToolbarScroll->setEnabled(!loading);
        }
        if (annotationDock) {
            annotationDock->setVisible(showChrome);
            annotationDock->setEnabled(!loading);
        }
    }
    void setLoading(bool value) {
        loading = value;
        if (loading) {
            cancelStripJob();
            canvas->cancelStripDrag();
        }
        dropHint->hide();
        syncChrome();
        surface->setEnabled(!loading);
        floating->setEnabled(!loading && !stripBusy);
        // Keep the preview in the modal layout so loading never changes its geometry.
        if (loading) {
            show();
            showNotice(Notice::Loading);
        } else {
            showNotice(Notice::None);
        }
    }
    void beginWindowInteraction() {
        if (closing || windowInteractionActive)
            return;
        windowInteractionActive = true;
        cancelColorSampling();
        floating->cancelDrag();
        for (auto* picker : palette->findChildren<adqt::widgets::AdColorPicker*>())
            picker->setPopupVisible(false);
        for (auto* select : palette->findChildren<adqt::widgets::AdSelect*>())
            select->setPopupVisible(false);
        if (editWithButton) {
            for (auto* menu : editWithButton->findChildren<adqt::widgets::AdContextMenu*>())
                menu->hide();
        }
        floating->hide();
        for (auto* child : floating->findChildren<QWidget*>())
            if (child->isWindow())
                child->hide();
    }
    void beginImageToolbarDrag(const QPoint& globalPos) {
        if (!imageToolbar || !canvas)
            return;
        draggingImageToolbar = true;
        imageToolbarDragStartGlobal = globalPos;
        imageToolbarDragStartTopLeft = imageToolbar->pos();
        imageToolbar->raise();
    }
    void updateImageToolbarDrag(const QPoint& globalPos) {
        if (!draggingImageToolbar || !imageToolbar || !canvas || canvas->rect().isEmpty())
            return;
        constexpr int kSnapThreshold = 36;
        constexpr int kFreeMargin = 8;
        const QRect bounds = canvas->rect();
        const QPoint cursorLocal = canvas->mapFromGlobal(globalPos);
        const QPoint desired =
            imageToolbarDragStartTopLeft + (globalPos - imageToolbarDragStartGlobal);
        const QSize currentSize = imageToolbar->size();
        const int distTop = std::min(std::abs(desired.y() - bounds.top()),
                                     std::max(0, cursorLocal.y() - bounds.top()));
        const int distBottom =
            std::min(std::abs(bounds.bottom() - (desired.y() + currentSize.height())),
                     std::max(0, bounds.bottom() - cursorLocal.y()));
        const int distLeft = std::min(std::abs(desired.x() - bounds.left()),
                                      std::max(0, cursorLocal.x() - bounds.left()));
        const int distRight =
            std::min(std::abs(bounds.right() - (desired.x() + currentSize.width())),
                     std::max(0, bounds.right() - cursorLocal.x()));
        struct Candidate {
            ToolbarSnapEdge edge;
            int dist;
        };
        const std::array<Candidate, 4> candidates = {
            Candidate{ToolbarSnapEdge::Top, distTop},
            Candidate{ToolbarSnapEdge::Bottom, distBottom},
            Candidate{ToolbarSnapEdge::Left, distLeft},
            Candidate{ToolbarSnapEdge::Right, distRight},
        };
        const auto best = std::min_element(
            candidates.cbegin(), candidates.cend(),
            [](const Candidate& a, const Candidate& b) { return a.dist < b.dist; });
        if (best != candidates.cend() && best->dist <= kSnapThreshold) {
            imageToolbarEdge = best->edge;
            const bool horizontal =
                best->edge == ToolbarSnapEdge::Top || best->edge == ToolbarSnapEdge::Bottom;
            imageToolbar->setOrientation(horizontal ? Qt::Horizontal : Qt::Vertical);
            const QSize snappedSize = imageToolbar->size();
            if (horizontal) {
                const int span = std::max(1, bounds.width() - snappedSize.width() - 32);
                const int left = cursorLocal.x() - snappedSize.width() / 2 - 16;
                imageToolbarAnchor = std::clamp(static_cast<double>(left) / span, 0.0, 1.0);
            } else {
                const int span = std::max(1, bounds.height() - snappedSize.height() - 32);
                const int top = cursorLocal.y() - snappedSize.height() / 2 - 16;
                imageToolbarAnchor = std::clamp(static_cast<double>(top) / span, 0.0, 1.0);
            }
            placeImageToolbar();
            return;
        }
        imageToolbarEdge = ToolbarSnapEdge::None;
        imageToolbar->setOrientation(Qt::Horizontal);
        const QSize freeSize = imageToolbar->size();
        const int maxX = std::max(kFreeMargin, bounds.width() - freeSize.width() - kFreeMargin);
        const int maxY = std::max(kFreeMargin, bounds.height() - freeSize.height() - kFreeMargin);
        imageToolbarFreePos = QPoint(std::clamp(desired.x(), kFreeMargin, maxX),
                                     std::clamp(desired.y(), kFreeMargin, maxY));
        imageToolbar->move(imageToolbarFreePos);
        imageToolbar->raise();
    }
    void finishImageToolbarDrag(const QPoint& globalPos) {
        if (!draggingImageToolbar)
            return;
        updateImageToolbarDrag(globalPos);
        draggingImageToolbar = false;
        placeImageToolbar();
        placeToolbar();
    }
    void placeImageToolbar() {
        // SnowView 1.6.9-0.5: the image toolbar is a layout column fixed to the right edge.
        if (imageToolbar)
            imageToolbar->setOrientation(Qt::Vertical);
    }
    bool annotationDockActive() const {
        return annotationDock && annotationDock->isVisible() && !annotationDock->size().isEmpty();
    }
    void snapFloatingToolbarToEdge() {
        if (!editorWindow || !floating || !host) {
            rememberToolbarOffset();
            return;
        }
        const QRect anchorSurface = (surface && !surface->size().isEmpty())
                                        ? QRect(surface->mapToGlobal(QPoint(0, 0)), surface->size())
                                        : editorWindow->frameGeometry();
        const QRect mainRect =
            host->mainToolbarContentRect().translated(floating->contentPosition());
        if (mainRect.isEmpty() || anchorSurface.isEmpty()) {
            rememberToolbarOffset();
            return;
        }
        constexpr int kSnapThreshold = 44;
        const int distTop = std::abs(mainRect.top() - anchorSurface.top());
        const int distBottom = std::abs(anchorSurface.bottom() - mainRect.bottom());
        const int distLeft = std::abs(mainRect.left() - anchorSurface.left());
        const int distRight = std::abs(anchorSurface.right() - mainRect.right());
        struct Candidate {
            ToolbarSnapEdge edge;
            int dist;
        };
        const std::array<Candidate, 4> candidates = {
            Candidate{ToolbarSnapEdge::Top, distTop},
            Candidate{ToolbarSnapEdge::Bottom, distBottom},
            Candidate{ToolbarSnapEdge::Left, distLeft},
            Candidate{ToolbarSnapEdge::Right, distRight},
        };
        const auto best = std::min_element(
            candidates.cbegin(), candidates.cend(),
            [](const Candidate& a, const Candidate& b) { return a.dist < b.dist; });
        if (best != candidates.cend() && best->dist <= kSnapThreshold) {
            floatingSnapEdge = best->edge;
            if (best->edge == ToolbarSnapEdge::Top || best->edge == ToolbarSnapEdge::Bottom) {
                const int span = std::max(1, anchorSurface.width() - mainRect.width() - 24);
                floatingSnapAnchor = std::clamp(
                    static_cast<double>(mainRect.left() - (anchorSurface.left() + 12)) / span, 0.0,
                    1.0);
            } else {
                const int span = std::max(1, anchorSurface.height() - mainRect.height() - 24);
                floatingSnapAnchor = std::clamp(
                    static_cast<double>(mainRect.top() - (anchorSurface.top() + 12)) / span, 0.0,
                    1.0);
            }
            placeToolbar();
            return;
        }
        floatingSnapEdge = ToolbarSnapEdge::None;
        rememberToolbarOffset();
    }
    void endWindowInteraction() {
        if (!windowInteractionActive)
            return;
        windowInteractionActive = false;
        // Preserve edge snaps across move/resize; only reset free-floating manual offset.
        if (floatingSnapEdge == ToolbarSnapEdge::None) {
            manuallyPlaced = false;
        }
        placeImageToolbar();
        placeToolbar();
    }
    void placeToolbar() {
        if (!editorWindow || closing || placingToolbar || windowInteractionActive)
            return;
        const QScopedValueRollback<bool> placing(placingToolbar, true);
        if (!editorWindow->isVisible() || editorWindow->isMinimized() ||
            document.image().isNull()) {
            floating->cancelDrag();
            floating->hide();
            return;
        }
        if (draggingToolbar)
            return;
        auto* screen = editorWindow->screen();
        const auto frame = editorWindow->frameGeometry();
        const auto bounds = screen ? screen->geometry() : frame;
        floating->setPlacementContext(screen, bounds,
                                      screen ? pinnedScreenGeometry(*screen) : frame);
        floating->prepareForDisplay();
        const auto geometry = floating->placementSnapshot();
        if (!geometry.bottom.isValid())
            return;
        if (annotationDockActive()) {
            // SnowView 1.6.9-0.5: dock the main row in the strip above the filmstrip, centred
            // under the canvas; the option row opens above it over the canvas, or flips below
            // if expanding upward would clip past the top of the screen bounds.
            const auto& topLayout =
                geometry.top.mainToolbarContentRect.isEmpty() ? geometry.bottom : geometry.top;
            const auto& bottomLayout =
                geometry.bottom.mainToolbarContentRect.isEmpty() ? topLayout : geometry.bottom;
            const QRect probeMain = topLayout.mainToolbarContentRect;
            const int dockHeight = probeMain.height() + 12;
            if (dockHeight > 12 && annotationDock->height() != dockHeight)
                annotationDock->setFixedHeight(dockHeight);
            const QRect dockRect(annotationDock->mapToGlobal(QPoint(0, 0)), annotationDock->size());
            const QRect surfaceRect =
                (surface && !surface->size().isEmpty())
                    ? QRect(surface->mapToGlobal(QPoint(0, 0)), surface->size())
                    : dockRect;
            const int minLeft = dockRect.left() + 8;
            const int maxLeft = std::max(minLeft, dockRect.right() + 1 - 8 - probeMain.width());
            const int probeLeft =
                std::clamp(surfaceRect.left() + (surfaceRect.width() - probeMain.width()) / 2,
                           minLeft, maxLeft);
            const int probeTop = dockRect.top() + (dockRect.height() - probeMain.height()) / 2;
            const QPoint probePos = QPoint(probeLeft, probeTop) - probeMain.topLeft();
            const QRect probeOccupied =
                (topLayout.occupiedContentRect.isEmpty() ? probeMain
                                                         : topLayout.occupiedContentRect)
                    .translated(probePos);
            const bool above = !geometry.top.mainToolbarContentRect.isEmpty() &&
                               (probeOccupied.top() >= bounds.top() ||
                                geometry.bottom.mainToolbarContentRect.isEmpty());
            floating->setStyleToolbarAboveMain(above);
            floating->resetPhysicalSizeInvariant();
            const auto& chosen = above ? topLayout : bottomLayout;
            const QRect mainRect = chosen.mainToolbarContentRect;
            const int chosenMaxLeft =
                std::max(minLeft, dockRect.right() + 1 - 8 - mainRect.width());
            const int left =
                std::clamp(surfaceRect.left() + (surfaceRect.width() - mainRect.width()) / 2,
                           minLeft, chosenMaxLeft);
            const int top = dockRect.top() + (dockRect.height() - mainRect.height()) / 2;
            floating->moveContentTo(
                floating->constrainedContentPosition(QPoint(left, top) - mainRect.topLeft()));
        } else if (manuallyPlaced && floatingSnapEdge == ToolbarSnapEdge::None) {
            // Keep the user's main row fixed when secondary rows grow or change direction.
            const auto position =
                frame.topLeft() + toolbarOffset - host->mainToolbarContentRect().topLeft();
            floating->moveContentTo(floating->constrainedContentPosition(position));
        } else {
            // Anchor relative to surface for Top, Bottom, Left, or Right edge snaps.
            const QRect anchorSurface =
                (surface && !surface->size().isEmpty())
                    ? QRect(surface->mapToGlobal(QPoint(0, 0)), surface->size())
                    : frame;
            const auto& topLayout =
                geometry.top.mainToolbarContentRect.isEmpty() ? geometry.bottom : geometry.top;
            const auto& bottomLayout =
                geometry.bottom.mainToolbarContentRect.isEmpty() ? topLayout : geometry.bottom;
            constexpr int kSurfaceInset = 12;
            const ToolbarSnapEdge effectiveEdge = floatingSnapEdge == ToolbarSnapEdge::None
                                                      ? ToolbarSnapEdge::Bottom
                                                      : floatingSnapEdge;
            bool preferAbove = effectiveEdge == ToolbarSnapEdge::Bottom;
            if (effectiveEdge == ToolbarSnapEdge::Left || effectiveEdge == ToolbarSnapEdge::Right) {
                preferAbove = floatingSnapAnchor >= 0.5;
            }
            const auto& probeLayout = preferAbove ? topLayout : bottomLayout;
            const QRect probeMain = probeLayout.mainToolbarContentRect;
            const QRect probeOccupied = probeLayout.occupiedContentRect.isEmpty()
                                            ? probeMain
                                            : probeLayout.occupiedContentRect;
            int targetMainLeft =
                anchorSurface.left() + (anchorSurface.width() - probeMain.width()) / 2;
            int targetMainTop = anchorSurface.bottom() - kSurfaceInset - probeMain.height() + 1;
            if (effectiveEdge == ToolbarSnapEdge::Top) {
                const int span =
                    std::max(0, anchorSurface.width() - probeMain.width() - 2 * kSurfaceInset);
                targetMainLeft =
                    span > 0
                        ? anchorSurface.left() + kSurfaceInset + qRound(span * floatingSnapAnchor)
                        : anchorSurface.left() + (anchorSurface.width() - probeMain.width()) / 2;
                targetMainTop = anchorSurface.top() + kSurfaceInset;
                if (imageToolbar && imageToolbar->isVisible() &&
                    imageToolbarEdge == ToolbarSnapEdge::Top) {
                    const int imageBarBottom =
                        canvas->mapToGlobal(imageToolbar->geometry().bottomLeft()).y();
                    targetMainTop = std::max(targetMainTop, imageBarBottom + 8);
                }
            } else if (effectiveEdge == ToolbarSnapEdge::Bottom) {
                const int span =
                    std::max(0, anchorSurface.width() - probeMain.width() - 2 * kSurfaceInset);
                targetMainLeft =
                    span > 0
                        ? anchorSurface.left() + kSurfaceInset + qRound(span * floatingSnapAnchor)
                        : anchorSurface.left() + (anchorSurface.width() - probeMain.width()) / 2;
                targetMainTop = anchorSurface.bottom() + 1 - kSurfaceInset - probeMain.height();
                if (imageToolbar && imageToolbar->isVisible() &&
                    imageToolbarEdge == ToolbarSnapEdge::Bottom) {
                    const int imageBarTop =
                        canvas->mapToGlobal(imageToolbar->geometry().topLeft()).y();
                    targetMainTop = std::min(targetMainTop, imageBarTop - 8 - probeMain.height());
                }
            } else if (effectiveEdge == ToolbarSnapEdge::Left) {
                targetMainLeft = anchorSurface.left() + kSurfaceInset;
                const int span =
                    std::max(0, anchorSurface.height() - probeMain.height() - 2 * kSurfaceInset);
                targetMainTop =
                    span > 0
                        ? anchorSurface.top() + kSurfaceInset + qRound(span * floatingSnapAnchor)
                        : anchorSurface.top() + (anchorSurface.height() - probeMain.height()) / 2;
            } else {
                targetMainLeft = anchorSurface.right() + 1 - kSurfaceInset - probeMain.width();
                const int span =
                    std::max(0, anchorSurface.height() - probeMain.height() - 2 * kSurfaceInset);
                targetMainTop =
                    span > 0
                        ? anchorSurface.top() + kSurfaceInset + qRound(span * floatingSnapAnchor)
                        : anchorSurface.top() + (anchorSurface.height() - probeMain.height()) / 2;
            }
            const QPoint desiredPos = QPoint(targetMainLeft, targetMainTop) - probeMain.topLeft();
            const QRect shiftedOccupied = probeOccupied.translated(desiredPos);
            const bool useAbove = preferAbove ? (shiftedOccupied.top() >= bounds.top() ||
                                                 geometry.bottom.mainToolbarContentRect.isEmpty())
                                              : (shiftedOccupied.bottom() > bounds.bottom() &&
                                                 !geometry.top.mainToolbarContentRect.isEmpty());
            floating->setStyleToolbarAboveMain(useAbove);
            floating->resetPhysicalSizeInvariant();
            const auto& chosen = useAbove ? topLayout : bottomLayout;
            const auto& chosenMain = chosen.mainToolbarContentRect;
            const QPoint basePos = QPoint(targetMainLeft, targetMainTop) - chosenMain.topLeft();
            floating->moveContentTo(floating->constrainedContentPosition(basePos));
        }
        floating->show();
    }
    void rememberToolbarOffset() {
        if (editorWindow)
            toolbarOffset = floating->contentPosition() + host->mainToolbarContentRect().topLeft() -
                            editorWindow->frameGeometry().topLeft();
    }
    void show() {
        if (!modal->isOpen()) {
            auto* screen = QGuiApplication::screenAt(QCursor::pos());
            if (!screen)
                screen = QGuiApplication::primaryScreen();
            if (screen) {
                modal->setWindowScreen(screen);
                const auto available = screen->availableGeometry().size() - QSize(40, 40);
                modal->setWindowPreferredSize(QSize(1100, 660).boundedTo(available));
                modal->setWindowMinimumSize(QSize(900, 600).boundedTo(available));
            }
            if (annotationDock && !annotationDock->isHidden()) {
                floating->prepareForDisplay();
                const auto geometry = floating->placementSnapshot();
                const int dockHeight = geometry.top.mainToolbarContentRect.height() + 12;
                if (dockHeight > 12 && annotationDock->height() != dockHeight)
                    annotationDock->setFixedHeight(dockHeight);
            }
        }
        modal->present();
        if (editorWindow != surface->window()) {
            if (editorWindow)
                editorWindow->removeEventFilter(&q);
            editorWindow = surface->window();
            // Keep the toolbar native surface independent of the modal's content tree.
            // Reparenting that tree can destroy child HWNDs without hiding their QWidgets.
            floating->setTransientOwnerWindow(editorWindow);
            editorWindow->installEventFilter(&q);
            shortcuts.addScopeWindow(editorWindow);
            shortcuts.addScopeWindow(floating);
        }
        floating->prepareForDisplay();
        placeToolbar();
        if (auto* content = modal->contentWidget(); content && content->layout())
            content->layout()->activate();
    }
    void syncAvailability() {
        const auto providers =
            services.providers ? services.providers() : ScreenshotPinnedRecognitionProviders{};
        const auto cached = session                     ? session->cachedRecognitionResults()
                            : document.baseState() == 0 ? initialRecognition
                                                        : ScreenshotRecognitionResults{};
        const bool sized = screenshotOcrImageWithinPixelLimit(document.image().size());
        const auto textSession = sessions.value(document.baseState()).controller;
        palette->setOcrEnabled((sized && providers.recognition) || cached.text.has_value() ||
                               (textSession && textSession->hasTextResult()));
        palette->setTableEnabled((sized && providers.tableRecognition) ||
                                 !cached.tableEntries.isEmpty() || cached.table.has_value());
        palette->setQrEnabled((sized && providers.qrRecognition) || cached.qr.has_value());
        palette->setLatexState((sized && providers.tableRecognition) ||
                                   !cached.latexEntries.isEmpty() || cached.latex.has_value(),
                               session && session->busy(Session::Mode::Latex));
        palette->setImageConversionEnabled((sized && providers.tableRecognition) ||
                                           !cached.conversions.isEmpty());
    }
    void syncPalette() {
        if (session && session->active())
            return;
        palette->setHistoryState({document.canUndo(), document.canRedo()});
        palette->setStyleToolbarState(canvas->canvasStyleToolbarState());
        palette->setWatermarkConfig(canvas->canvasWatermarkConfig());
        palette->setSpotlightConfig(canvas->canvasSpotlightConfig());
    }
    void drawing(ImageEditingCanvas::Mode mode) {
        if (loading || stripBusy || document.image().isNull())
            return;
        angleWheelSteps.reset();
        if (adjustActive)
            exitAdjustMode(false);
        if (filterActive)
            exitFilterMode(false);
        if (mode != ImageEditingCanvas::Mode::CropRect && cropFlattenPending) {
            cropFlattenPending = false;
            cropFlattenSource = {};
            document.clearPreviewImage();
            canvas->setCanvasContentVisible(true);
        }
        cancelColorSampling();
        if (session)
            session->deactivate();
        translateWhenReady = false;
        stack->setCurrentWidget(canvas);
        static_cast<void>(canvas->resetEditingStatePreservingTool());
        if (mode == ImageEditingCanvas::Mode::CropRect) {
            cropPreset = CropRatioPreset::Free;
            cropFillMode = CropFillMode::Auto;
            cropRatioSwapped = false;
            canvas->setCropAspectRatio(std::nullopt);
            syncCropFillUi();
        }
        canvas->setMode(mode);
        palette->setImageEditingMode(mode);
        const bool cropRectActive = canvas->mode() == ImageEditingCanvas::Mode::CropRect;
        syncCropUiState(cropRectActive);
        fit->setEnabled(true);
        actual->setEnabled(true);
        if (mode == ImageEditingCanvas::Mode::Pan)
            host->setActiveTool(Tool::Move);
        else if (mode != ImageEditingCanvas::Mode::Draw)
            host->clearActiveTool();
        canvas->setFocus();
        syncAvailability();
        syncPalette();
        if (workArea && workArea->layout())
            workArea->layout()->activate();
        placeToolbar();
    }
    [[nodiscard]] QColor resolvedCropExtensionFillColor() const {
        if (cropFillMode == CropFillMode::White)
            return Qt::white;
        if (cropFillMode == CropFillMode::Transparent)
            return Qt::transparent;
        if (!currentFilePath.isEmpty()) {
            const auto fmt = snowViewFormatForPath(currentFilePath);
            if (fmt == snow::image::Format::jpeg || fmt == snow::image::Format::bmp)
                return Qt::white;
            if (fmt != snow::image::Format::unknown)
                return Qt::transparent;
        }
        const QImage& src = (cropFlattenPending && !cropFlattenSource.isNull()) ? cropFlattenSource
                                                                                : document.image();
        return (!src.isNull() && !src.hasAlphaChannel()) ? Qt::white : Qt::transparent;
    }
    void syncCropFillUi() {
        for (std::size_t i = 0; i < cropFillButtons.size(); ++i) {
            if (!cropFillButtons[i])
                continue;
            const bool selected = static_cast<CropFillMode>(i) == cropFillMode;
            cropFillButtons[i]->setChecked(selected);
            cropFillButtons[i]->setButtonStyle(selected ? AdButton::ButtonStyle::Solid
                                                        : AdButton::ButtonStyle::Text);
            cropFillButtons[i]->setAccentRole(selected ? AdButton::AccentRole::Primary
                                                       : AdButton::AccentRole::Neutral);
        }
        canvas->setCropExtensionFillColor(resolvedCropExtensionFillColor());
    }
    void syncTaskPaneVisibility() {
        const bool showCrop = canvas->mode() == ImageEditingCanvas::Mode::CropRect;
        const bool showAdjust = adjustActive && !showCrop;
        const bool showFilter = filterActive && !showCrop && !showAdjust;
        if (showCrop && taskStack && cropTaskPage)
            taskStack->setCurrentWidget(cropTaskPage);
        else if (showAdjust && taskStack && adjustTaskPage)
            taskStack->setCurrentWidget(adjustTaskPage);
        else if (showFilter && taskStack && filterTaskPage)
            taskStack->setCurrentWidget(filterTaskPage);
        if (taskPane) {
            taskPane->setVisible(showCrop || showAdjust || showFilter);
            if (workArea && workArea->layout())
                workArea->layout()->activate();
        }
        QTimer::singleShot(0, &q, [this] {
            placeImageToolbar();
            placeToolbar();
        });
    }
    void syncCropUiState(bool active) {
        if (cropButton) {
            cropButton->setChecked(active);
            cropButton->setButtonStyle(active ? AdButton::ButtonStyle::Solid
                                              : AdButton::ButtonStyle::Text);
            cropButton->setAccentRole(active ? AdButton::AccentRole::Primary
                                             : AdButton::AccentRole::Neutral);
        }
        syncTaskPaneVisibility();
        if (active)
            updateCropReadout(canvas->cropPixelRect(), canvas->cropAngleDegrees());
        for (std::size_t i = 0; i < cropPresetButtons.size(); ++i) {
            if (!cropPresetButtons[i])
                continue;
            const bool selected = active && static_cast<CropRatioPreset>(i) == cropPreset;
            cropPresetButtons[i]->setChecked(selected);
            cropPresetButtons[i]->setButtonStyle(selected ? AdButton::ButtonStyle::Solid
                                                          : AdButton::ButtonStyle::Text);
            cropPresetButtons[i]->setAccentRole(selected ? AdButton::AccentRole::Primary
                                                         : AdButton::AccentRole::Neutral);
        }
        if (cropSwapButton)
            cropSwapButton->setEnabled(active && cropPreset != CropRatioPreset::Free &&
                                       cropPreset != CropRatioPreset::Square);
    }
    void toggleCropMode() {
        if (loading || stripBusy || document.image().isNull())
            return;
        if (canvas->mode() == ImageEditingCanvas::Mode::CropRect) {
            drawing(ImageEditingCanvas::Mode::Pan);
            return;
        }
        confirmAnnotationFlattenThen([this](bool flatten) {
            cropFlattenPending = flatten;
            cropFlattenSource = flatten ? document.renderFlattenedBaseImage() : QImage();
            if (flatten) {
                if (cropFlattenSource.isNull()) {
                    cropFlattenPending = false;
                    return;
                }
                document.setPreviewImage(cropFlattenSource);
                canvas->setCanvasContentVisible(false);
            }
            drawing(ImageEditingCanvas::Mode::CropRect);
        });
    }
    void setCropRatioPreset(CropRatioPreset preset) {
        if (preset == cropPreset && preset != CropRatioPreset::Free)
            cropRatioSwapped = !cropRatioSwapped;
        else
            cropRatioSwapped = false;
        cropPreset = preset;
        applyCropRatioPreset();
    }
    void applyCropRatioPreset() {
        std::optional<double> ratio;
        const QSize imgSize = document.image().size();
        switch (cropPreset) {
        case CropRatioPreset::Free:
            ratio = std::nullopt;
            break;
        case CropRatioPreset::Original:
            if (imgSize.height() > 0)
                ratio = static_cast<double>(imgSize.width()) / imgSize.height();
            break;
        case CropRatioPreset::Square:
            ratio = 1.0;
            break;
        case CropRatioPreset::Ratio4x3:
            ratio = 4.0 / 3.0;
            break;
        case CropRatioPreset::Ratio16x9:
            ratio = 16.0 / 9.0;
            break;
        case CropRatioPreset::Ratio3x2:
            ratio = 3.0 / 2.0;
            break;
        }
        if (ratio && *ratio > 0.0 && cropRatioSwapped && cropPreset != CropRatioPreset::Square)
            ratio = 1.0 / *ratio;
        canvas->setCropAspectRatio(ratio);
        syncCropUiState(canvas->mode() == ImageEditingCanvas::Mode::CropRect);
        canvas->setFocus();
    }
    void updateCropReadout(const QRect& rect, int angleDegrees) {
        if (cropSizeLabel)
            cropSizeLabel->setText(
                QStringLiteral("%1 × %2 px").arg(rect.width()).arg(rect.height()));
        if (cropAngleInput) {
            const QSignalBlocker blocker(cropAngleInput);
            if (qRound(cropAngleInput->value()) != angleDegrees)
                cropAngleInput->setValue(angleDegrees);
        }
        if (cropAngleSlider) {
            const QSignalBlocker blocker(cropAngleSlider);
            const int clamped = std::clamp(angleDegrees, -45, 45);
            if (qRound(cropAngleSlider->value()) != clamped)
                cropAngleSlider->setValue(clamped);
        }
    }
    void applyCropRect(const QRectF& pixelBox, int angleDegrees) {
        if (stripBusy || loading || closing)
            return;
        const bool flatten = cropFlattenPending;
        const QImage base =
            flatten && !cropFlattenSource.isNull() ? cropFlattenSource : document.image();
        const QColor fillColor = resolvedCropExtensionFillColor();
        cropFlattenPending = false;
        cropFlattenSource = {};
        document.clearPreviewImage();
        canvas->setCanvasContentVisible(true);
        drawing(ImageEditingCanvas::Mode::Pan);
        if (base.isNull() || !pixelBox.isValid() || pixelBox.isEmpty())
            return;
        const QRect rounded(qRound(pixelBox.left()), qRound(pixelBox.top()),
                            std::clamp(qRound(pixelBox.width()), 1, 16384),
                            std::clamp(qRound(pixelBox.height()), 1, 16384));
        if (angleDegrees == 0 && rounded == base.rect() && !flatten)
            return;
        const int outW = rounded.width();
        const int outH = rounded.height();
        const bool wantTransparent = fillColor.alpha() == 0;
        QImage cropped;
        if (angleDegrees == 0 && base.rect().contains(rounded) &&
            (wantTransparent || !base.hasAlphaChannel())) {
            // Preserve bit-exact pixels and native format for axis-aligned sub-crops.
            cropped = base.copy(rounded);
        } else {
            const QImage::Format targetFormat =
                wantTransparent ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32;
            cropped = QImage(outW, outH, targetFormat);
            cropped.setDevicePixelRatio(base.devicePixelRatio());
            cropped.setColorSpace(base.colorSpace());
            cropped.fill(wantTransparent ? Qt::transparent : fillColor);
            {
                QPainter painter(&cropped);
                painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                painter.translate(-QPointF(rounded.topLeft()));
                if (angleDegrees != 0) {
                    const QPointF imgCenter(base.width() * 0.5, base.height() * 0.5);
                    painter.translate(imgCenter);
                    painter.rotate(static_cast<qreal>(angleDegrees));
                    painter.translate(-imgCenter);
                }
                painter.drawImage(QPointF(0.0, 0.0), base);
            }
            if (!wantTransparent && base.format() != targetFormat &&
                base.format() != QImage::Format_Invalid &&
                base.format() != QImage::Format_Indexed8 && base.format() != QImage::Format_Mono &&
                base.format() != QImage::Format_MonoLSB && !base.hasAlphaChannel()) {
                cropped = cropped.convertToFormat(base.format());
            }
        }
        if (!cropped.isNull()) {
            if (flatten)
                document.applyFlattenedBaseImage(std::move(cropped));
            else
                document.applyBaseImage(std::move(cropped));
            canvas->fit();
        }
    }
    void setStripBusy(bool busy) {
        stripBusy = busy;
        canvas->setEnabled(!busy);
        if (taskPane)
            taskPane->setEnabled(!busy);
        floating->setEnabled(!busy && !loading);
    }
    void cancelStripJob() {
        ++stripJobGeneration;
        stripJob.cancel();
        stripJob = {};
        if (stripBusy && !closing)
            setStripBusy(false);
    }
    bool submitStripJob(ScreenshotExportCoordinator::Work work,
                        std::function<SnowCanvasStripResult()> apply, qint64 workingBytes) {
        const auto generation = ++stripJobGeneration;
        const QPointer<ImageEditingWindow> guard(&q);
        setStripBusy(true);
        if (!guard || closing || generation != stripJobGeneration)
            return false;
        stripJob = ScreenshotExportCoordinator::shared().submit(
            &q, ScreenshotExportCoordinator::Priority::Foreground, std::move(work),
            [this, generation, apply = std::move(apply)](const auto& result) {
                if (closing || generation != stripJobGeneration)
                    return;
                const QPointer<ImageEditingWindow> lifetime(&q);
                stripJob = {};
                const auto applied = result.succeeded() ? apply() : SnowCanvasStripResult::Failed;
                if (!lifetime || closing || generation != stripJobGeneration)
                    return;
                setStripBusy(false);
                if (lifetime && applied != SnowCanvasStripResult::Applied &&
                    result.failureStage != ScreenshotExportFailureStage::Cancelled)
                    showStripError(applied);
            },
            workingBytes);
        if (stripJob.isValid())
            return true;
        setStripBusy(false);
        if (guard)
            showStripError();
        return false;
    }
    void showStripError(SnowCanvasStripResult result = SnowCanvasStripResult::Failed) {
        if (result == SnowCanvasStripResult::IntersectsFilter) {
            sourceError(QT_TRANSLATE_NOOP(
                "ImageEditingWindow",
                "Choose a strip that does not cross a brush mosaic or a rotated mosaic"));
            return;
        }
        sourceError(QT_TRANSLATE_NOOP("ImageEditingWindow", "The strip edit could not be applied"));
    }
    void editStrip(ImageEditingStrip strip, QPoint sample) {
        if (stripBusy || loading || closing || !strip.canApply(document.image().size()))
            return;
        auto result = std::make_shared<ImageEditingDocument::PreparedStrip>();
        const qint64 bytes = document.image().sizeInBytes();
        const qint64 estimate =
            strip.expands() ? bytes + std::min(bytes, std::numeric_limits<qint64>::max() - bytes)
                            : bytes;
        submitStripJob(
            [request = document.stripRequest(strip, sample), result](const auto& cancel) {
                *result = ImageEditingDocument::prepareStrip(
                    request, [&cancel] { return cancel.isCancellationRequested(); });
                return ScreenshotExportTaskResult{};
            },
            [this, result] { return document.applyStrip(std::move(*result)); }, estimate);
    }
    // SnowView Rev0.1: keep filmstrip selection synced with currentFilePath without re-triggering
    // navigation.
    void syncFilmstripSelection() {
        if (!filmstrip)
            return;
        filmstripSyncing = true;
        int matchRow = -1;
        if (!currentFilePath.isEmpty()) {
            const QString target = QFileInfo(currentFilePath).absoluteFilePath();
            for (int row = 0; row < filmstrip->count(); ++row) {
                if (QString::compare(filmstrip->item(row)->data(Qt::UserRole).toString(), target,
                                     Qt::CaseInsensitive) == 0) {
                    matchRow = row;
                    break;
                }
            }
        }
        if (matchRow >= 0)
            filmstrip->setCurrentRow(matchRow);
        filmstripSyncing = false;
    }
    void updateFilmstripMetrics() {
        if (!filmstrip)
            return;
        const QSize thumbSize = filmstrip->iconSize();
        const int textHeight = filmstrip->fontMetrics().height();
        const QSize itemSize(std::max(94, thumbSize.width() + 14),
                             thumbSize.height() + textHeight + 18);
        for (int row = 0; row < filmstrip->count(); ++row) {
            if (auto* item = filmstrip->item(row))
                item->setSizeHint(itemSize);
        }
        const int hbarHeight = filmstrip->horizontalScrollBar()
                                   ? filmstrip->horizontalScrollBar()->sizeHint().height()
                                   : 0;
        const int totalHeight = itemSize.height() + hbarHeight + filmstrip->frameWidth() * 2 + 12;
        if (filmstrip->height() != totalHeight)
            filmstrip->setFixedHeight(totalHeight);
    }
    void stepFilmstrip(int delta) {
        if (!filmstrip || filmstrip->count() <= 1)
            return;
        const int current = filmstrip->currentRow();
        const int next =
            std::clamp((current >= 0 ? current : 0) + delta, 0, filmstrip->count() - 1);
        if (next != current)
            if (auto* item = filmstrip->item(next))
                navigateToFile(item->data(Qt::UserRole).toString());
    }
    // SnowView Rev0.2: filmstrip of the current file's folder, asynchronously decoded with
    // snow_image so static Release builds render JPEG/WebP/HEIC/AVIF/JXL previews smoothly.
    // SnowView 1.6.9-0.5: nothing is read on the GUI thread. The folder listing runs on the export
    // pool; thumbnails are decoded only for the 50 images around the open one and for rows the
    // user scrolls into view.
    void refreshFilmstrip() {
        if (!filmstrip)
            return;
        if (currentFilePath.isEmpty()) {
            filmstripQueue.cancel();
            filmstripLazyTimer.stop();
            ++filmstripGeneration;
            filmstripSyncing = true;
            filmstrip->clear();
            filmstripDirPath.clear();
            filmstrip->hide();
            metadataBar->hide();
            filmstripSyncing = false;
            return;
        }
        const QFileInfo current(currentFilePath);
        const QString dirPath = current.absolutePath();
        if (!filmstripDirPath.isEmpty() &&
            QString::compare(filmstripDirPath, dirPath, Qt::CaseInsensitive) == 0 &&
            filmstrip->count() > 0) {
            syncFilmstripSelection();
            filmstrip->setVisible(filmstrip->count() > 1);
            refreshMetadata();
            requestFilmstripThumbnailsAround(filmstrip->currentRow());
            return;
        }
        filmstripQueue.cancel();
        filmstripLazyTimer.stop();
        const quint64 generation = ++filmstripGeneration;
        filmstripSyncing = true;
        filmstrip->clear();
        filmstripSyncing = false;
        filmstripDirPath = dirPath;
        refreshMetadata();
        auto listing = std::make_shared<QStringList>();
        const bool queued = filmstripQueue.enqueue(
            ScreenshotExportCoordinator::Priority::Foreground,
            [dirPath, listing](const auto& cancel) {
                static const QStringList filters{
                    QStringLiteral("*.png"),  QStringLiteral("*.jpg"),  QStringLiteral("*.jpeg"),
                    QStringLiteral("*.bmp"),  QStringLiteral("*.gif"),  QStringLiteral("*.webp"),
                    QStringLiteral("*.tif"),  QStringLiteral("*.tiff"), QStringLiteral("*.avif"),
                    QStringLiteral("*.heic"), QStringLiteral("*.heif"), QStringLiteral("*.jxl")};
                const QFileInfoList entries = QDir(dirPath).entryInfoList(
                    filters, QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
                listing->reserve(entries.size());
                for (const auto& entry : entries) {
                    if (cancel.isCancellationRequested())
                        break;
                    listing->append(entry.absoluteFilePath());
                }
                return ScreenshotExportTaskResult{};
            },
            [this, generation, listing](auto) {
                if (closing || generation != filmstripGeneration || !filmstrip)
                    return;
                populateFilmstrip(*listing);
            });
        if (!queued)
            filmstripDirPath.clear();
    }
    void populateFilmstrip(const QStringList& paths) {
        updateFilmstripMetrics();
        const QSize thumbSize = filmstrip->iconSize();
        const int textHeight = filmstrip->fontMetrics().height();
        const QSize itemSize(std::max(94, thumbSize.width() + 14),
                             thumbSize.height() + textHeight + 18);
        const QString currentPath = QFileInfo(currentFilePath).absoluteFilePath();
        filmstripSyncing = true;
        filmstrip->setUpdatesEnabled(false);
        int currentRow = -1;
        for (const QString& filePath : paths) {
            auto* item = new QListWidgetItem(filmstrip);
            const QString fileName = QFileInfo(filePath).fileName();
            item->setData(Qt::UserRole, filePath);
            item->setToolTip(fileName);
            item->setText(fileName);
            item->setSizeHint(itemSize);
            if (currentRow < 0 && QString::compare(filePath, currentPath, Qt::CaseInsensitive) == 0)
                currentRow = filmstrip->count() - 1;
        }
        filmstrip->setUpdatesEnabled(true);
        if (currentRow >= 0) {
            filmstrip->setCurrentRow(currentRow);
            filmstrip->scrollToItem(filmstrip->item(currentRow),
                                    QAbstractItemView::PositionAtCenter);
        }
        filmstripSyncing = false;
        filmstrip->setVisible(filmstrip->count() > 1);
        refreshMetadata();
        requestFilmstripThumbnailsAround(currentRow >= 0 ? currentRow : 0);
    }
    void requestFilmstripThumbnailsAround(int anchor) {
        if (!filmstrip || filmstrip->count() <= 1 || anchor < 0)
            return;
        const int before = kFilmstripInitialThumbnails / 2;
        requestFilmstripThumbnails(anchor - before,
                                   anchor + (kFilmstripInitialThumbnails - before) - 1, anchor);
    }
    void requestVisibleFilmstripThumbnails() {
        if (closing || !filmstrip || !filmstrip->isVisible() || filmstrip->count() <= 1)
            return;
        const QRect viewport = filmstrip->viewport()->rect();
        const int y = viewport.center().y();
        auto rowAt = [this, y](int x) {
            const QModelIndex index = filmstrip->indexAt(QPoint(x, y));
            return index.isValid() ? index.row() : -1;
        };
        int first = rowAt(viewport.left() + 4);
        int last = rowAt(viewport.right() - 4);
        if (first < 0)
            first = 0;
        if (last < 0)
            last = filmstrip->count() - 1;
        // A new scroll position supersedes decodes still waiting for the old one.
        filmstripQueue.cancel();
        ++filmstripThumbRound;
        constexpr int kMargin = 8;
        requestFilmstripThumbnails(first - kMargin, last + kMargin, (first + last) / 2);
        // Keep the neighbourhood of the open image complete (already decoded rows are skipped).
        requestFilmstripThumbnailsAround(filmstrip->currentRow());
    }
    void requestFilmstripThumbnails(int first, int last, int anchor) {
        if (!filmstrip || filmstrip->count() == 0)
            return;
        first = std::max(0, first);
        last = std::min(filmstrip->count() - 1, last);
        if (first > last)
            return;
        anchor = std::clamp(anchor, first, last);
        QVector<int> order;
        order.reserve(last - first + 1);
        order.append(anchor);
        for (int offset = 1; anchor - offset >= first || anchor + offset <= last; ++offset) {
            if (anchor + offset <= last)
                order.append(anchor + offset);
            if (anchor - offset >= first)
                order.append(anchor - offset);
        }
        const QSize thumbSize = filmstrip->iconSize();
        const qreal dpr = std::max<qreal>(1.0, filmstrip->devicePixelRatioF());
        const QSize pixelTarget(std::max(1, qRound(thumbSize.width() * dpr)),
                                std::max(1, qRound(thumbSize.height() * dpr)));
        const quint64 generation = filmstripGeneration;
        const auto round = static_cast<qulonglong>(filmstripThumbRound) + 1;
        for (const int idx : order) {
            auto* item = filmstrip->item(idx);
            if (!item || !item->icon().isNull() ||
                item->data(kFilmstripRequestedRole).toULongLong() == round)
                continue;
            item->setData(kFilmstripRequestedRole, round);
            const QString path = item->data(Qt::UserRole).toString();
            auto decoded = std::make_shared<QImage>();
            static_cast<void>(filmstripQueue.enqueue(
                ScreenshotExportCoordinator::Priority::Background,
                [path, pixelTarget, decoded](const auto& cancel) {
                    *decoded = snowViewDecodeThumbnail(
                        path, pixelTarget, [&cancel] { return cancel.isCancellationRequested(); });
                    return ScreenshotExportTaskResult{};
                },
                [this, generation, idx, path, dpr, decoded](auto) {
                    if (closing || generation != filmstripGeneration || !filmstrip || idx < 0 ||
                        idx >= filmstrip->count() || decoded->isNull())
                        return;
                    auto* targetItem = filmstrip->item(idx);
                    if (!targetItem || QString::compare(targetItem->data(Qt::UserRole).toString(),
                                                        path, Qt::CaseInsensitive) != 0)
                        return;
                    QPixmap pixmap = QPixmap::fromImage(*decoded);
                    pixmap.setDevicePixelRatio(dpr);
                    targetItem->setIcon(pixmap);
                }));
        }
    }
    // SnowView Rev0.1: one-line metadata for the current file under the filmstrip.
    void refreshMetadata() {
        if (!metadataBar)
            return;
        if (currentFilePath.isEmpty() || document.image().isNull()) {
            metadataBar->hide();
            return;
        }
        const QFileInfo info(currentFilePath);
        const QSize size = document.image().size();
        QString text =
            QStringLiteral("%1  •  %2 × %3 px  •  %4  •  %5")
                .arg(info.fileName(), QString::number(size.width()), QString::number(size.height()),
                     QLocale().formattedDataSize(info.size()),
                     info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
        if (filmstrip && filmstrip->count() > 1 && filmstrip->currentRow() >= 0)
            text += QStringLiteral("  •  ") +
                    QCoreApplication::translate("ImageEditingWindow", "%1 of %2")
                        .arg(filmstrip->currentRow() + 1)
                        .arg(filmstrip->count());
        metadataBar->setText(text);
        metadataBar->show();
    }
    void navigateToFile(const QString& path) {
        if (path.isEmpty() || QString::compare(path, currentFilePath, Qt::CaseInsensitive) == 0 ||
            closing)
            return;
        q.confirmDiscard([this, path](bool accepted) {
            if (closing)
                return;
            if (accepted)
                q.presentFile(path);
            else
                syncFilmstripSelection();
        });
    }
    void captureDiskFileStamp(const QString& path) {
        if (path.isEmpty()) {
            diskFileStamp = {};
            return;
        }
        const QFileInfo info(path);
        diskFileStamp = {info.lastModified(), info.size(), info.exists() && info.isFile()};
    }
    void refreshSavedFilmstripEntry(const QString& savedPath) {
        if (savedPath.isEmpty())
            return;
        const QFileInfo savedInfo(savedPath);
        if (!filmstrip || filmstripDirPath.isEmpty() ||
            QString::compare(savedInfo.absolutePath(), filmstripDirPath, Qt::CaseInsensitive) !=
                0) {
            filmstripDirPath.clear();
            refreshFilmstrip();
            return;
        }
        QListWidgetItem* match = nullptr;
        int matchRow = -1;
        for (int row = 0; row < filmstrip->count(); ++row) {
            auto* item = filmstrip->item(row);
            if (item && QString::compare(item->data(Qt::UserRole).toString(), savedPath,
                                         Qt::CaseInsensitive) == 0) {
                match = item;
                matchRow = row;
                break;
            }
        }
        if (!match) {
            filmstripDirPath.clear();
            refreshFilmstrip();
            return;
        }
        if (filmstrip->currentRow() != matchRow) {
            filmstripSyncing = true;
            filmstrip->setCurrentRow(matchRow);
            filmstripSyncing = false;
        }
        refreshMetadata();
        const QSize thumbSize = filmstrip->iconSize();
        const qreal dpr = std::max<qreal>(1.0, filmstrip->devicePixelRatioF());
        const QSize pixelTarget(std::max(1, qRound(thumbSize.width() * dpr)),
                                std::max(1, qRound(thumbSize.height() * dpr)));
        const quint64 generation = filmstripGeneration;
        auto decoded = std::make_shared<QImage>();
        static_cast<void>(filmstripQueue.enqueue(
            ScreenshotExportCoordinator::Priority::Background,
            [savedPath, pixelTarget, decoded](const auto& cancel) {
                *decoded = snowViewDecodeThumbnail(
                    savedPath, pixelTarget, [&cancel] { return cancel.isCancellationRequested(); });
                return ScreenshotExportTaskResult{};
            },
            [this, generation, matchRow, savedPath, dpr, decoded](auto) {
                if (closing || generation != filmstripGeneration || !filmstrip || matchRow < 0 ||
                    matchRow >= filmstrip->count() || decoded->isNull())
                    return;
                auto* targetItem = filmstrip->item(matchRow);
                if (!targetItem || QString::compare(targetItem->data(Qt::UserRole).toString(),
                                                    savedPath, Qt::CaseInsensitive) != 0)
                    return;
                QPixmap pixmap = QPixmap::fromImage(*decoded);
                pixmap.setDevicePixelRatio(dpr);
                targetItem->setIcon(pixmap);
            }));
    }
    adqt::widgets::AdContextMenu* createEditWithMenu() {
        if (!editWithButton || document.image().isNull() || loading || stripBusy || closing)
            return nullptr;
        auto* menu = new adqt::widgets::AdContextMenu(editWithButton);
        menu->setObjectName(QStringLiteral("snowViewEditWithMenu"));
        const QFileIconProvider iconProvider;
        const auto editors = snowViewDiscoverExternalEditors();
        for (const auto& editor : editors) {
            QIcon icon = iconProvider.icon(QFileInfo(editor.executablePath));
            if (icon.isNull())
                icon = adqt::icons::makeIcon(adqt::icons::antd::outlined::Edit());
            auto* action = menu->addAction(icon, editor.label);
            action->setObjectName(QStringLiteral("snowViewEditWith_") + editor.id);
            QObject::connect(action, &QAction::triggered, &q, [this, editor] {
                openInExternalEditor({editor.executablePath, editor.label, false});
            });
        }
        if (!editors.isEmpty())
            menu->addSeparator();
        auto* chooseApp = menu->addItem(
            QCoreApplication::translate("ImageEditingWindow", "Choose another app..."),
            adqt::icons::antd::outlined::AppstoreAdd());
        chooseApp->setObjectName(QStringLiteral("snowViewEditWithChooseApp"));
        QObject::connect(chooseApp, &QAction::triggered, &q, [this] {
            openInExternalEditor(
                {{},
                 QCoreApplication::translate("ImageEditingWindow", "Choose another app..."),
                 true});
        });
        return menu;
    }
    void launchExternalEditorNow(const ExternalEditorTarget& target, const QString& filePath) {
        if (filePath.isEmpty())
            return;
        const QString nativePath = QDir::toNativeSeparators(filePath);
        bool started = false;
        if (target.chooseAnotherApp) {
#ifdef Q_OS_WIN
            started =
                QProcess::startDetached(QStringLiteral("rundll32.exe"),
                                        {QStringLiteral("shell32.dll,OpenAs_RunDLL"), nativePath});
#endif
        } else if (!target.executablePath.isEmpty()) {
            started = QProcess::startDetached(target.executablePath, {nativePath});
        }
        if (!started)
            message(QCoreApplication::translate("ImageEditingWindow",
                                                "Could not launch external editor"));
    }
    void openInExternalEditor(ExternalEditorTarget target) {
        if (document.image().isNull() || loading || stripBusy || closing || exporter.busy() ||
            confirmation || flattenConfirmation || externalEditModal || externalReloadModal)
            return;
        if (!q.preparePendingEdits())
            return;
        if (currentFilePath.isEmpty()) {
            pendingExternalEditor = std::move(target);
            if (!exportContent(ExportOperation::SaveAs))
                pendingExternalEditor.reset();
            return;
        }
        if (!q.dirty()) {
            launchExternalEditorNow(target, currentFilePath);
            return;
        }
        auto* dialog = modal_window::createConfirmation(&q, surface->window());
        dialog->setObjectName(QStringLiteral("snowViewEditWithSaveModal"));
        externalEditModal = dialog;
        dialog->setWindowTitle(
            QCoreApplication::translate("ImageEditingWindow", "Save changes before opening?"));
        dialog->setText(QCoreApplication::translate(
            "ImageEditingWindow",
            "This image has unsaved changes. Save the file before opening it in the external "
            "editor?"));

        auto* footer = new QWidget;
        auto* footerLayout = new QHBoxLayout(footer);
        footerLayout->setContentsMargins(0, 0, 0, 0);
        footerLayout->setSpacing(8);
        auto* openOriginalBtn = new AdButton(
            QCoreApplication::translate("ImageEditingWindow", "Open original"), footer);
        openOriginalBtn->setObjectName(QStringLiteral("snowViewEditWithOpenOriginal"));
        auto* cancelBtn =
            new AdButton(QCoreApplication::translate("ImageEditingWindow", "Cancel"), footer);
        cancelBtn->setObjectName(QStringLiteral("snowViewEditWithCancel"));
        auto* saveAndOpenBtn = new AdButton(
            QCoreApplication::translate("ImageEditingWindow", "Save and open"), footer);
        saveAndOpenBtn->setObjectName(QStringLiteral("snowViewEditWithSaveAndOpen"));
        saveAndOpenBtn->setButtonStyle(AdButton::ButtonStyle::Solid);
        saveAndOpenBtn->setAccentRole(AdButton::AccentRole::Primary);
        saveAndOpenBtn->setDefault(true);
        saveAndOpenBtn->setAutoDefault(true);
        footerLayout->addWidget(openOriginalBtn);
        footerLayout->addStretch(1);
        footerLayout->addWidget(cancelBtn);
        footerLayout->addWidget(saveAndOpenBtn);
        dialog->setFooterWidget(footer);

        enum class Choice { Cancel, SaveAndOpen, OpenOriginal };
        auto choice = std::make_shared<Choice>(Choice::Cancel);
        QObject::connect(saveAndOpenBtn, &AdButton::clicked, dialog, [dialog, choice] {
            *choice = Choice::SaveAndOpen;
            dialog->accept();
        });
        QObject::connect(openOriginalBtn, &AdButton::clicked, dialog, [dialog, choice] {
            *choice = Choice::OpenOriginal;
            dialog->reject();
        });
        QObject::connect(cancelBtn, &AdButton::clicked, dialog, [dialog, choice] {
            *choice = Choice::Cancel;
            dialog->reject();
        });
        QObject::connect(dialog, &AdModal::finished, &q,
                         [this, target = std::move(target), choice](auto) mutable {
                             externalEditModal = nullptr;
                             if (closing)
                                 return;
                             if (*choice == Choice::SaveAndOpen) {
                                 pendingExternalEditor = std::move(target);
                                 if (!exportContent(ExportOperation::Save))
                                     pendingExternalEditor.reset();
                             } else if (*choice == Choice::OpenOriginal) {
                                 launchExternalEditorNow(target, currentFilePath);
                             }
                         });
        dialog->setOpen(true);
        dialog->setInitialFocusWidget(saveAndOpenBtn);
        saveAndOpenBtn->setFocus();
    }
    void checkExternalFileModified() {
        if (closing || loading || stripBusy || exporter.busy() || currentFilePath.isEmpty() ||
            !diskFileStamp.valid || confirmation || flattenConfirmation || externalEditModal ||
            externalReloadModal)
            return;
        const QFileInfo info(currentFilePath);
        if (!info.exists() || !info.isFile())
            return;
        if (info.lastModified() == diskFileStamp.lastModified && info.size() == diskFileStamp.size)
            return;
        diskFileStamp = {info.lastModified(), info.size(), true};
        if (!q.dirty()) {
            filmstripDirPath.clear();
            q.presentFile(currentFilePath);
            return;
        }
        auto* dialog = modal_window::createConfirmation(&q, surface->window());
        dialog->setObjectName(QStringLiteral("snowViewExternalReloadModal"));
        externalReloadModal = dialog;
        dialog->setWindowTitle(
            QCoreApplication::translate("ImageEditingWindow", "File changed on disk"));
        dialog->setText(QCoreApplication::translate(
            "ImageEditingWindow",
            "The image file was modified by another application. Reload it from disk and discard "
            "your unsaved changes?"));
        dialog->setAcceptText(QCoreApplication::translate("ImageEditingWindow", "Reload"));
        dialog->setRejectText(
            QCoreApplication::translate("ImageEditingWindow", "Keep current edits"));
        QObject::connect(dialog, &AdModal::finished, &q, [this](auto code) {
            externalReloadModal = nullptr;
            if (!closing && code == AdModal::DialogCode::Accepted && !currentFilePath.isEmpty()) {
                filmstripDirPath.clear();
                q.presentFile(currentFilePath);
            }
        });
        dialog->setOpen(true);
    }
    // SnowView Rev0.3: ask confirmation before flattening annotations when running base-raster
    // transforms/crop/adjust, keeping the pre-flatten vector layer undoable for 10 commands.
    void translateFlattenConfirmation() {
        if (!flattenConfirmation)
            return;
        flattenConfirmation->setWindowTitle(
            QCoreApplication::translate("ImageEditingWindow", "Flatten annotations?"));
        flattenConfirmation->setText(QCoreApplication::translate(
            "ImageEditingWindow",
            "This action applies to the flattened image. Existing annotations will be merged into "
            "the image and can still be undone back to editable layers within the next 10 "
            "commands."));
        flattenConfirmation->setAcceptText(
            QCoreApplication::translate("ImageEditingWindow", "Flatten and continue"));
        flattenConfirmation->setRejectText(
            QCoreApplication::translate("ImageEditingWindow", "Cancel"));
    }
    void confirmAnnotationFlattenThen(std::function<void(bool flatten)> action) {
        if (document.image().isNull() || loading || stripBusy || closing)
            return;
        if (!document.runtime().hasDocumentContent()) {
            action(false);
            return;
        }
        if (confirmation || flattenConfirmation)
            return;
        auto* dialog = modal_window::createConfirmation(&q, surface->window());
        dialog->setObjectName(QStringLiteral("snowViewFlattenConfirmModal"));
        flattenConfirmation = dialog;
        translateFlattenConfirmation();
        QObject::connect(dialog, &AdModal::finished, &q,
                         [this, action = std::move(action)](auto code) {
                             flattenConfirmation = nullptr;
                             if (!closing && code == AdModal::DialogCode::Accepted)
                                 action(true);
                         });
        dialog->setOpen(true);
        if (dialog->acceptButton()) {
            dialog->acceptButton()->setAutoDefault(true);
            dialog->acceptButton()->setDefault(true);
        }
        if (dialog->rejectButton()) {
            dialog->rejectButton()->setAutoDefault(false);
            dialog->rejectButton()->setDefault(false);
        }
    }
    void runBaseTransform(std::function<QImage(const QImage&)> transform) {
        confirmAnnotationFlattenThen([this, transform = std::move(transform)](bool flatten) {
            const QImage base = flatten ? document.renderFlattenedBaseImage() : document.image();
            if (base.isNull())
                return;
            QImage next = transform(base);
            if (next.isNull())
                return;
            if (flatten)
                document.applyFlattenedBaseImage(std::move(next));
            else
                document.applyBaseImage(std::move(next));
        });
    }
    void flipImage(bool horizontal) {
        runBaseTransform([horizontal](const QImage& base) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
            return base.flipped(horizontal ? Qt::Horizontal : Qt::Vertical);
#else
            return base.mirrored(horizontal, !horizontal);
#endif
        });
    }
    void rotateImage(bool clockwise) {
        runBaseTransform([clockwise](const QImage& base) {
            QTransform transform;
            transform.rotate(clockwise ? 90 : -90);
            return base.transformed(transform);
        });
    }
    // SnowView Rev0.3 (1.6.5-0.3): color & lightness adjustments apply directly to baseImage
    // beneath live annotations without flattening or showing a flatten modal.
    void applyColorBaseTransform(const std::function<QImage(const QImage&)>& transform) {
        if (document.image().isNull() || loading || stripBusy || closing)
            return;
        if (adjustActive)
            exitAdjustMode(false);
        if (filterActive)
            exitFilterMode(false);
        QImage next = transform(document.image());
        if (!next.isNull())
            document.applyBaseImage(std::move(next));
    }
    void autoEnhanceImage() {
        applyColorBaseTransform([](const QImage& base) { return snowViewAutoEnhancedImage(base); });
    }
    void syncAdjustButtonState() {
        if (!adjustButton)
            return;
        adjustButton->setChecked(adjustActive);
        adjustButton->setButtonStyle(adjustActive ? AdButton::ButtonStyle::Solid
                                                  : AdButton::ButtonStyle::Text);
        adjustButton->setAccentRole(adjustActive ? AdButton::AccentRole::Primary
                                                 : AdButton::AccentRole::Neutral);
    }
    void syncFilterButtonState() {
        if (!grayscaleButton)
            return;
        grayscaleButton->setChecked(filterActive);
        grayscaleButton->setButtonStyle(filterActive ? AdButton::ButtonStyle::Solid
                                                     : AdButton::ButtonStyle::Text);
        grayscaleButton->setAccentRole(filterActive ? AdButton::AccentRole::Primary
                                                    : AdButton::AccentRole::Neutral);
    }
    void resetAdjustSliders() {
        for (int i = 0; i < 4; ++i) {
            if (auto* slider = adjustSliders[static_cast<std::size_t>(i)]) {
                const QSignalBlocker blocker(slider);
                slider->setValue(0);
            }
            if (auto* label = adjustValueLabels[static_cast<std::size_t>(i)])
                label->setText(QStringLiteral("0"));
        }
        applyAdjustPreviewNow();
    }
    void scheduleAdjustPreview() {
        if (!adjustActive)
            return;
        adjustPreviewTimer.start();
    }
    void applyAdjustPreviewNow() {
        if (!adjustActive || adjustPreviewBase.isNull())
            return;
        const int b = adjustSliders[0] ? qRound(adjustSliders[0]->value()) : 0;
        const int c = adjustSliders[1] ? qRound(adjustSliders[1]->value()) : 0;
        const int s = adjustSliders[2] ? qRound(adjustSliders[2]->value()) : 0;
        const int sh = adjustSliders[3] ? qRound(adjustSliders[3]->value()) : 0;
        if (b == 0 && c == 0 && s == 0 && sh == 0) {
            document.clearPreviewImage();
            return;
        }
        document.setPreviewImage(snowViewAdjustedImage(adjustPreviewBase, b, c, s, sh));
    }
    void exitAdjustMode(bool apply) {
        if (!adjustActive)
            return;
        adjustPreviewTimer.stop();
        const QImage base = std::move(adjustBaseImage);
        const int b = adjustSliders[0] ? qRound(adjustSliders[0]->value()) : 0;
        const int c = adjustSliders[1] ? qRound(adjustSliders[1]->value()) : 0;
        const int s = adjustSliders[2] ? qRound(adjustSliders[2]->value()) : 0;
        const int sh = adjustSliders[3] ? qRound(adjustSliders[3]->value()) : 0;
        adjustActive = false;
        adjustBaseImage = {};
        adjustPreviewBase = {};
        document.clearPreviewImage();
        syncAdjustButtonState();
        syncTaskPaneVisibility();
        if (apply && !base.isNull() && (b != 0 || c != 0 || s != 0 || sh != 0)) {
            const QImage adjusted = snowViewAdjustedImage(base, b, c, s, sh);
            if (!adjusted.isNull())
                document.applyBaseImage(adjusted);
        }
        canvas->setFocus();
    }
    void toggleAdjustMode() {
        if (loading || stripBusy || document.image().isNull())
            return;
        if (adjustActive) {
            exitAdjustMode(false);
            return;
        }
        if (filterActive)
            exitFilterMode(false);
        const QImage base = document.image();
        if (base.isNull())
            return;
        if (canvas->mode() == ImageEditingCanvas::Mode::CropRect || isStripMode(canvas->mode()))
            drawing(ImageEditingCanvas::Mode::Pan);
        if (session)
            session->deactivate();
        cancelColorSampling();
        stack->setCurrentWidget(canvas);
        adjustBaseImage = base;
        const int maxSide = std::max(base.width(), base.height());
        adjustPreviewBase =
            maxSide > 1600 ? base.scaled(1600, 1600, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                           : base;
        adjustActive = true;
        resetAdjustSliders();
        syncAdjustButtonState();
        syncTaskPaneVisibility();
        if (adjustSliders[0])
            adjustSliders[0]->setFocus();
    }
    void refreshFilterThumbnails(const QImage& source) {
        if (source.isNull())
            return;
        const QImage thumb =
            source.scaled(108, 60, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        for (std::size_t i = 0; i < filterButtons.size(); ++i) {
            if (!filterButtons[i])
                continue;
            filterButtons[i]->setPreviewImage(
                snowViewApplyColorFilter(thumb, static_cast<SnowViewColorFilterPreset>(i), 100));
        }
    }
    void syncFilterCardsUi() {
        for (std::size_t i = 0; i < filterButtons.size(); ++i) {
            if (filterButtons[i])
                filterButtons[i]->setChecked(
                    filterActive && static_cast<SnowViewColorFilterPreset>(i) == filterPreset);
        }
    }
    void selectFilterPreset(SnowViewColorFilterPreset preset) {
        filterPreset = preset;
        syncFilterCardsUi();
        if (filterIntensitySlider && qRound(filterIntensitySlider->value()) == 0) {
            const QSignalBlocker blocker(filterIntensitySlider);
            filterIntensitySlider->setValue(100);
            if (filterIntensityValueLabel)
                filterIntensityValueLabel->setText(QStringLiteral("100%"));
        }
        applyFilterPreviewNow();
    }
    void resetFilterPane() {
        filterPreset = SnowViewColorFilterPreset::Grayscale;
        if (filterIntensitySlider) {
            const QSignalBlocker blocker(filterIntensitySlider);
            filterIntensitySlider->setValue(100);
        }
        if (filterIntensityValueLabel)
            filterIntensityValueLabel->setText(QStringLiteral("100%"));
        syncFilterCardsUi();
        applyFilterPreviewNow();
    }
    void scheduleFilterPreview() {
        if (!filterActive)
            return;
        filterPreviewTimer.start();
    }
    void applyFilterPreviewNow() {
        if (!filterActive || filterPreviewBase.isNull())
            return;
        const int intensity = filterIntensitySlider ? qRound(filterIntensitySlider->value()) : 100;
        if (intensity <= 0) {
            document.clearPreviewImage();
            return;
        }
        document.setPreviewImage(
            snowViewApplyColorFilter(filterPreviewBase, filterPreset, intensity));
    }
    void exitFilterMode(bool apply) {
        if (!filterActive)
            return;
        filterPreviewTimer.stop();
        const QImage base = std::move(filterBaseImage);
        const auto preset = filterPreset;
        const int intensity = filterIntensitySlider ? qRound(filterIntensitySlider->value()) : 100;
        filterActive = false;
        filterBaseImage = {};
        filterPreviewBase = {};
        document.clearPreviewImage();
        syncFilterCardsUi();
        syncFilterButtonState();
        syncTaskPaneVisibility();
        if (apply && !base.isNull() && intensity > 0) {
            const QImage filtered = snowViewApplyColorFilter(base, preset, intensity);
            if (!filtered.isNull())
                document.applyBaseImage(filtered);
        }
        canvas->setFocus();
    }
    void toggleFilterMode() {
        if (loading || stripBusy || document.image().isNull())
            return;
        if (filterActive) {
            exitFilterMode(false);
            return;
        }
        if (adjustActive)
            exitAdjustMode(false);
        const QImage base = document.image();
        if (base.isNull())
            return;
        if (canvas->mode() == ImageEditingCanvas::Mode::CropRect || isStripMode(canvas->mode()))
            drawing(ImageEditingCanvas::Mode::Pan);
        if (session)
            session->deactivate();
        cancelColorSampling();
        stack->setCurrentWidget(canvas);
        filterBaseImage = base;
        const int maxSide = std::max(base.width(), base.height());
        filterPreviewBase =
            maxSide > 1600 ? base.scaled(1600, 1600, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                           : base;
        refreshFilterThumbnails(filterPreviewBase);
        filterActive = true;
        resetFilterPane();
        syncFilterButtonState();
        syncTaskPaneVisibility();
        if (filterButtons[0])
            filterButtons[0]->setFocus();
    }
    bool undo(bool redo) {
        if (stripBusy || loading || closing)
            return false;
        canvas->cancelStripDrag();
        if (adjustActive)
            exitAdjustMode(false);
        if (filterActive)
            exitFilterMode(false);
        if (session && session->active()) {
            if (session->tableModeActive()) {
                if (redo)
                    session->redoTableEdit();
                else
                    session->undoTableEdit();
            } else if (redo) {
                session->redoTextEdit();
            } else {
                session->undoTextEdit();
            }
            return true;
        }
        const QPointer<ImageEditingWindow> lifetime(&q);
        if (canvas->mode() == ImageEditingCanvas::Mode::CropRect)
            drawing(ImageEditingCanvas::Mode::Pan);
        static_cast<void>(canvas->resetEditingStatePreservingTool());
        if (!lifetime || closing)
            return false;
        auto transition = document.historyTransition(redo);
        if (transition.flattenBoundary || transition.baseEdit ||
            transition.state == transition.nextState) {
            const bool applied = document.applyHistoryTransition(std::move(transition));
            if (lifetime)
                syncPalette();
            return applied;
        }
        const qint64 bytes = transition.sourceImage.sizeInBytes();
        const qint64 extra = redo ? (transition.delta.strip.expands() ? bytes : 0)
                                  : transition.delta.removed.sizeInBytes();
        const qint64 estimate = bytes + std::min(extra, std::numeric_limits<qint64>::max() - bytes);
        auto result =
            std::make_shared<ImageEditingDocument::HistoryTransition>(std::move(transition));
        return submitStripJob(
            [result](const auto& cancel) {
                ImageEditingDocument::prepareHistoryTransition(
                    *result, [&cancel] { return cancel.isCancellationRequested(); });
                return ScreenshotExportTaskResult{};
            },
            [this, result] {
                return document.applyHistoryTransition(std::move(*result))
                           ? SnowCanvasStripResult::Applied
                           : SnowCanvasStripResult::Failed;
            },
            estimate);
    }
    void bindRecognition();
    void activate(Session::Mode mode, bool translate = false,
                  ScreenshotClipboardService::PublicationId copySourceOnReady = 0);
    Session* ensureSession();
    void pruneRecognitionSessions(bool replaceDocument = false) {
        for (auto it = sessions.begin(); it != sessions.end();) {
            if (!replaceDocument && it->controller && document.retainsBaseHistoryState(it.key())) {
                ++it;
                continue;
            }
            const auto retired = it->controller;
            if (retired)
                retired->retireContentAttachment();
            it = sessions.erase(it);
            if (retired) {
                if (session == retired)
                    session = nullptr;
                QObject::disconnect(retired, nullptr, &q, nullptr);
                // A history mutation can arrive through a session callback. Retire its
                // ownership now, then let destruction cancel work off that callback stack.
                retired->deleteLater();
            }
        }
    }
    ScreenshotRecognitionWindow* ensureRecognitionView();
    void syncRecognitionGeometry();
    void syncRecognitionDisplay();
    [[nodiscard]] bool showsRecognitionImage() const;
    bool routeRecognitionViewportEvent(QObject* watched, QEvent* event);
    QByteArray recognitionCheckpoint(Session* target) const {
        if (!target)
            return {};
        return target->contentCheckpoints().value(target->activeContentKey());
    }
    bool exportContent(ExportOperation operation,
                       ScreenshotRecognitionCopy intent = ScreenshotRecognitionCopy::Result);
    void translateConfirmation() {
        confirmation->setWindowTitle(ImageEditingWindow::tr("Discard changes?"));
        confirmation->setText(ImageEditingWindow::tr("This editing window has unsaved changes"));
        confirmation->setAcceptText(ImageEditingWindow::tr("Discard changes"));
        confirmation->setRejectText(ImageEditingWindow::tr("Continue editing"));
    }
};

bool ImageEditingWindow::Impl::showsRecognitionImage() const {
    return recognitionVisible && recognitionView && session && session->active() &&
           session->mode() == Session::Mode::Text &&
           (session->showOriginalImage() || recognitionView->showsOcrLayer());
}

void ImageEditingWindow::Impl::syncRecognitionGeometry() {
    if (!recognitionVisible || !recognitionView)
        return;
    const QRect viewport = canvas->rect();
    const auto bounds = canvas->canvasToViewTransform().inverted().mapRect(QRectF(viewport));
    static_cast<void>(recognitionView->updateSelectionGeometry(viewport, bounds));
}

void ImageEditingWindow::Impl::syncRecognitionDisplay() {
    const bool showImage = showsRecognitionImage();
    const bool showFiltered = showImage && !session->showOriginalImage();
    canvas->setRecognitionDisplay(recognitionVisible, !recognitionVisible || showImage,
                                  showFiltered);
    const bool showToolbar = !document.image().isNull() && (!recognitionVisible || showImage);
    // SnowView 1.6.9-0.5: the docked column stays in place; only its image tools follow the view.
    imageToolbarScroll->setVisible(!document.image().isNull());
    for (auto* button : {flipHorizontalButton, flipVerticalButton, rotateClockwiseButton,
                         rotateCounterclockwiseButton})
        if (button)
            button->setEnabled(showToolbar);
    if (cropButton)
        cropButton->setEnabled(!recognitionVisible);
    if (adjustButton)
        adjustButton->setEnabled(!recognitionVisible);
    if (grayscaleButton)
        grayscaleButton->setEnabled(!recognitionVisible);
    if (autoEnhanceButton)
        autoEnhanceButton->setEnabled(!recognitionVisible);
    fit->setEnabled(!recognitionVisible || showImage);
    actual->setEnabled(!recognitionVisible || showImage);
}

bool ImageEditingWindow::Impl::routeRecognitionViewportEvent(QObject* watched, QEvent* event) {
    const auto* widget = qobject_cast<QWidget*>(watched);
    if (!showsRecognitionImage() || !widget ||
        (widget != recognitionView && !recognitionView->isAncestorOf(widget)))
        return false;
    if (event->type() == QEvent::Wheel) {
        const auto* wheelEvent = static_cast<QWheelEvent*>(event);
        const QPointF position = canvas->mapFromGlobal(wheelEvent->globalPosition());
        QWheelEvent forwarded(position, wheelEvent->globalPosition(), wheelEvent->pixelDelta(),
                              wheelEvent->angleDelta(), wheelEvent->buttons(),
                              wheelEvent->modifiers(), wheelEvent->phase(), wheelEvent->inverted(),
                              wheelEvent->source(), wheelEvent->pointingDevice());
        QCoreApplication::sendEvent(canvas, &forwarded);
    } else if (event->type() == QEvent::MouseButtonPress ||
               event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseMove) {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        const bool middle = event->type() == QEvent::MouseMove
                                ? mouse->buttons().testFlag(Qt::MiddleButton)
                                : mouse->button() == Qt::MiddleButton;
        if (!middle)
            return false;
        const QPointF position = canvas->mapFromGlobal(mouse->globalPosition());
        QMouseEvent forwarded(mouse->type(), position, canvas->mapTo(canvas->window(), position),
                              mouse->globalPosition(), mouse->button(), mouse->buttons(),
                              mouse->modifiers(), mouse->pointingDevice());
        QCoreApplication::sendEvent(canvas, &forwarded);
    } else {
        return false;
    }
    event->accept();
    return true;
}

ScreenshotRecognitionWindow* ImageEditingWindow::Impl::ensureRecognitionView() {
    if (!recognitionView) {
        ScreenshotRecognitionWindowActions actions;
        actions.handleCancel = [this] { drawing(ImageEditingCanvas::Mode::Pan); };
        actions.handleTextEdited = [this](const QString& text) {
            if (session && session->ownsContentAttachment())
                session->setTextDraft(text);
        };
        actions.handleUndoTextEdit = [this] { undo(false); };
        actions.handleRedoTextEdit = [this] { undo(true); };
        actions.handleTableCommandStateChanged = [this](const auto& state) {
            if (session && session->ownsContentAttachment())
                session->handleTableCommandState(state);
        };
        recognitionView = new ScreenshotRecognitionWindow(
            actions, canvas, ScreenshotRecognitionWindow::PresentationMode::EmbeddedChild,
            &shortcuts);
        recognitionView->setObjectName(QStringLiteral("imageEditingRecognition"));
        recognitionView->setOriginalImagePreviewSuppressed(true);
        recognitionView->setEmbeddedPointerEventHandler([this](QObject* watched, QEvent* event) {
            return routeRecognitionViewportEvent(watched, event);
        });
        recognitionView->setTextSelectionFocusPreserver([this](QWidget* widget) {
            return widget && (widget->window() == floating || widget == imageToolbar ||
                              imageToolbar->isAncestorOf(widget));
        });
        QObject::connect(recognitionView, &ScreenshotRecognitionWindow::resultPageChanged, &q,
                         [this] { syncRecognitionDisplay(); });
        QObject::connect(
            recognitionView, &ScreenshotRecognitionWindow::embeddedContextMenuRequested, &q,
            [this](const QPoint& global) {
                if (!recognitionView->boxSelectionEnabled())
                    return;
                QContextMenuEvent event(QContextMenuEvent::Other,
                                        recognitionView->mapFromGlobal(global), global);
                QCoreApplication::sendEvent(recognitionView, &event);
            });
    }
    ScreenshotRecognitionWindow::Config config;
    config.presentationMode = ScreenshotRecognitionWindow::PresentationMode::EmbeddedChild;
    config.screen = surface->screen();
    config.geometry = canvas->rect();
    config.canvasSelection =
        canvas->canvasToViewTransform().inverted().mapRect(QRectF(config.geometry));
    config.transientOwner = surface->window();
    static_cast<void>(recognitionView->present(config));
    return recognitionView;
}

Session* ImageEditingWindow::Impl::ensureSession() {
    const auto providers =
        services.providers ? services.providers() : ScreenshotPinnedRecognitionProviders{};
    if (!session)
        session = sessions.value(document.baseState()).controller;
    if (session) {
        session->setTarget(
            {QStringLiteral("image-editing:%1:%2").arg(quintptr(&q)).arg(document.baseState()),
             document.image(), document.bounds()});
        session->setProviders(providers.recognition, providers.qrRecognition,
                              providers.tableRecognition);
        return session;
    }
    ScreenshotRecognitionSessionActions actions;
    const auto owner = std::make_shared<QPointer<Session>>();
    actions.isCurrentSession = [this, owner] { return *owner && session == *owner; };
    actions.ensureContent = [this] { return ensureRecognitionView(); };
    actions.requestCopy = [this](ScreenshotRecognitionCopy intent) {
        return exportContent(ExportOperation::Copy, intent);
    };
    actions.applyOcrPresentation = [this](auto presentation) {
        canvas->setRecognitionBackground();
        recognitionView->setOcrPresentation(std::move(presentation));
    };
    actions.applyOcrBackgroundImage = [this](auto, QImage image, QRectF bounds) {
        canvas->setRecognitionBackground(std::move(image),
                                         bounds.isValid() ? bounds : document.bounds());
    };
    actions.ocrBackgroundColor = [this] { return surface->palette().window().color(); };
    actions.applyFormattedText = [this](auto doc) {
        if (recognitionView && session && session->ownsContentAttachment())
            recognitionView->showFormattedText(std::move(doc));
    };
    actions.clearOcrBackground = [this] { canvas->setRecognitionBackground(); };
    actions.setRecognitionVisualState = [this](bool active) {
        recognitionVisible = active;
        if (recognitionView) {
            recognitionView->setVisible(active);
            if (active)
                recognitionView->setFocus(Qt::OtherFocusReason);
        }
        syncRecognitionGeometry();
        syncRecognitionDisplay();
        placeToolbar();
    };
    actions.setTextEditingState = [this](bool available, bool editing, bool undo, bool redo) {
        palette->setTextEditingState(available, editing, undo, redo);
        palette->setOriginalImageToggleEnabled(available);
    };
    actions.setTextTranslationState = [this](bool a, bool b, bool c, bool d, bool e, bool f,
                                             bool g) {
        palette->setTextTranslationState(a, b, c, d, e, f, g);
    };
    actions.setTableEditingState = [this](bool a, bool b, bool c, bool d, bool e, bool f) {
        palette->setTableEditingState(a, b, c, d, e, f);
    };
    actions.setLatexEditingState = [this](bool a, bool b, bool c) {
        palette->setLatexEditingState(a, b, c);
    };
    actions.setBusyState = [this](bool a, bool b, bool c) {
        palette->setOcrBusy(a);
        palette->setTableBusy(b);
        palette->setQrBusy(c);
    };
    actions.hideLoading = [this] {
        ScreenshotMessageService::destroyFor(surface->window(),
                                             QStringLiteral("imageEditingRecognition"));
    };
    actions.showStatus = [this](const QString& text, bool error) {
        if (text.isEmpty())
            return;
        AdMessage::Request request;
        request.key = QStringLiteral("imageEditingRecognitionStatus");
        request.type = error ? AdMessage::Type::Error : AdMessage::Type::Warning;
        request.content = text;
        AdMessageService::instance(surface->window())->open(std::move(request));
    };
    actions.showModelDownload = [this](const QString& text) {
        ScreenshotMessageService::loadingFor(surface->window(),
                                             QStringLiteral("imageEditingModelDownload"), text);
    };
    actions.showRecognition = [this](const QString& text) {
        ScreenshotMessageService::loadingFor(surface->window(),
                                             QStringLiteral("imageEditingRecognition"), text);
    };
    actions.hideModelDownload = [this] {
        ScreenshotMessageService::destroyFor(surface->window(),
                                             QStringLiteral("imageEditingModelDownload"));
    };
    actions.translationSettingsOwner = [this] { return surface->window(); };
    actions.setTextTransformState = [this](const QString& a, const QString& b) {
        palette->setTextTransformSelections(a, b);
    };
    actions.setTextRecognitionModelAvailable = [this](bool available) {
        palette->setTextRecognitionModelAvailable(available);
    };
    actions.setTextTargetLanguage = [this](const QString& text) {
        palette->setTextTargetLanguage(text);
    };
    actions.setTextTranslationServices = [this](const QVector<SnowShotChatModel>& models,
                                                const QString& selection, bool modelsLoading) {
        palette->setTextTranslationServices(models, selection, modelsLoading);
    };
    actions.setShowOriginalImage = [this](bool show) {
        palette->setShowOriginalImage(show);
        syncRecognitionDisplay();
    };
    actions.renderTranslationImage = [this] {
        if (!recognitionView)
            return QImage{};
        auto snapshot = recognitionView->imageSnapshot(
            document.image(), document.bounds(), canvas->recognitionBackground(),
            canvas->recognitionBackgroundRect(), ScreenshotResultStyle{}, true);
        return snapshot ? renderScreenshotRecognitionImage(*snapshot) : QImage{};
    };
    actions.setConversionState = [this](bool active, bool busy, auto format) {
        palette->setImageConversionBusy(
            active && busy && format == SnowShotImageConversionFormat::Markdown,
            active && busy && format == SnowShotImageConversionFormat::Html);
    };
    actions.setRecognitionModelState = [this](int mode, const auto& state) {
        const auto tool = mode == int(Session::Mode::Document) ? Tool::Document
                          : mode == int(Session::Mode::Table)  ? Tool::Table
                          : mode == int(Session::Mode::Latex)  ? Tool::Latex
                          : mode == int(Session::Mode::Html)   ? Tool::Html
                                                               : Tool::Markdown;
        palette->setRecognitionModelState(tool, state);
    };
    session = new Session(providers.recognition, providers.qrRecognition,
                          providers.tableRecognition, std::move(actions), &q);
    *owner = session;
    session->setIndependentEditing(true);
    session->setTarget(
        {QStringLiteral("image-editing:%1:%2").arg(quintptr(&q)).arg(document.baseState()),
         document.image(), document.bounds()});
    if (document.baseState() == 0) {
        auto seed = initialRecognition;
        seed.key =
            QStringLiteral("image-editing:%1:%2").arg(quintptr(&q)).arg(document.baseState());
        session->seedRecognitionResults(std::move(seed));
    }
    auto* created = session.data();
    sessions.insert(document.baseState(), {created, created->contentCheckpoints()});
    QObject::connect(created, &Session::recognitionResultsChanged, &q, [this, created] {
        if (session == created)
            syncAvailability();
    });
    QObject::connect(created, &Session::textResultChanged, &q, [this, created](bool ready) {
        if (ready && session == created) {
            if (translateWhenReady) {
                translateWhenReady = false;
                created->beginTextTranslation();
            }
        }
    });
    return session;
}
void ImageEditingWindow::Impl::activate(
    Session::Mode mode, bool translate,
    ScreenshotClipboardService::PublicationId copySourceOnReady) {
    if (loading || stripBusy || document.image().isNull())
        return;
    const QPointer<ImageEditingWindow> lifetime(&q);
    cancelColorSampling();
    if (!lifetime)
        return;
    static_cast<void>(canvas->resetEditingStatePreservingTool());
    if (!lifetime)
        return;
    canvas->setMode(ImageEditingCanvas::Mode::Pan);
    translateWhenReady = translate;
    const QPointer<Session> current = ensureSession();
    if (!lifetime || !current || current != session)
        return;
    current->setShowOriginalImage(false);
    if (!lifetime || !current || current != session)
        return;
    current->activate(mode, copySourceOnReady);
    if (!lifetime || !current || current != session)
        return;
    syncAvailability();
    palette->setImageEditingMode(ImageEditingMode::Pan);
    if (translate && translateWhenReady && session->hasTextResult()) {
        translateWhenReady = false;
        session->beginTextTranslation();
        if (!lifetime || !current || current != session)
            return;
    }
    const Tool tool = mode == Session::Mode::Text ? (translate ? Tool::TextTranslation : Tool::Ocr)
                      : mode == Session::Mode::Document ? Tool::Document
                      : mode == Session::Mode::Table    ? Tool::Table
                      : mode == Session::Mode::Qr       ? Tool::Qr
                      : mode == Session::Mode::Latex    ? Tool::Latex
                      : mode == Session::Mode::Html     ? Tool::Html
                                                        : Tool::Markdown;
    host->setActiveTool(tool);
    placeToolbar();
}
void ImageEditingWindow::Impl::bindRecognition() {
    QObject::connect(palette, &ScreenshotToolPalette::ocrRequested, &q,
                     [this] { activate(Session::Mode::Text); });
    QObject::connect(palette, &ScreenshotToolPalette::textTranslationRequested, &q,
                     [this] { activate(Session::Mode::Text, true); });
    QObject::connect(palette, &ScreenshotToolPalette::documentRequested, &q,
                     [this] { activate(Session::Mode::Document); });
    QObject::connect(palette, &ScreenshotToolPalette::tableRequested, &q,
                     [this] { activate(Session::Mode::Table); });
    QObject::connect(palette, &ScreenshotToolPalette::qrRequested, &q,
                     [this] { activate(Session::Mode::Qr); });
    QObject::connect(palette, &ScreenshotToolPalette::latexRequested, &q,
                     [this] { activate(Session::Mode::Latex); });
    QObject::connect(palette, &ScreenshotToolPalette::markdownRequested, &q,
                     [this] { activate(Session::Mode::Markdown); });
    QObject::connect(palette, &ScreenshotToolPalette::htmlRequested, &q,
                     [this] { activate(Session::Mode::Html); });
    QObject::connect(
        palette, &ScreenshotToolPalette::showOriginalImageRequested, &q, [this](bool show) {
            if (session && session->mode() == Session::Mode::Text && session->hasTextResult())
                session->setShowOriginalImage(show);
        });
    QObject::connect(palette, &ScreenshotToolPalette::textEditRequested, &q, [this] {
        const QPointer<ImageEditingWindow> lifetime(&q);
        const auto current = session;
        if (!current)
            return;
        current->setShowOriginalImage(false);
        if (!lifetime || !current || current != session)
            return;
        current->toggleTextEditing();
        if (lifetime && current && current == session && !current->translating())
            host->setActiveTool(Tool::Ocr);
    });
    QObject::connect(palette, &ScreenshotToolPalette::textTranslateRequested, &q, [this] {
        const QPointer<ImageEditingWindow> lifetime(&q);
        const auto current = session;
        if (!current)
            return;
        current->setShowOriginalImage(false);
        if (!lifetime || !current || current != session)
            return;
        if (current->translating()) {
            current->endTextTranslation();
            if (lifetime && current && current == session)
                host->setActiveTool(Tool::Ocr);
        } else {
            current->beginTextTranslation();
        }
    });
#define SESSION_ACTION(signal, method)                                                             \
    QObject::connect(palette, &ScreenshotToolPalette::signal, &q, [this] {                         \
        if (session)                                                                               \
            session->method();                                                                     \
    })
    SESSION_ACTION(tableMergeRequested, mergeTableSelection);
    SESSION_ACTION(tableSplitRequested, splitTableSelection);
    SESSION_ACTION(tableResetRequested, resetTable);
    QObject::connect(palette, &ScreenshotToolPalette::openDocumentFileRequested, &q, [this] {
        const QPointer<ImageEditingWindow> lifetime(&q);
        if (session)
            static_cast<void>(session->openDocumentFile([this, lifetime] {
                if (lifetime)
                    drawing(ImageEditingCanvas::Mode::Pan);
            }));
    });
    QObject::connect(palette, &ScreenshotToolPalette::openSpreadsheetFileRequested, &q, [this] {
        const QPointer<ImageEditingWindow> lifetime(&q);
        if (session && session->openSpreadsheetFile() && lifetime)
            drawing(ImageEditingCanvas::Mode::Pan);
    });
    SESSION_ACTION(textResetRequested, resetTextEditing);
    SESSION_ACTION(textSettingsRequested, openTranslationSettings);
    SESSION_ACTION(textTranslationServicesRequested, requestTextTranslationServices);
#undef SESSION_ACTION
#define SESSION_VALUE(signal, method)                                                              \
    QObject::connect(palette, &ScreenshotToolPalette::signal, &q, [this](const QString& value) {   \
        if (session)                                                                               \
            session->method(value);                                                                \
    })
    SESSION_VALUE(textFormattingRequested, applyTextFormatting);
    SESSION_VALUE(textPunctuationRequested, applyTextPunctuation);
    SESSION_VALUE(textTargetLanguageRequested, applyTextTargetLanguage);
    SESSION_VALUE(textTranslationServiceRequested, applyTextTranslationService);
    SESSION_VALUE(recognitionModelChanged, setRecognitionModel);
#undef SESSION_VALUE
    QObject::connect(palette, &ScreenshotToolPalette::textRecognitionModelRequested, &q,
                     [this](const QString& value, bool translate) {
                         if (session)
                             session->applyTextRecognitionModel(value, translate);
                     });
    palette->setOriginalImageToggleEnabled(false);
}

bool ImageEditingWindow::Impl::exportContent(ExportOperation operation,
                                             ScreenshotRecognitionCopy intent) {
    if (loading || stripBusy || !exporter.canStart(operation) || closing ||
        document.image().isNull())
        return false;

    const QPointer<ImageEditingWindow> lifetime(&q);
    const bool copying = operation == ExportOperation::Copy;
    ImageEditingExportController::CopyOptions copyOptions;
    if (copying) {
        copyOptions.publication =
            ScreenshotClipboardService::reservePublication(QApplication::clipboard());
        copyOptions.requestedAt = QDateTime::currentDateTime();
        if (storage::ScreenshotSettings().copyImageFileToClipboard())
            copyOptions.file = ScreenshotCloudUploadService::currentOptions();
        exporter.cancelCopy();
        if (!lifetime || closing)
            return false;
    }
    if (!document.runtime().prepareForImageExport() || !lifetime || !q.preparePendingEdits() ||
        (copying && !ScreenshotClipboardService::publicationCurrent(copyOptions.publication)))
        return false;

    const QPointer<Session> recognition =
        operation != ExportOperation::Pin && session && session->active() ? session : nullptr;
    const QString contentKey = recognition ? recognition->activeContentKey() : QString{};
    const auto state = document.baseState();
    const auto finish = [this, lifetime, operation, recognition, contentKey,
                         state](const QByteArray& checkpoint, bool recognitionContent, bool success,
                                QString error) {
        if (!lifetime || closing)
            return;
        if (!success)
            pendingExternalEditor.reset();
        if (operation == ExportOperation::Upload)
            palette->setCloudUploadBusy(false);
        if (success && !checkpoint.isEmpty()) {
            if (recognitionContent) {
                const auto entry = sessions.find(state);
                if (recognition && entry != sessions.end() && entry->controller == recognition)
                    entry->saved.insert(contentKey, checkpoint);
            } else {
                document.markExported(checkpoint);
            }
        }
        if (!lifetime || closing)
            return;
        if (!exporter.busy()) {
            if (success)
                showNotice(Notice::Exported);
            else if (!error.isEmpty())
                message(std::move(error));
            else if (notice == Notice::Exporting)
                message({});
        }
        if (lifetime && !closing)
            emit q.exportFinished(success);
    };
    const auto completion = [finish](QByteArray checkpoint, bool recognitionContent) {
        return [finish, checkpoint = std::move(checkpoint), recognitionContent](bool success,
                                                                                QString error) {
            finish(checkpoint, recognitionContent, success, std::move(error));
        };
    };

    if (copying) {
        const auto publish = [this, lifetime,
                              copyOptions](ImageEditingExportController::CopyContent content,
                                           ImageEditingExportController::Completion done) {
            if (!lifetime || closing ||
                !ScreenshotClipboardService::publicationCurrent(copyOptions.publication))
                return false;
            if (!exporter.busy())
                showNotice(Notice::Exporting);
            if (!lifetime || closing ||
                !ScreenshotClipboardService::publicationCurrent(copyOptions.publication))
                return false;
            return exporter.startCopy(std::move(content), copyOptions, surface->window(),
                                      std::move(done));
        };
        if (!recognition) {
            QString error;
            auto source = document.exportSource(&error);
            if (source.isValid())
                return publish(std::move(source), completion(document.checkpoint(), false));
            finish({}, false, false, error);
            return false;
        }
        // Copying a preview can publish just one selection of a larger editable result.
        auto checkpoint =
            std::make_shared<QByteArray>(intent == ScreenshotRecognitionCopy::Result &&
                                                 !recognition->originalImageTranslationActive()
                                             ? recognitionCheckpoint(recognition)
                                             : QByteArray{});
        const bool ocrOverlay =
            recognition->mode() == Session::Mode::Text && !recognition->editing();
        const auto draft = ocrOverlay ? recognition->textDraft() : QString{};
        ImageEditingExportController::PrepareCopy prepare =
            [recognition, intent, publication = copyOptions.publication, ocrOverlay, draft,
             checkpoint](QObject* request, ImageEditingExportController::CopyPrepared ready) {
                if (!recognition || !recognition->ownsContentAttachment())
                    return false;
                // Retiring an attachment may happen inside tool activation. Finish the export
                // after the transition, and let request destruction disconnect queued callbacks.
                QObject::connect(
                    recognition, &Session::clipboardCopyRetired, request,
                    [ready, publication](quint64 retired) {
                        if (retired == publication)
                            ready({}, {});
                    },
                    Qt::QueuedConnection);
                return recognition->prepareClipboardCopy(
                    intent, nullptr, publication,
                    [ready = std::move(ready), ocrOverlay, draft, checkpoint](auto mime,
                                                                              QString error) {
                        if (mime && (mime->hasImage() || (ocrOverlay && mime->text() != draft)))
                            checkpoint->clear();
                        ready(std::move(mime), std::move(error));
                    });
            };
        return publish(std::move(prepare), [finish, checkpoint](bool success, QString error) {
            finish(*checkpoint, true, success, std::move(error));
        });
    }

    ImageEditingExportController::Content content;
    QByteArray checkpoint;
    bool recognitionContent = false;
    if (recognition &&
        (operation == ExportOperation::Save || operation == ExportOperation::SaveAs)) {
        auto snapshot = recognition->fileExportSnapshot();
        if (!lifetime || !recognition || recognition != session)
            return false;
        if (snapshot) {
#if SNOW_SHOT_ENABLE_TABLE_RECOGNITION
            if (snapshot->isMissingTableResult()) {
                finish({}, true, false, ScreenshotRecognitionFileExport::noResultMessage());
                return false;
            }
#endif
            checkpoint = recognitionCheckpoint(recognition);
            content = std::move(*snapshot);
            recognitionContent = true;
        }
    }
    if (!recognitionContent) {
        auto snapshot = recognition
                            ? recognition->imageExportSnapshot(document.image(), document.bounds(),
                                                               canvas->recognitionBackground(),
                                                               canvas->recognitionBackgroundRect())
                            : std::nullopt;
        if (snapshot) {
            content = ScreenshotExportSource::fromRecognitionImage(std::move(*snapshot));
        } else {
            QString error;
            auto source = document.exportSource(&error);
            if (!source.isValid()) {
                finish({}, false, false, error);
                return false;
            }
            checkpoint = document.checkpoint();
            content = std::move(source);
        }
    }
    showNotice(Notice::Exporting);
    if (!lifetime || closing)
        return false;
    palette->setCloudUploadBusy(operation == ExportOperation::Upload);
    ImageEditingExportController::SaveOptions saveOptions;
    if ((operation == ExportOperation::Save || operation == ExportOperation::SaveAs) &&
        !recognitionContent) {
        if (operation == ExportOperation::Save && currentFilePath.isEmpty())
            operation = ExportOperation::SaveAs;
        saveOptions.initialFilePath = currentFilePath;
        saveOptions.directOverwrite =
            (operation == ExportOperation::Save && !currentFilePath.isEmpty());
        saveOptions.fileSaved = [this, lifetime](const QString& savedPath) {
            if (!lifetime || closing || savedPath.isEmpty())
                return;
            currentFilePath = savedPath;
            captureDiskFileStamp(savedPath);
            refreshSavedFilmstripEntry(savedPath);
            if (auto pending = std::exchange(pendingExternalEditor, std::nullopt))
                launchExternalEditorNow(*pending, savedPath);
        };
    }
    exporter.start(operation, std::move(content), surface->window(), floating,
                   completion(std::move(checkpoint), recognitionContent), std::move(saveOptions));
    return true;
}

ImageEditingWindow::ImageEditingWindow(ImageEditingServices services, QObject* parent)
    : QObject(parent) {
    // Construction can deliver child events before Impl has finished installing the UI.
    m_impl = std::make_unique<Impl>(*this, std::move(services));
}
ImageEditingWindow::~ImageEditingWindow() {
    shutdown();
}
void ImageEditingWindow::presentEmpty() {
    auto& d = *m_impl;
    if (d.closing || !d.document.image().isNull())
        return;
    // SnowView Rev0.1: no file backs the empty state.
    d.currentFilePath.clear();
    d.diskFileStamp = {};
    d.refreshFilmstrip();
    ++d.loadGeneration;
    d.cancelLoading();
    d.errorSource = nullptr;
    d.setLoading(false);
    d.stack->setCurrentWidget(d.emptyState);
    d.show();
}
void ImageEditingWindow::openFiles(const QStringList& paths) {
    auto& d = *m_impl;
    if (!d.canImport() || paths.isEmpty())
        return;
    const auto generation = ++d.loadGeneration;
    d.cancelLoading();
    d.errorSource = nullptr;
    d.setLoading(true);
    auto files = std::make_shared<QStringList>();
    d.loadJob = ScreenshotExportCoordinator::shared().submit(
        this, ScreenshotExportCoordinator::Priority::Background,
        [paths, files](const auto& cancellation) {
            *files = imageFilePaths(
                paths, [&cancellation] { return cancellation.isCancellationRequested(); });
            return ScreenshotExportTaskResult{};
        },
        [this, files, generation](auto result) {
            auto& impl = *m_impl;
            if (impl.closing || impl.loadGeneration != generation)
                return;
            impl.setLoading(false);
            if (!result.succeeded()) {
                impl.showNotice(Impl::Notice::LoadError);
                return;
            }
            if (files->isEmpty())
                return;
            const QPointer<ImageEditingWindow> guard(this);
            presentFile(files->first());
            if (guard && !m_impl->closing && files->size() > 1)
                emit additionalFilesRequested(files->mid(1));
        });
    if (!d.loadJob.isValid()) {
        d.setLoading(false);
        d.showNotice(Impl::Notice::LoadError);
    }
}
void ImageEditingWindow::paste() {
    auto& d = *m_impl;
    if (!d.canPaste())
        return;
    auto* clipboard = QApplication::clipboard();
    auto paths = ScreenshotClipboardContentReader::localImageFilePaths(clipboard->mimeData());
    // SnowView Rev0.1: pasted pixels have no backing file; pasted files re-enter
    // through presentFile and set the path there.
    if (paths.isEmpty()) {
        d.currentFilePath.clear();
        d.diskFileStamp = {};
        d.refreshFilmstrip();
    }
    auto reservation = reserveImageStitchingImport(0);
    bool rejected = !reservation;
    std::optional<ScreenshotClipboardContentSnapshot> snapshot;
    if (paths.isEmpty()) {
        snapshot = ScreenshotClipboardContentReader::snapshotImage(
            clipboard, d.surface->devicePixelRatioF(), [&reservation, &rejected](qint64 bytes) {
                rejected = rejected || !reservation->resize(bytes);
                return !rejected;
            });
        if (!snapshot && !rejected)
            return;
    }
    loadImportedImage(std::move(paths), std::move(snapshot), std::move(reservation), rejected);
}

void ImageEditingWindow::loadImportedImage(
    QStringList paths, std::optional<ScreenshotClipboardContentSnapshot> snapshot,
    std::shared_ptr<ImageStitchingImportReservation> reservation, bool reservationRejected) {
    auto& d = *m_impl;
    struct PastedImage {
        ImageEditingSource source;
        QStringList additionalFiles;
        std::shared_ptr<ImageStitchingImportReservation> reservation;
        bool rejected = false;
    };
    auto pasted = std::make_shared<PastedImage>();
    pasted->reservation = std::move(reservation);
    pasted->rejected = reservationRejected || !pasted->reservation;
    const auto generation = ++d.loadGeneration;
    d.cancelLoading();
    d.errorSource = nullptr;
    d.setLoading(true);
    const auto finish = [this, pasted, generation](ScreenshotExportTaskResult result) {
        auto& impl = *m_impl;
        if (impl.closing || impl.loadGeneration != generation)
            return;
        const QPointer<ImageEditingWindow> guard(this);
        if (!result.succeeded() || pasted->source.image.isNull()) {
            impl.setLoading(false);
            impl.sourceError(
                pasted->rejected
                    ? QT_TRANSLATE_NOOP(
                          "ImageEditingWindow",
                          "The image is too large or there is not enough memory to load it")
                    : QT_TRANSLATE_NOOP("ImageEditingWindow", "The image could not be loaded"));
            if (!guard)
                return;
            emit loaded(false);
            if (guard && !impl.closing && impl.loadGeneration == generation &&
                !pasted->additionalFiles.isEmpty())
                emit additionalFilesRequested(pasted->additionalFiles);
            return;
        }
        confirmDiscard([guard, pasted, generation](bool accepted) {
            if (!guard || guard->m_impl->closing || guard->m_impl->loadGeneration != generation)
                return;
            if (!accepted) {
                guard->m_impl->setLoading(false);
                return;
            }
            guard->presentFileImage(std::move(pasted->source), std::move(pasted->reservation),
                                    false);
            if (!guard || guard->m_impl->closing || guard->m_impl->loadGeneration != generation + 1)
                return;
            if (!pasted->additionalFiles.isEmpty())
                emit guard->additionalFilesRequested(pasted->additionalFiles);
        });
    };
    if (pasted->rejected) {
        finish({});
        return;
    }
    d.loadJob = ScreenshotExportCoordinator::shared().submit(
        this, ScreenshotExportCoordinator::Priority::Foreground,
        [paths, snapshot = std::move(snapshot), pasted](const auto& cancellation) mutable {
            const auto cancelled = [&cancellation] {
                return cancellation.isCancellationRequested();
            };
            const auto allocate = [pasted](qint64 bytes) {
                pasted->rejected = pasted->rejected || !pasted->reservation->resize(bytes);
                return !pasted->rejected;
            };
            if (snapshot) {
                auto content = ScreenshotClipboardContentReader::decode(std::move(*snapshot),
                                                                        cancelled, allocate);
                if (content)
                    pasted->source.image = std::move(content->image);
            } else {
                const auto files = imageFilePaths(paths, cancelled);
                if (!files.isEmpty()) {
                    const auto captured = ScreenshotClipboardContentReader::snapshotLocalFiles(
                        {files.first()}, cancelled,
                        ScreenshotClipboardContentReader::FilePurpose::ImageImport);
                    if (!captured.isEmpty())
                        pasted->source.image = ScreenshotClipboardContentReader::decodeImageFile(
                            captured.first(), cancelled, allocate);
                    pasted->source.originalFileName = QFileInfo(files.first()).fileName();
                    pasted->additionalFiles = files.mid(1);
                }
            }
            if (!pasted->source.image.isNull()) {
                const auto bytes = imageStitchingImageImportBytes(pasted->source.image.size());
                pasted->rejected =
                    bytes == 0 || !allocate(std::max(bytes, pasted->source.image.sizeInBytes()));
                if (pasted->rejected)
                    pasted->source.image = {};
            }
            pasted->source.pixelSize = pasted->source.image.size();
            pasted->source.canvasRect = QRectF(QPointF(), QSizeF(pasted->source.pixelSize));
            pasted->source.flattened = true;
            return ScreenshotExportTaskResult{};
        },
        finish);
    if (!d.loadJob.isValid())
        finish({});
}
void ImageEditingWindow::presentFile(QString path) {
    auto& d = *m_impl;
    if (d.closing)
        return;
    // SnowView Rev0.1: remember the opened file and show its folder in the filmstrip.
    d.currentFilePath = path;
    d.captureDiskFileStamp(path);
    d.refreshFilmstrip();
    const auto generation = ++d.loadGeneration;
    d.cancelLoading();
    d.errorSource = nullptr;
    d.setLoading(true);
    auto file = std::make_shared<EditingFileImport>();
    d.loadJob = ScreenshotExportCoordinator::shared().submit(
        this, ScreenshotExportCoordinator::Priority::Foreground,
        readEditingFile(std::move(path), file), [this, file, generation](auto result) {
            if (m_impl->closing || m_impl->loadGeneration != generation)
                return;
            if (!result.succeeded() || file->source.image.isNull()) {
                file->source.error =
                    file->rejected
                        ? tr("The image is too large or there is not enough memory to load it")
                        : tr("The image could not be loaded");
            }
            presentFileImage(std::move(file->source), std::move(file->reservation), file->rejected);
        });
    if (!d.loadJob.isValid()) {
        ImageEditingSource failure;
        failure.error = tr("The image could not be loaded");
        present(std::move(failure));
    }
}
void ImageEditingWindow::presentFileImage(
    ImageEditingSource source, std::shared_ptr<ImageStitchingImportReservation> reservation,
    bool rejected) {
    const auto generation = m_impl->loadGeneration;
    if (source.error.isEmpty() && !source.image.isNull() && reservation) {
        // Normalize before attaching the lease so a metadata change or mono conversion
        // during load cannot detach the editor's pixels from their reservation.
        if (source.image.depth() < 8)
            source.image = source.image.convertToFormat(QImage::Format_ARGB32);
        if (source.image.devicePixelRatio() != 1)
            source.image.setDevicePixelRatio(1);
        source.image = reservation->resize(source.image.sizeInBytes())
                           ? snowCanvasRetainImage(source.image, std::move(reservation))
                           : QImage{};
        if (source.image.isNull()) {
            rejected = true;
            source.error = tr("The image is too large or there is not enough memory to load it");
        }
    }
    const QPointer<ImageEditingWindow> guard(this);
    present(std::move(source));
    if (!guard || m_impl->closing || m_impl->loadGeneration != generation + 1)
        return;
    if (rejected)
        m_impl->errorSource =
            QT_TRANSLATE_NOOP("ImageEditingWindow",
                              "The image is too large or there is not enough memory to load it");
}
void ImageEditingWindow::present(ImageEditingSource source) {
    auto& d = *m_impl;
    if (d.closing)
        return;
    if (d.adjustActive)
        d.exitAdjustMode(false);
    if (d.filterActive)
        d.exitFilterMode(false);
    if (d.cropFlattenPending) {
        d.cropFlattenPending = false;
        d.cropFlattenSource = {};
        d.document.clearPreviewImage();
        d.canvas->setCanvasContentVisible(true);
    }
    d.errorSource = nullptr;
    const auto generation = ++d.loadGeneration;
    d.cancelLoading();
    d.cancelStripJob();
    if (source.image.isNull() && source.layeredImage.isValid()) {
        d.setLoading(true);
        auto result = std::make_shared<ImageEditingSource>(std::move(source));
        d.loadJob = ScreenshotExportCoordinator::shared().submit(
            this, ScreenshotExportCoordinator::Priority::Foreground,
            [result](const auto& cancel) {
                if (!cancel.isCancellationRequested())
                    result->image = renderImageEditingBaseImage(
                        result->layeredImage, result->canvasRect, result->pixelSize);
                result->layeredImage = {};
                return ScreenshotExportTaskResult{};
            },
            [this, result, generation](auto) {
                if (!m_impl->closing && m_impl->loadGeneration == generation)
                    present(std::move(*result));
            });
        if (d.loadJob.isValid())
            return;
    }
    if (!source.textAnnotations.empty() && source.error.isEmpty()) {
        d.setLoading(true);
        auto result = std::make_shared<ImageEditingSource>(std::move(source));
        d.loadJob = ScreenshotExportCoordinator::shared().submit(
            this, ScreenshotExportCoordinator::Priority::Foreground,
            [result](const auto& cancel) {
                if (!cancel.isCancellationRequested()) {
                    result->image = renderScreenshotTextAnnotations(
                        result->image, result->canvasRect, result->textAnnotations);
                    if (result->image.isNull())
                        result->error = ImageEditingWindow::tr("The image could not be loaded");
                    result->textAnnotations = {};
                }
                return ScreenshotExportTaskResult{};
            },
            [this, result, generation](auto) {
                if (!m_impl->closing && m_impl->loadGeneration == generation)
                    present(std::move(*result));
            });
        if (d.loadJob.isValid())
            return;
        source = std::move(*result);
        source.error = tr("The image could not be loaded");
    }
    if (source.resultStyle && source.error.isEmpty()) {
        d.setLoading(true);
        d.loadArtifact =
            std::make_shared<ScreenshotExportArtifact>(imageEditingCompositeSource(source));
        if (d.loadArtifact->requestImage(this, [this, source = std::move(source),
                                                generation](auto result) mutable {
                if (m_impl->closing || m_impl->loadGeneration != generation)
                    return;
                [[maybe_unused]] const auto artifact = std::move(m_impl->loadArtifact);
                present(completeImageEditingComposite(std::move(source), std::move(result.image)));
            }))
            return;
        source.error = tr("The image could not be loaded");
    }
    const bool loadedOk = source.error.isEmpty() && d.document.load(source);
    d.setLoading(false);
    d.show();
    if (!loadedOk) {
        if (source.error.isEmpty() || source.error == tr("The image could not be loaded") ||
            source.error ==
                QCoreApplication::translate("ImageEditingWindow", "The image could not be loaded"))
            d.showNotice(Impl::Notice::LoadError);
        else
            d.message(source.error);
        emit loaded(false);
        return;
    }
    d.pruneRecognitionSessions(true);
    d.initialRecognition = source.recognition;
    // Loading can restore a session with older creation styles or reset a reused editor.
    const auto defaults = screenshotCanvasToolStyleDefaults();
    applyScreenshotCanvasToolStyles(*d.canvas, defaults);
    d.palette->setCreationStyleDefaults(defaults);
    d.syncAvailability();
    d.stack->setCurrentWidget(d.canvas);
    d.canvas->fit();
    d.drawing(ImageEditingCanvas::Mode::Pan);
    emit loaded(true);
}
void ImageEditingWindow::presentSource(ScreenshotExportSource source, QString originalFileName) {
    auto& d = *m_impl;
    if (d.closing)
        return;
    // SnowView Rev0.1: captures and other in-memory sources have no backing file.
    d.currentFilePath.clear();
    d.diskFileStamp = {};
    d.refreshFilmstrip();
    const auto generation = ++d.loadGeneration;
    d.cancelLoading();
    d.setLoading(true);
    d.loadArtifact = std::make_shared<ScreenshotExportArtifact>(std::move(source));
    const auto retainedArtifact = d.loadArtifact;
    if (!retainedArtifact->requestImage(
            this, [this, generation, originalFileName = std::move(originalFileName)](
                      ScreenshotExportImageResult result) {
                if (m_impl->closing || m_impl->loadGeneration != generation)
                    return;
                // Keep the artifact alive until its delivery callback returns.
                [[maybe_unused]] const auto artifact = std::move(m_impl->loadArtifact);
                ImageEditingSource editingSource;
                editingSource.image = std::move(result.image);
                editingSource.pixelSize = editingSource.image.size();
                editingSource.canvasRect = QRectF(QPointF(), QSizeF(editingSource.pixelSize));
                editingSource.originalFileName = originalFileName;
                editingSource.flattened = true;
                if (editingSource.image.isNull())
                    editingSource.error = tr("The image could not be loaded");
                present(std::move(editingSource));
            })) {
        ImageEditingSource failure;
        failure.error = tr("The image could not be loaded");
        present(std::move(failure));
    }
}
void ImageEditingWindow::presentHistory(storage::CaptureHistoryRecord record) {
    auto& d = *m_impl;
    if (d.closing)
        return;
    const auto generation = ++d.loadGeneration;
    d.cancelLoading();
    d.setLoading(true);
    d.loadJob = requestImageEditingRecord(*this, std::move(record),
                                          [this, generation](ImageEditingRecordSource source) {
                                              presentRecordSource(std::move(source), generation);
                                          });
}
void ImageEditingWindow::presentPinnedRecord(QString id) {
    auto& d = *m_impl;
    if (d.closing)
        return;
    const auto generation = ++d.loadGeneration;
    d.cancelLoading();
    d.setLoading(true);
    const QPointer guard(this);
    auto job = requestImageEditingRecord(*this, d.services.pins, id,
                                         [this, generation](ImageEditingRecordSource source) {
                                             presentRecordSource(std::move(source), generation);
                                         });
    if (guard && !m_impl->closing && m_impl->loadGeneration == generation)
        m_impl->loadJob = std::move(job);
    else
        job.cancel();
}
void ImageEditingWindow::presentRecordSource(ImageEditingRecordSource source, quint64 generation) {
    if (m_impl->closing || m_impl->loadGeneration != generation)
        return;
    if (source.error.isEmpty() && source.source.isValid()) {
        presentSource(std::move(source.source), std::move(source.originalFileName));
        return;
    }
    ImageEditingSource failure;
    failure.error =
        source.error.isEmpty() ? tr("The image could not be loaded") : std::move(source.error);
    present(std::move(failure));
}
bool ImageEditingWindow::dirty() const {
    if (m_impl->stripBusy)
        return true;
    if (m_impl->document.dirty())
        return true;
    for (const auto& state : m_impl->sessions)
        if (state.controller && state.controller->contentCheckpoints() != state.saved)
            return true;
    return false;
}
bool ImageEditingWindow::loading() const {
    return m_impl->loading;
}
QByteArray ImageEditingWindow::contentCheckpoint() const {
    QByteArray bytes;
    QDataStream stream(&bytes, QIODevice::WriteOnly);
    stream << m_impl->document.checkpoint() << m_impl->stripBusy;
    auto states = m_impl->sessions.keys();
    std::sort(states.begin(), states.end());
    for (auto state : states) {
        const auto session = m_impl->sessions.value(state).controller;
        if (!session)
            continue;
        const auto contents = session->contentCheckpoints();
        auto keys = contents.keys();
        std::sort(keys.begin(), keys.end());
        for (const auto& key : keys)
            stream << state << key << contents.value(key);
    }
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}
bool ImageEditingWindow::preparePendingEdits(bool requireCanvasCommit) {
    if (m_impl->closing)
        return false;
    const QPointer<ImageEditingWindow> lifetime(this);
    if (m_impl->adjustActive)
        m_impl->exitAdjustMode(false);
    if (m_impl->filterActive)
        m_impl->exitFilterMode(false);
    if (m_impl->canvas->mode() == ImageEditingCanvas::Mode::CropRect)
        m_impl->drawing(ImageEditingCanvas::Mode::Pan);
    const bool canvasPrepared = m_impl->canvas->resetEditingStatePreservingTool();
    if (!lifetime || m_impl->closing || (requireCanvasCommit && !canvasPrepared))
        return false;
    if (m_impl->session && m_impl->session->active() && m_impl->session->tableModeActive() &&
        m_impl->recognitionView)
        m_impl->recognitionView->commitActiveTableEdit();
    return lifetime && !m_impl->closing;
}
void ImageEditingWindow::confirmDiscard(std::function<void(bool)> done) {
    if (!preparePendingEdits()) {
        done(false);
        return;
    }
    auto& d = *m_impl;
    if (!dirty()) {
        done(true);
        return;
    }
    if (d.confirmation) {
        done(false);
        return;
    }
    auto* dialog = modal_window::createConfirmation(this, d.surface->window());
    d.confirmation = dialog;

    d.translateConfirmation();
    connect(dialog, &AdModal::finished, this, [this, done = std::move(done)](auto code) {
        m_impl->confirmation = nullptr;
        done(code == AdModal::DialogCode::Accepted);
    });
    dialog->setOpen(true);
    if (dialog->acceptButton())
        dialog->acceptButton()->setDefault(false);
    if (dialog->rejectButton()) {
        dialog->setInitialFocusWidget(dialog->rejectButton());
        dialog->rejectButton()->setDefault(true);
        dialog->rejectButton()->setFocus();
    }
}
void ImageEditingWindow::requestClose() {
    if (m_impl->closing)
        return;
    confirmDiscard([this](bool discard) {
        if (discard) {
            const QPointer<ImageEditingWindow> lifetime(this);
            shutdown();
            if (lifetime)
                emit closed();
        }
    });
}
void ImageEditingWindow::shutdown() {
    if (!m_impl || m_impl->closing)
        return;
    const QPointer<ImageEditingWindow> lifetime(this);
    auto& d = *m_impl;
    const QPointer<AdModal> confirmation = d.confirmation;
    const QPointer<AdModal> flattenConfirmation = d.flattenConfirmation;
    const QPointer<AdModal> externalEditModal = d.externalEditModal;
    const QPointer<AdModal> externalReloadModal = d.externalReloadModal;
    d.closing = true;
    d.pendingExternalEditor.reset();
    d.adjustPreviewTimer.stop();
    d.adjustActive = false;
    d.adjustBaseImage = {};
    d.adjustPreviewBase = {};
    d.filterPreviewTimer.stop();
    d.filterActive = false;
    d.filterBaseImage = {};
    d.filterPreviewBase = {};
    d.cropFlattenPending = false;
    d.cropFlattenSource = {};
    if (flattenConfirmation)
        flattenConfirmation->reject();
    if (externalEditModal)
        externalEditModal->reject();
    if (externalReloadModal)
        externalReloadModal->reject();
    d.dropHint->hide();
    if (d.fileDialog) {
        d.fileDialog->reject();
        if (!lifetime)
            return;
    }
    d.showNotice(Impl::Notice::None);
    if (!lifetime)
        return;
    d.floating->cancelDrag();
    d.floating->hide();
    if (!lifetime)
        return;
    d.cancelColorSampling();
    if (!lifetime)
        return;
    d.autoFilter->resetSession();
    if (!lifetime)
        return;
    d.cancelLoading();
    d.cancelStripJob();
    d.filmstripQueue.cancel();
    d.exporter.cancel();
    if (!lifetime)
        return;
    const auto sessions = d.sessions;
    for (const auto& state : sessions) {
        const auto session = state.controller;
        if (session)
            session->invalidate();
        if (!lifetime)
            return;
    }
    // Rejecting invokes client completion, which can destroy this editor and its owner.
    // Resolve it before hiding its owner can trigger the modal's owner-hide callback.
    if (confirmation)
        confirmation->reject();
    if (lifetime)
        d.modal->setOpen(false);
}
bool ImageEditingWindow::eventFilter(QObject* object, QEvent* event) {
    if (m_impl && m_impl->filmstrip &&
        (object == m_impl->filmstrip || object == m_impl->filmstrip->viewport()) &&
        event->type() == QEvent::Wheel) {
        auto* wheel = static_cast<QWheelEvent*>(event);
        if (auto* hbar = m_impl->filmstrip->horizontalScrollBar()) {
            const int pixelStep =
                wheel->pixelDelta().x() != 0 ? wheel->pixelDelta().x() : wheel->pixelDelta().y();
            const int angleStep =
                wheel->angleDelta().x() != 0 ? wheel->angleDelta().x() : wheel->angleDelta().y();
            const int delta = pixelStep != 0 ? pixelStep : qRound(angleStep / 120.0 * 72.0);
            if (delta != 0) {
                hbar->setValue(hbar->value() - delta);
                wheel->accept();
                return true;
            }
        }
    }
    if (m_impl && object == m_impl->floating && event->type() == QEvent::Close) {
        event->ignore();
        requestClose();
        return true;
    }
    if (m_impl && object == m_impl->canvas) {
        if (event->type() == QEvent::Resize) {
            m_impl->placeImageToolbar();
            m_impl->placeToolbar();
        }
        if (m_impl->colorEvent(event)) {
            event->accept();
            return true;
        }
    }
    if (m_impl && object == m_impl->surface) {
        auto& d = *m_impl;
        if (event->type() == QEvent::DragLeave) {
            d.dropHint->hide();
            event->accept();
            return true;
        }
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove ||
            event->type() == QEvent::Drop) {
            auto* drop = static_cast<QDropEvent*>(event);
            const auto paths =
                ScreenshotClipboardContentReader::localImageFilePaths(drop->mimeData());
            if (!d.canImport() || !(drop->possibleActions() & Qt::CopyAction) || paths.isEmpty()) {
                d.dropHint->hide();
                event->ignore();
                return true;
            }
            drop->setDropAction(Qt::CopyAction);
            drop->accept();
            if (event->type() == QEvent::Drop) {
                d.dropHint->hide();
                openFiles(paths);
            } else {
                d.dropHint->setGeometry(d.surface->rect());
                d.dropHint->raise();
                d.dropHint->show();
            }
            return true;
        }
        if (event->type() == QEvent::Resize) {
            d.dropHint->setGeometry(d.surface->rect());
            d.placeImageToolbar();
            d.placeToolbar();
        }
        if (event->type() == QEvent::LanguageChange)
            m_impl->retranslate();
        if (event->type() == QEvent::FontChange || event->type() == QEvent::ApplicationFontChange ||
            event->type() == QEvent::DevicePixelRatioChange ||
            event->type() == QEvent::ScreenChangeInternal)
            QTimer::singleShot(0, this, [this] {
                if (!m_impl->closing) {
                    m_impl->updateFilmstripMetrics();
                    m_impl->placeImageToolbar();
                    m_impl->placeToolbar();
                }
            });
    }
    if (m_impl && object == m_impl->editorWindow) {
        if (event->type() == QEvent::Hide ||
            (event->type() == QEvent::WindowStateChange && m_impl->editorWindow->isMinimized())) {
            m_impl->floating->cancelDrag();
            m_impl->floating->hide();
        } else if (event->type() == QEvent::Move || event->type() == QEvent::Resize ||
                   event->type() == QEvent::Show || event->type() == QEvent::WindowStateChange ||
                   event->type() == QEvent::ScreenChangeInternal ||
                   event->type() == QEvent::DevicePixelRatioChange) {
            m_impl->placeImageToolbar();
            m_impl->placeToolbar();
        } else if (event->type() == QEvent::WindowActivate) {
            m_impl->checkExternalFileModified();
        }
    }
    return QObject::eventFilter(object, event);
}
ImageEditingDocument* ImageEditingWindow::document() const {
    return &m_impl->document;
}
ImageEditingCanvas* ImageEditingWindow::canvas() const {
    return m_impl->canvas;
}
ScreenshotToolPalette* ImageEditingWindow::palette() const {
    return m_impl->palette;
}
AdModal* ImageEditingWindow::modal() const {
    return m_impl->modal;
}
Session* ImageEditingWindow::recognition() const {
    return m_impl->session;
}
ImageEditingWindowCoordinator::ImageEditingWindowCoordinator(ImageEditingServices services,
                                                             QObject* parent)
    : QObject(parent), m_services(std::move(services)) {
    qApp->installEventFilter(this);
}
ImageEditingWindowCoordinator::~ImageEditingWindowCoordinator() {
    shutdown();
}
ImageEditingWindow* ImageEditingWindowCoordinator::createWindow() {
    auto* window = new ImageEditingWindow(m_services, this);
    m_windows.append(window);
    ++m_windowRevision;
    connect(window, &ImageEditingWindow::closed, this, [this, window] {
        if (m_windows.removeAll(window) != 0)
            ++m_windowRevision;
        window->deleteLater();
    });
    connect(window, &QObject::destroyed, this, [this, window] {
        if (m_windows.removeIf(
                [window](const auto& entry) { return !entry || entry.data() == window; }) != 0)
            ++m_windowRevision;
    });
    connect(window, &ImageEditingWindow::additionalFilesRequested, this,
            [this](const QStringList& paths) {
                for (const auto& path : paths) {
                    if (auto* receiving = createWindow())
                        receiving->presentFile(path);
                }
            });
    return window;
}
void ImageEditingWindowCoordinator::presentFiles(const QStringList& paths, bool skipUnreadable) {
    if (skipUnreadable) {
        for (const auto& path : paths) {
            auto file = std::make_shared<EditingFileImport>();
            if (!m_fileImports.enqueue(ScreenshotExportCoordinator::Priority::Foreground,
                                       readEditingFile(path, file), [this, file](auto result) {
                                           if (result.succeeded() && !file->source.image.isNull())
                                               createWindow()->presentFileImage(
                                                   std::move(file->source),
                                                   std::move(file->reservation), false);
                                       }))
                break;
        }
        return;
    }
    if (auto* window = createWindow()) {
        window->presentEmpty();
        window->openFiles(paths);
    }
}
void ImageEditingWindowCoordinator::presentViewerFiles(const QStringList& paths) {
    if (auto* window = createWindow()) {
        // Upstream editor windows start always-on-top; a viewer opened from Explorer must not.
        window->modal()->setWindowAlwaysOnTop(false);
        window->presentEmpty();
        window->openFiles(paths);
    }
}
void ImageEditingWindowCoordinator::presentDroppedImage(
    ScreenshotClipboardContentSnapshot snapshot,
    std::shared_ptr<ImageStitchingImportReservation> reservation) {
    if (auto* window = createWindow()) {
        window->presentEmpty();
        window->loadImportedImage({}, std::move(snapshot), std::move(reservation), false);
    }
}
void ImageEditingWindowCoordinator::presentSelectedFiles(
    std::shared_ptr<platform::SelectedFileBackend> backend, platform::SelectedFileTarget target) {
    auto* window = createWindow();
    if (!window)
        return;
    window->presentEmpty();
    if (!backend || !backend->isValidTarget(target))
        return;
    auto& d = *window->m_impl;
    const auto generation = ++d.loadGeneration;
    d.setLoading(true);
    auto selection = std::make_shared<platform::SelectedFileResult>();
    d.loadJob = ScreenshotExportCoordinator::shared().submit(
        window, ScreenshotExportCoordinator::Priority::Background,
        [backend = std::move(backend), target, selection](const auto& cancellation) {
            *selection = backend->selectedFiles(
                target, [&cancellation] { return cancellation.isCancellationRequested(); });
            return ScreenshotExportTaskResult{};
        },
        [window, selection, generation](auto result) {
            auto& impl = *window->m_impl;
            if (impl.closing || impl.loadGeneration != generation)
                return;
            impl.setLoading(false);
            if (!result.succeeded() || selection->error != platform::SelectedFileError::None) {
                impl.sourceError(selectedFileErrorSource(selection->error));
                return;
            }
            window->openFiles(selection->paths);
        });
    if (!d.loadJob.isValid()) {
        d.setLoading(false);
        d.showNotice(ImageEditingWindow::Impl::Notice::LoadError);
    }
}
void ImageEditingWindowCoordinator::presentHistory(const storage::CaptureHistoryRecord& record) {
    if (auto* window = createWindow())
        window->presentHistory(record);
}
bool ImageEditingWindowCoordinator::presentDocument(ImageEditingSource source,
                                                    std::function<void(bool)> completion) {
    auto* window = createWindow();
    if (!window)
        return false;
    connect(window, &ImageEditingWindow::loaded, window, std::move(completion),
            Qt::SingleShotConnection);
    window->present(std::move(source));
    return true;
}
void ImageEditingWindowCoordinator::presentSource(ScreenshotExportSource source) {
    if (auto* window = createWindow())
        window->presentSource(std::move(source));
}
void ImageEditingWindowCoordinator::presentPinnedRecord(const QString& id) {
    if (auto* window = createWindow())
        window->presentPinnedRecord(id);
}
void ImageEditingWindowCoordinator::confirmShutdown(std::function<void(bool)> done) {
    if (m_reviewPending) {
        done(false);
        return;
    }
    m_reviewPending = true;
    auto approved = std::make_shared<QHash<ImageEditingWindow*, QByteArray>>();
    const QPointer<ImageEditingWindowCoordinator> lifetime(this);
    auto advance = std::make_shared<std::function<void(bool)>>();
    const std::weak_ptr<std::function<void(bool)>> weakAdvance = advance;
    *advance = [lifetime, approved, weakAdvance, done = std::move(done)](bool accepted) {
        const auto continuation = weakAdvance.lock();
        if (!continuation)
            return;
        QPointer<ImageEditingWindow> pending;
        if (accepted && lifetime) {
            const auto windows = lifetime->m_windows;
            for (auto window : windows) {
                if (!window)
                    continue;
                const bool prepared = window->preparePendingEdits();
                if (!lifetime)
                    break;
                if (prepared && window && window->dirty() &&
                    approved->value(window) != window->contentCheckpoint()) {
                    pending = window;
                    break;
                }
            }
        }
        if (!accepted || !lifetime || !pending) {
            if (lifetime)
                lifetime->m_reviewPending = false;
            auto complete = done;
            *continuation = {};
            complete(accepted && lifetime);
            return;
        }
        pending->confirmDiscard([pending, approved, continuation](bool accepted) {
            if (accepted && pending)
                approved->insert(pending, pending->contentCheckpoint());
            auto next = *continuation;
            next(accepted);
        });
    };
    auto first = *advance;
    first(true);
}
bool ImageEditingWindowCoordinator::hasUnsavedChanges() const {
    return std::any_of(m_windows.cbegin(), m_windows.cend(),
                       [](const auto& window) { return window && window->dirty(); });
}
bool ImageEditingWindowCoordinator::prepareForUpdateHandoff() {
    Q_ASSERT(QThread::currentThread() == thread());
    if (m_handoffPreparing || m_reviewPending || m_fileImports.active())
        return false;
    const QPointer<ImageEditingWindowCoordinator> lifetime(this);
    m_handoffPreparing = true;
    const auto preparing = qScopeGuard([lifetime] {
        if (lifetime)
            lifetime->m_handoffPreparing = false;
    });
    const auto revision = m_windowRevision;
    const auto windows = m_windows;
    for (auto window : windows) {
        if (!window)
            return false;
        const bool prepared = window->preparePendingEdits(true);
        if (!lifetime || !window || !prepared)
            return false;
        if (m_windowRevision != revision || m_reviewPending || window->dirty())
            return false;
    }
    return m_windowRevision == revision && !m_reviewPending && !m_fileImports.active() &&
           !hasUnsavedChanges();
}
void ImageEditingWindowCoordinator::shutdown() {
    m_fileImports.cancel();
    const auto windows = std::exchange(m_windows, {});
    if (!windows.isEmpty())
        ++m_windowRevision;
    for (auto window : windows) {
        if (!window)
            continue;
        window->shutdown();
        if (window)
            window->deleteLater();
    }
}
bool ImageEditingWindowCoordinator::eventFilter(QObject* object, QEvent* event) {
    if (object == qApp && event->type() == QEvent::Quit && !m_quitApproved) {
        if (!m_quitPending) {
            m_quitPending = true;
            QTimer::singleShot(0, this, [this] {
                const QPointer<ImageEditingWindowCoordinator> lifetime(this);
                confirmShutdown([lifetime](bool accepted) {
                    if (!lifetime)
                        return;
                    lifetime->m_quitPending = false;
                    if (accepted) {
                        lifetime->m_quitApproved = true;
                        QCoreApplication::quit();
                    }
                });
            });
        }
        return true;
    }
    return QObject::eventFilter(object, event);
}
} // namespace snow_shot::presentation
