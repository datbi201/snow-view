#ifndef SNOW_SHOT_APP_SHELLIMAGELAUNCH_H
#define SNOW_SHOT_APP_SHELLIMAGELAUNCH_H

#include "snow_shot/image/supportedimagefiles.h"
#include "snow_shot/platform/windows/shellcontextmenumode.h"

#include <QDir>
#include <QFileInfo>
#include <QUuid>
#include <algorithm>
#include <QStringList>
#include <optional>

namespace snow_shot::app {

// Consume argv[0] in the launching process. IPC and updater replays carry typed operands,
// so a receiving instance can run from a different installation directory.
[[nodiscard]] inline QStringList processLaunchOperands(const QStringList& processArguments) {
    auto operands = processArguments.mid(1);
#ifdef Q_OS_WIN
    if (std::none_of(operands.cbegin(), operands.cend(),
                     [](const QString& arg) { return arg.startsWith(u"--"); })) {
        // SnowView 1.6.9-0.5: "Open with" passes bare paths. Images open in the viewer window
        // (not a pinned window); other supported documents keep the upstream pin behaviour.
        const auto images = image::supportedImageFileExtensions();
        QStringList typed;
        for (const auto& operand : operands) {
            if (QDir::isAbsolutePath(operand))
                typed.append(images.contains(QFileInfo(operand).suffix().toLower())
                                 ? QStringLiteral("--view-with-snow-shot")
                                 : QStringLiteral("--edit-with-snow-shot"));
            typed.append(operand);
        }
        return typed;
    }
#endif
    return operands;
}

struct ShellImageLaunchRequest {
    bool requested = false;
    bool valid = true;
    QStringList paths;
    QStringList viewPaths;
    QStringList replayArguments;
};

[[nodiscard]] inline std::optional<platform::windows::ShellAction>
shellFileAction(QStringView argument) {
    using namespace platform::windows;
    if (argument == u"--edit-with-snow-shot")
        return ShellAction::Pin;
    const QLatin1StringView prefix(shellFileArgumentPrefix);
    if (!argument.startsWith(prefix))
        return std::nullopt;
    const auto id = argument.sliced(prefix.size());
    for (size_t index = 0; index < shellActionIds.size(); ++index) {
        if (id == QLatin1StringView(shellActionIds[index]))
            return static_cast<ShellAction>(index);
    }
    return std::nullopt;
}

[[nodiscard]] inline bool isValidShellImagePath(const QString& path) {
    bool valid = !path.isEmpty() && !path.contains(u'"') && QDir::isAbsolutePath(path);
#ifdef Q_OS_WIN
    const QString normalized = QDir::fromNativeSeparators(path);
    const bool driveAbsolute = normalized.size() >= 3 && normalized.at(0).toUpper() >= u'A' &&
                               normalized.at(0).toUpper() <= u'Z' && normalized.at(1) == u':' &&
                               normalized.at(2) == u'/';
    const bool uncAbsolute = normalized.startsWith(QStringLiteral("//")) &&
                             normalized.split(u'/', Qt::SkipEmptyParts).size() >= 2;
    valid = valid && (driveAbsolute || uncAbsolute);
#endif
    for (const QChar character : path)
        valid = valid && character.category() != QChar::Other_Control;
    return valid;
}

// Explorer supplies a separate typed operand for each shell invocation. Repeated pairs also
// preserve multiple requests across an updater relaunch without parsing a shell command string.
[[nodiscard]] inline ShellImageLaunchRequest
parseShellImageLaunchRequest(const QStringList& arguments) {
    ShellImageLaunchRequest request;
    for (qsizetype index = 0; index < arguments.size(); ++index) {
        const auto argument = arguments.at(index);
        if (argument == u"--explorer-selection") {
            request.requested = true;
            if (++index >= arguments.size()) {
                request.valid = false;
                break;
            }
            const auto token = arguments.at(index);
            const QUuid uuid(token);
            if (uuid.isNull() || uuid.toString().compare(token, Qt::CaseInsensitive) != 0) {
                request.valid = false;
                break;
            }
            request.replayArguments << argument << token;
            continue;
        }
        const bool isEdit = argument == u"--edit-with-snow-shot";
        const bool isView = argument == u"--view-with-snow-shot";
        const bool isExplorerAction =
            !isEdit && !isView &&
            argument.startsWith(QLatin1StringView(platform::windows::shellFileArgumentPrefix));
        if (!isEdit && !isView && !isExplorerAction)
            continue;
        request.requested = true;
        if ((!isView && !shellFileAction(argument)) || ++index >= arguments.size()) {
            request.valid = false;
            break;
        }
        const QString& path = arguments.at(index);
        if (!isValidShellImagePath(path)) {
            request.valid = false;
            break;
        }
        if (isView)
            request.viewPaths.append(path);
        else
            request.paths.append(path);
        request.replayArguments << argument << path;
    }
    if (!request.valid) {
        request.paths.clear();
        request.viewPaths.clear();
        request.replayArguments.clear();
    }
    return request;
}

[[nodiscard]] inline QStringList shellImageLaunchArgumentsForFlag(const QString& flag,
                                                                  const QStringList& paths) {
    QStringList arguments;
    for (const QString& path : paths) {
        arguments.append(flag);
        arguments.append(path);
    }
    return arguments;
}

[[nodiscard]] inline QStringList shellImageLaunchArguments(const QStringList& paths) {
    return shellImageLaunchArgumentsForFlag(QStringLiteral("--edit-with-snow-shot"), paths);
}

[[nodiscard]] inline QStringList shellImageViewLaunchArguments(const QStringList& paths) {
    return shellImageLaunchArgumentsForFlag(QStringLiteral("--view-with-snow-shot"), paths);
}

} // namespace snow_shot::app

#endif // SNOW_SHOT_APP_SHELLIMAGELAUNCH_H
