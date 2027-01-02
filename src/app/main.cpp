#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QStyleHints>

#include "app/main_window.h"
#include "app/theme.h"
#include "engine/process.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("StoryLab");
    QApplication::setApplicationVersion(STORYLAB_VERSION);

    // An app opened from Finder does not know where Homebrew keeps ffmpeg.
    qputenv("PATH", qgetenv("PATH") + ":/opt/homebrew/bin:/usr/local/bin");

    QApplication::setStyle(QStyleFactory::create("Fusion"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
#endif
    app.setStyleSheet(theme::styleSheet());
    QApplication::setWindowIcon(QIcon(theme::logo(256)));

    MainWindow window(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/reels");
    if (!window.library().choices().welcomed) window.showWelcome();
    window.show();
    try {
        storylab::run({"ffmpeg", "-version"});
    } catch (const storylab::Error& problem) {
        QMessageBox::warning(&window, "StoryLab needs ffmpeg", QString::fromStdString(problem.what()));
    }
    return QApplication::exec();
}
