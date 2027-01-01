// Tests for the app window. They press the real buttons on a pretend screen,
// with a small clip drawn by ffmpeg.
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "app/editor_page.h"
#include "app/main_window.h"
#include "app/player.h"
#include "engine/process.h"

class WindowTests : public QObject {
    Q_OBJECT

private:
    QTemporaryDir folder_;
    QString reel_;

    static QPushButton* button(QWidget* in, const QString& text) {
        for (QPushButton* b : in->findChildren<QPushButton*>()) {
            if (b->text().trimmed() == text) return b;
        }
        return nullptr;
    }
    static QByteArray contents(const QString& file) {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    QString library() const { return folder_.path() + "/library-" + QTest::currentTestFunction(); }

private slots:
    void initTestCase() {
        // 3 seconds of a moving picture, then an ending like Instagram's.
        reel_ = folder_.path() + "/my \"first\" reel.mp4";
        const std::string logo = "drawbox=x=iw/2-0.07*iw:y=ih/2-0.13*iw:w=0.14*iw:h=0.14*iw:t=8:color=";
        const auto made = storylab::run(
            {"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=270x480:r=30:d=3", "-f", "lavfi", "-i",
             "sine=frequency=440:duration=6.9", "-vf",
             "drawbox=x=0.86*iw:y=0.2*ih:w=0.07*iw:h=0.07*iw:t=2:color=white:enable='lt(t,2.99)',"
             "tpad=stop_mode=clone:stop=117,drawbox=c=black@0.74:t=fill:enable='gte(t,2.99)'," +
                 logo + "white:enable='gte(t,2.99)'," + logo + "0xE1306C:enable='between(t,3.6,5.6)'",
             "-c:v", "libx264", "-preset", "veryfast", "-bf", "0", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest",
             "file:" + reel_.toStdString()});
        QCOMPARE(made.exitCode, 0);
    }

    void cleansAndDownloads() {
        const QByteArray before = contents(reel_);
        MainWindow window(library());
        window.show();
        window.addReels({reel_});
        QCOMPARE(window.library().reels().size(), 1);
        EditorPage* editor = window.editor();
        QVERIFY(editor->isVisible());
        QPushButton* download = button(editor, "Download");
        QVERIFY(!download->isEnabled());

        auto* player = editor->findChild<Player*>();
        QTRY_VERIFY_WITH_TIMEOUT(!player->picture().isNull(), 10000);
        player->seek(1);
        QTRY_VERIFY_WITH_TIMEOUT(std::abs(player->position() - 1) < 0.1, 5000);

        QSignalSpy finished(&window.cleaner(), &Cleaner::finished);
        QTest::mouseClick(button(editor, "Quick Clean"), Qt::LeftButton);
        QVERIFY(window.cleaner().isBusy());
        QVERIFY(finished.wait(60000));
        QVERIFY(!window.cleaner().isBusy());
        const Reel reel = window.library().reels().first();
        QVERIFY(reel.isClean());
        QVERIFY(std::abs(reel.secondsCut - 3.9) < 0.05);
        QVERIFY(download->isEnabled());

        // The clean reel is shown at the same moment, and so is the original.
        QVERIFY(player->isShowingClean());
        QTRY_VERIFY_WITH_TIMEOUT(!player->picture().isNull() && std::abs(player->position() - 1) < 0.1, 10000);
        QVERIFY(std::abs(player->duration() - 3) < 0.1);
        QTest::mouseClick(button(editor, "Before"), Qt::LeftButton);
        QVERIFY(!player->isShowingClean());
        QTRY_VERIFY_WITH_TIMEOUT(std::abs(player->position() - 1) < 0.1, 5000);
        // Further on, where the clean reel has already ended.
        player->seek(5);
        QTRY_VERIFY_WITH_TIMEOUT(std::abs(player->position() - 5) < 0.1, 5000);
        QTest::mouseClick(button(editor, "After"), Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(player->position() > 2.8 && player->position() < 3.05, 5000);

        const QString saved = folder_.path() + "/saved.mp4";
        QCOMPARE(editor->saveTo(saved), QString());
        QCOMPARE(contents(saved), contents(reel.clean));
        // Never over the original, even if asked.
        QVERIFY(!editor->saveTo(reel_).isEmpty());
        QCOMPARE(contents(reel_), before);
        QCOMPARE(QDir(folder_.path()).entryList({"*.part"}, QDir::Files | QDir::Hidden).size(), 0);
    }

    void cancelLeavesNothingBehind() {
        MainWindow window(library());
        window.show();
        window.addReels({reel_});
        QSignalSpy cancelled(&window.cleaner(), &Cleaner::cancelled);
        QTest::mouseClick(button(window.editor(), "Quick Clean"), Qt::LeftButton);
        QTest::mouseClick(button(window.editor(), "Cancel"), Qt::LeftButton);
        QVERIFY(cancelled.wait(60000));
        QVERIFY(!window.library().reels().first().isClean());
        const QString id = window.library().reels().first().id;
        QCOMPARE(QDir(library() + "/" + id).entryList(QDir::Files | QDir::Hidden), QStringList{"picture.jpg"});
        QVERIFY(button(window.editor(), "Quick Clean")->isVisible());
    }

    void remembersReels() {
        QString id;
        {
            Library library1(library());
            id = library1.add(reel_);
            QCOMPARE(library1.add(reel_), id);  // the same reel is not added twice
        }
        Library again(library());
        QCOMPARE(again.reels().size(), 1);
        QCOMPARE(again.reels().first().id, id);
        QVERIFY(!again.thumbnail(id).isNull());
        again.remove(id);
        QVERIFY(again.reels().isEmpty());
        QVERIFY(QFile::exists(reel_));  // removing never touches the original
        QVERIFY(!QDir(library() + "/" + id).exists());
    }

    void refusesOtherFiles() {
        const QString notes = folder_.path() + "/notes.mp4";
        QFile file(notes);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not a video");
        file.close();
        Library library1(library());
        bool refused = false;
        try {
            library1.add(notes);
        } catch (const storylab::Error&) {
            refused = true;
        }
        QVERIFY(refused);
        QVERIFY(library1.reels().isEmpty());
    }

    void showsAndSteps() {
        MainWindow window(library());
        window.show();
        window.addReels({reel_});
        auto* player = window.editor()->findChild<Player*>();
        // All of this is without pressing play.
        QTRY_VERIFY_WITH_TIMEOUT(!player->picture().isNull(), 10000);
        const QImage first = player->picture().copy();
        QVERIFY(player->duration() > 6);
        player->seek(1);
        QTRY_VERIFY_WITH_TIMEOUT(std::abs(player->position() - 1) < 0.1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(player->picture() != first, 5000);
        const QImage second = player->picture().copy();
        player->step(3);
        QTRY_VERIFY_WITH_TIMEOUT(std::abs(player->position() - 1.1) < 0.05, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(player->picture() != second, 5000);
        QVERIFY(!player->isPlaying());
        player->togglePlay();
        QTRY_VERIFY_WITH_TIMEOUT(player->position() > 1.5, 5000);
    }
};

QTEST_MAIN(WindowTests)
#include "window_tests.moc"
