// Tests for the app window. They press the real buttons on a pretend screen,
// with a small clip drawn by ffmpeg.
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QtTest>
#include <cmath>

#include "app/clip_timeline.h"
#include "app/editor_page.h"
#include "app/exporter.h"
#include "app/home_page.h"
#include "app/main_window.h"
#include "app/player.h"
#include "app/project_page.h"
#include "app/room.h"
#include "app/sounds.h"
#include "app/stage.h"
#include "app/welcome_page.h"
#include "engine/process.h"
#include "engine/video_info.h"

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

        QSignalSpy finished(&window.queue(), &Queue::allEnded);
        QTest::mouseClick(button(editor, "Quick Clean"), Qt::LeftButton);
        QVERIFY(window.queue().isBusy());
        QVERIFY(finished.wait(60000));
        QVERIFY(!window.queue().isBusy());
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
        QCOMPARE(window.library().saveClean(reel.id, saved), QString());
        QCOMPARE(contents(saved), contents(reel.clean));
        // Never over the original, even if asked.
        QVERIFY(!window.library().saveClean(reel.id, reel_).isEmpty());
        QCOMPARE(contents(reel_), before);
        QCOMPARE(QDir(folder_.path()).entryList({"*.part"}, QDir::Files | QDir::Hidden).size(), 0);
    }

    void cancelLeavesNothingBehind() {
        MainWindow window(library());
        window.show();
        window.addReels({reel_});
        QSignalSpy cancelled(&window.queue(), &Queue::allEnded);
        QTest::mouseClick(button(window.editor(), "Quick Clean"), Qt::LeftButton);
        QTest::mouseClick(button(window.editor(), "Cancel"), Qt::LeftButton);
        QVERIFY(cancelled.wait(60000));
        QVERIFY(!window.library().reels().first().isClean());
        const QString id = window.library().reels().first().id;
        QCOMPARE(QDir(library() + "/" + id).entryList(QDir::Files | QDir::Hidden), QStringList{"picture.jpg"});
        QVERIFY(button(window.editor(), "Quick Clean")->isVisible());
    }

    void cleansManyAtOnce() {
        // A folder with two good reels, and one that breaks after it was added.
        QDir(folder_.path()).mkdir("many");
        const QString many = folder_.path() + "/many";
        for (const char* name : {"/one.mp4", "/two.mp4", "/three.mp4"}) QVERIFY(QFile::copy(reel_, many + name));
        MainWindow window(library());
        window.show();
        window.addReels({many});
        QCOMPARE(window.library().reels().size(), 3);
        QVERIFY(window.home()->isVisible());  // several reels stay on the first screen
        QVERIFY(QFile::resize(many + "/two.mp4", 1000));

        QSignalSpy ended(&window.queue(), &Queue::allEnded);
        QTest::mouseClick(button(window.home(), "Clean all 3"), Qt::LeftButton);
        QVERIFY(window.queue().isBusy());
        QVERIFY(ended.wait(120000));
        QCOMPARE(window.queue().count(Queue::Step::Cleaned), 2);
        QCOMPARE(window.queue().count(Queue::Step::Failed), 1);
        QVERIFY(button(window.home(), "Clean all")->isEnabled());  // the broken one can be tried again

        // Saving twice must not replace anything.
        QDir(folder_.path()).mkdir("saved");
        window.downloadAll(folder_.path() + "/saved");
        window.downloadAll(folder_.path() + "/saved");
        QCOMPARE(QDir(folder_.path() + "/saved").entryList(QDir::Files | QDir::Hidden),
                 (QStringList{"one_clean.mp4", "one_clean_2.mp4", "three_clean.mp4", "three_clean_2.mp4"}));
    }

    void cancelsAll() {
        QDir(folder_.path()).mkdir("stop");
        const QString many = folder_.path() + "/stop";
        for (const char* name : {"/one.mp4", "/two.mp4"}) QVERIFY(QFile::copy(reel_, many + name));
        MainWindow window(library());
        window.show();
        window.addReels({many});
        QSignalSpy ended(&window.queue(), &Queue::allEnded);
        QTest::mouseClick(button(window.home(), "Clean all 2"), Qt::LeftButton);
        QTest::mouseClick(button(window.home(), "Cancel all"), Qt::LeftButton);
        QVERIFY(ended.wait(60000));
        QCOMPARE(window.queue().count(Queue::Step::Stopped), 2);
        for (const Reel& reel : window.library().reels()) QVERIFY(!reel.isClean());
    }

    void marksByHand() {
        QString id;
        {
            MainWindow window(library());
            window.show();
            window.addReels({reel_});
            EditorPage* editor = window.editor();
            id = editor->current();
            auto* player = editor->findChild<Player*>();
            QTRY_VERIFY_WITH_TIMEOUT(!player->picture().isNull(), 10000);
            QTest::mouseClick(button(editor, "Mark it by hand"), Qt::LeftButton);
            const QRectF area = player->pictureArea();
            const auto at = [&](double x, double y) { return (area.topLeft() + QPointF(x * area.width(), y * area.height())).toPoint(); };
            QTest::mousePress(player, Qt::LeftButton, {}, at(0.8, 0.15));
            QTest::mouseMove(player, at(0.9, 0.2));
            QTest::mouseRelease(player, Qt::LeftButton, {}, at(0.98, 0.3));
            QTest::mouseClick(player, Qt::LeftButton, {}, at(0.5, 0.5));  // a click is not a box
            const auto& marks = window.library().reels().first().marks;
            QCOMPARE(int(marks.size()), 1);
            QVERIFY(std::abs(marks[0].x - 0.8) < 0.02 && std::abs(marks[0].width - 0.18) < 0.02);
            QVERIFY(std::abs(marks[0].y - 0.15) < 0.02 && std::abs(marks[0].height - 0.15) < 0.02);
            QVERIFY(!player->isPlaying());
            QTest::mouseClick(button(editor, "Done"), Qt::LeftButton);

            QSignalSpy ended(&window.queue(), &Queue::allEnded);
            QTest::mouseClick(button(editor, "Quick Clean"), Qt::LeftButton);
            QVERIFY(ended.wait(60000));
            QVERIFY(window.library().reels().first().watermarkRemoved);
        }
        Library again(library());
        QCOMPARE(int(again.find(id)->marks.size()), 1);  // and it is remembered
        QVERIFY(!std::isfinite(again.find(id)->marks[0].to));
    }

    void remembersChoices() {
        {
            MainWindow window(library());
            window.show();
            window.addReels({reel_});
            QVERIFY(window.library().choices().cutEndCard);
            window.editor()->findChildren<QCheckBox*>().first()->click();
            auto* method = window.editor()->findChild<QComboBox*>();
            method->setCurrentIndex(1);
            emit method->activated(1);
        }
        MainWindow again(library());
        QVERIFY(!again.library().choices().cutEndCard);
        QVERIFY(again.library().choices().removeWatermark);
        QCOMPARE(again.library().choices().method, storylab::Method::Blur);
        QCOMPARE(again.editor()->findChild<QComboBox*>()->currentIndex(), 1);
    }

    void editsClips() {
        ProjectClip ten, four;
        ten.reel = "a";
        ten.end = 10;
        four.reel = "b";
        four.start = 2;
        four.end = 6;
        Edit edit;
        edit.insert(0, ten);
        edit.insert(1, four);
        QCOMPARE(edit.length(), 14.0);
        QVERIFY(edit.split(4));
        QCOMPARE(edit.clips().size(), 3);
        QCOMPARE(edit.clips()[0].end, 4.0);
        QCOMPARE(edit.clips()[1].start, 4.0);
        QCOMPARE(edit.length(), 14.0);  // splitting loses nothing
        QVERIFY(!edit.split(4));        // there is a cut already
        QVERIFY(!edit.split(0));
        edit.move(2, 0);
        QCOMPARE(edit.clips()[0].reel, QString("b"));
        QCOMPARE(edit.startOf(1), 4.0);
        double inside = 0;
        QCOMPARE(edit.at(5, &inside), 1);
        QCOMPARE(inside, 1.0);
        QCOMPARE(edit.at(14), 2);  // the very end belongs to the last clip

        const auto before = edit.clips();
        edit.begin();
        for (double end = 6; end > -5; end -= 0.7) edit.trim(0, 2, end, 8);
        QVERIFY(std::abs(edit.clips()[0].length() - Edit::kShortest) < 0.001);  // never shorter
        edit.trim(0, 2, 100, 8);
        QCOMPARE(edit.clips()[0].end, 8.0);  // and never past the end of the reel
        edit.undo();
        QVERIFY(edit.clips() == before);  // a whole drag is one step
        edit.redo();
        QCOMPARE(edit.clips()[0].end, 8.0);
        while (edit.canUndo()) edit.undo();
        QVERIFY(edit.clips().isEmpty());
        while (edit.canRedo()) edit.redo();
        QCOMPARE(edit.clips()[0].end, 8.0);
    }

    void makesAVideo() {
        const QByteArray original = contents(reel_);
        const QString wide = folder_.path() + "/wide.mp4";
        QCOMPARE(storylab::run({"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=blue:s=480x270:r=25:d=4", "-pix_fmt", "yuv420p",
                                wide.toStdString()}).exitCode, 0);
        QString id;
        {
            MainWindow window(library());
            window.show();
            window.activateWindow();  // keys only go to the window in front
            QVERIFY(QTest::qWaitForWindowActive(&window));
            window.library().add(reel_);
            window.library().add(wide);
            QTest::mouseClick(button(window.home(), ""), Qt::LeftButton);  // New project, which draws its own words
            ProjectPage* page = window.project();
            QTRY_VERIFY(page->isVisible());
            id = page->current();
            QVERIFY(!button(page, "Export")->isEnabled());
            const QString first = window.library().reels()[1].id, second = window.library().reels()[0].id;
            page->addReel(first);
            page->addReel(second);
            ClipTimeline* line = page->timeline();
            const auto clips = [&] { return page->edit().clips(); };
            QCOMPARE(clips().size(), 2);
            const double whole = page->edit().length();

            // Trim the end of the blue clip by 2 seconds, with the mouse.
            page->stage()->seek(7.5);
            const auto drag = [&](QPointF from, QPointF to) {
                QTest::mousePress(line, Qt::LeftButton, {}, from.toPoint());
                QTest::mouseMove(line, ((from + to) / 2).toPoint());
                QTest::mouseMove(line, to.toPoint());
                QTest::mouseRelease(line, Qt::LeftButton, {}, to.toPoint());
            };
            QTest::mouseClick(line, Qt::LeftButton, {}, line->clipArea(1).center().toPoint());
            QCOMPARE(line->chosen(), 1);
            QPointF end(line->clipArea(1).right() + 5, line->clipArea(1).center().y());
            drag(end, end - QPointF(124, 0));
            QVERIFY2(std::abs(clips()[1].end - 2) < 0.05, qPrintable(QString::number(clips()[1].end)));
            QVERIFY(page->stage()->position() <= page->edit().length());
            // And its start by half a second.
            const QPointF start(line->clipArea(1).left() - 5, line->clipArea(1).center().y());
            drag(start, start + QPointF(31, 0));
            QVERIFY2(std::abs(clips()[1].start - 0.5) < 0.05, qPrintable(QString::number(clips()[1].start)));

            // Drag it to the front.
            page->stage()->seek(6.9);
            const QPointF middle = line->clipArea(1).center();
            drag(middle, QPointF(line->clipArea(0).left() + 20, middle.y()));
            QCOMPARE(clips()[0].reel, second);
            QCOMPARE(line->chosen(), 0);

            // Split the other one and delete its second half.
            page->stage()->seek(1.5 + 2);
            QTest::mouseClick(button(page, "Split"), Qt::LeftButton);
            QCOMPARE(clips().size(), 3);
            QCOMPARE(line->chosen(), 2);
            QTest::keyClick(page, Qt::Key_Backspace);
            QCOMPARE(clips().size(), 2);
            QVERIFY(std::abs(page->edit().length() - 3.5) < 0.05);

            // All the way back, and forward again.
            const auto made = clips();
            for (int i = 0; i < 5; ++i) QTest::keySequence(page, QKeySequence::Undo);
            QVERIFY(std::abs(page->edit().length() - whole) < 0.001);
            for (int i = 0; i < 5; ++i) QTest::keySequence(page, QKeySequence::Redo);
            QVERIFY(clips() == made);
        }

        // It was saved all along.
        MainWindow window(library());
        window.show();
        QCOMPARE(window.projects().all().size(), 1);
        QCOMPARE(window.projects().usedBy(window.library().reels()[0].id).size(), 1);
        window.openProject(id);
        ProjectPage* page = window.project();
        QVERIFY(std::abs(page->edit().length() - 3.5) < 0.05);

        // It plays from the blue clip into the other one, and stops at the end.
        Stage* stage = page->stage();
        const auto blue = [&] {
            const QColor c = stage->picture().pixelColor(stage->picture().width() / 2, stage->picture().height() / 2);
            return stage->picture().width() > stage->picture().height() && c.blue() > 150 && c.red() < 80;
        };
        QTRY_VERIFY_WITH_TIMEOUT(stage->hasPicture() && blue(), 10000);
        QElapsedTimer clock;
        clock.start();
        stage->togglePlay();
        QTRY_VERIFY_WITH_TIMEOUT(stage->position() > 1.6, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(!blue(), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(!stage->isPlaying(), 15000);
        QVERIFY(std::abs(stage->position() - 3.5) < 0.05);
        QVERIFY2(clock.elapsed() > 3000 && clock.elapsed() < 7000, qPrintable(QString::number(clock.elapsed())));

        QSignalSpy ended(page->exporter(), &Exporter::ended);
        const QString out = folder_.path() + "/my video.mp4";
        page->exportTo(out);
        QVERIFY(ended.wait(90000));
        QCOMPARE(ended.first()[1].toString(), QString());
        const auto info = storylab::readVideoInfo(out.toStdString());
        QCOMPARE(info.width, 1080);
        QCOMPARE(info.height, 1920);
        QVERIFY(std::abs(double(info.frameTimes.size()) - 105) <= 2);

        // Never over a reel, and the originals are as they were.
        page->exportTo(reel_);
        QVERIFY(!page->exporter()->isBusy());
        QCOMPARE(contents(reel_), original);
    }

    void findsBeats() {
        // A drum every half second, over a steady hum.
        const QString song = folder_.path() + "/drums.wav";
        QCOMPARE(storylab::run({"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i",
                                "aevalsrc='0.6*sin(2*PI*60*t)*exp(-12*mod(t,0.5))+0.05*sin(2*PI*440*t)':s=44100:d=10", song.toStdString()}).exitCode, 0);
        const Sound sound = sounds::read(song);
        QVERIFY(std::abs(sound.length - 10) < 0.05);
        QCOMPARE(int(sound.loud.size()), 500);
        QVERIFY2(sound.beats.size() >= 18 && sound.beats.size() <= 20, qPrintable(QString::number(sound.beats.size())));
        for (const double beat : sound.beats) QVERIFY(std::abs(beat * 2 - std::round(beat * 2)) < 0.08);
        QVERIFY(sounds::read(folder_.path() + "/nothing.wav").isEmpty());
        QVERIFY(sounds::findBeats(QVector<float>(500, 0.1f), 50).isEmpty());  // a steady sound has no beat
    }

    void addsTextAndMusic() {
        const QString song = folder_.path() + "/my song.wav", dark = folder_.path() + "/dark.mp4";
        QCOMPARE(storylab::run({"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i",
                                "aevalsrc='0.6*sin(2*PI*60*t)*exp(-12*mod(t,0.5))|0.6*sin(2*PI*60*t)*exp(-12*mod(t,0.5))':s=44100:d=20", song.toStdString()}).exitCode, 0);
        QCOMPARE(storylab::run({"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=0x203060:s=540x960:r=30:d=4", "-pix_fmt", "yuv420p",
                                dark.toStdString()}).exitCode, 0);
        MainWindow window(library());
        window.resize(1280, 820);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        const QString reel = window.library().add(dark);
        const QString id = window.projects().create();
        window.openProject(id);
        ProjectPage* page = window.project();
        ClipTimeline* line = page->timeline();
        Stage* stage = page->stage();
        page->addReel(reel);
        page->addReel(reel);
        QTRY_VERIFY_WITH_TIMEOUT(stage->hasPicture(), 10000);
        const auto drag = [](QWidget* on, QPointF from, QPointF to) {
            QTest::mousePress(on, Qt::LeftButton, {}, from.toPoint());
            QTest::mouseMove(on, ((from + to) / 2).toPoint());
            QTest::mouseMove(on, to.toPoint());
            QTest::mouseRelease(on, Qt::LeftButton, {}, to.toPoint());
        };

        // Add a title at one second, and type other words.
        stage->seek(1);
        page->addText(text_art::styles()[0].text);
        QCOMPARE(line->chosenText(), 0);
        auto* words = page->findChild<QPlainTextEdit*>();
        QTest::keyClicks(words, "HELLO s");  // the key S must not split the clip here
        QCOMPARE(page->edit().texts()[0].words, QString("HELLO s"));
        QCOMPARE(page->edit().clips().size(), 2);

        // Move it on the video, and make it bigger with a corner.
        page->setFocus();
        stage->seek(2);
        const TextItem before = page->edit().texts()[0];
        const QPointF middle = stage->textArea(0).center();
        drag(stage, middle, middle + QPointF(30, 60));
        QVERIFY(page->edit().texts()[0].x > before.x + 0.03 && page->edit().texts()[0].y > before.y + 0.03);
        const QPointF corner = stage->textArea(0).bottomRight() + QPointF(5, 3);
        drag(stage, corner, corner + QPointF(20, 8));
        QVERIFY(page->edit().texts()[0].size > before.size + 5);

        // On the timeline, make it end a second earlier and move it.
        const double length = page->edit().texts()[0].length;
        QPointF end(line->textArea(0).right() + 5, line->textArea(0).center().y());
        drag(line, end, end - QPointF(62, 0));
        QVERIFY(std::abs(page->edit().texts()[0].length - length + 1) < 0.15);
        drag(line, line->textArea(0).center(), line->textArea(0).center() + QPointF(31, 0));
        QVERIFY(std::abs(page->edit().texts()[0].at - 1.5) < 0.15);

        // Music below it. Cuts then jump to its beats.
        page->addSongs({song});
        page->addMusic(song);
        QCOMPARE(page->edit().music().size(), 1);
        QVERIFY(std::abs(page->edit().music()[0].length() - 8) < 0.05);  // as long as the video
        QTest::mouseClick(line, Qt::LeftButton, {}, line->clipArea(0).center().toPoint());
        end = QPointF(line->clipArea(0).right() + 5, line->clipArea(0).center().y());
        drag(line, end, end - QPointF(62 * 0.57, 0));
        const double cut = page->edit().clips()[0].length();
        QVERIFY2(std::abs(cut - 3.5) < 0.05, qPrintable(QString::number(cut)));

        // Volumes. Muting is one step back.
        for (QCheckBox* box : page->findChildren<QCheckBox*>()) {
            if (box->text() == "Sound") box->click();
        }
        QVERIFY(page->edit().clips()[0].muted);
        page->undo();
        QVERIFY(!page->edit().clips()[0].muted);

        // It all comes back when the project is opened again.
        const Content made = page->edit().content();
        QVERIFY(Projects(library() + "/projects").find(id)->content == made);

        // The finished video looks like the preview.
        stage->seek(2.5);
        QTest::qWait(400);
        line->choose(-1);
        stage->chooseText(-1);
        const QPixmap shot = stage->grab();
        const QSizeF fit = QSizeF(1080, 1920).scaled(stage->size(), Qt::KeepAspectRatio);
        const double ratio = shot.devicePixelRatio();
        const QImage preview = shot.toImage().copy(QRectF((stage->width() - fit.width()) / 2 * ratio, (stage->height() - fit.height()) / 2 * ratio, fit.width() * ratio, fit.height() * ratio).toRect())
                                   .scaled(270, 480, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QSignalSpy ended(page->exporter(), &Exporter::ended);
        const QString out = folder_.path() + "/with text.mp4", still = folder_.path() + "/still.png";
        page->exportTo(out);
        QVERIFY(ended.wait(90000));
        QCOMPARE(ended.first()[1].toString(), QString());
        QCOMPARE(storylab::run({"ffmpeg", "-v", "error", "-y", "-ss", "2.5", "-i", out.toStdString(), "-frames:v", "1", still.toStdString()}).exitCode, 0);
        const QImage exported = QImage(still).scaled(270, 480, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        // The words must be in the same place and the same size, and the colours
        // behind them the same. Players differ by a shade or two.
        int white = 0, apart = 0, counted = 0;
        double behind[3] = {0, 0, 0};
        for (int y = 0; y < 480; ++y) {
            for (int x = 0; x < 270; ++x) {
                const QRgb one = preview.pixel(x, y), two = exported.pixel(x, y);
                white += qGray(two) > 150;
                // Scaling moves the soft edges of letters by up to a pixel, so look around a little.
                bool near = false;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) near = near || (preview.valid(x + dx, y + dy) && (qGray(preview.pixel(x + dx, y + dy)) > 150) == (qGray(two) > 150));
                }
                apart += !near;
                if (y > 120) continue;  // no words up there
                behind[0] += qRed(one) - qRed(two);
                behind[1] += qGreen(one) - qGreen(two);
                behind[2] += qBlue(one) - qBlue(two);
                ++counted;
            }
        }
        QVERIFY(white > 500);
        QVERIFY2(apart < white / 100, qPrintable(QString("%1 of %2").arg(apart).arg(white)));
        for (double& value : behind) value /= counted;
        const QString colours = QString("red %1, green %2, blue %3").arg(behind[0]).arg(behind[1]).arg(behind[2]);
        qInfo() << "the preview differs by" << colours;
        QVERIFY2(std::abs(behind[0]) < 5 && std::abs(behind[1]) < 5 && std::abs(behind[2]) < 5, qPrintable(colours));
        QVERIFY(sounds::read(out).beats.size() > 8);  // and the music
    }

    void tidiesEmptyProjects() {
        MainWindow window(library());
        window.show();
        window.openProject(window.projects().create());
        QTest::mouseClick(window.project()->findChildren<QPushButton*>().first(), Qt::LeftButton);  // back
        QVERIFY(window.home()->isVisible());
        QVERIFY(window.projects().all().isEmpty());
    }

    void welcomes() {
        {
            MainWindow window(library());
            QVERIFY(!window.library().choices().welcomed);
            window.showWelcome();
            window.show();
            window.activateWindow();
            QVERIFY(QTest::qWaitForWindowActive(&window));
            WelcomePage* page = window.welcome();
            QVERIFY(page->isVisible());
            Room* room = page->room();
            const double before = room->position();
            QTRY_VERIFY_WITH_TIMEOUT(room->position() > before + 5, 5000);  // it plays by itself

            // Press the scissors on the monitor, and then a small picture. Aim
            // again each time, because the room moves with the mouse.
            const int clips = room->clipCount();
            QTest::mouseClick(room, Qt::LeftButton, {}, room->cutPoint().toPoint());
            QCOMPARE(room->clipCount(), clips + 1);
            QTest::mouseClick(room, Qt::LeftButton, {}, room->picturePoint(5).toPoint());
            QCOMPARE(room->clipCount(), clips + 2);

            // Drag through the clips.
            const double at = room->position();
            const QPoint from(300, room->height() - 60);
            QTest::mousePress(room, Qt::LeftButton, {}, from);
            QTest::mouseMove(room, from - QPoint(60, 0));
            QTest::mouseMove(room, from - QPoint(120, 0));
            QVERIFY(room->position() > at + 60);
            QTest::mouseRelease(room, Qt::LeftButton, {}, from - QPoint(120, 0));

            // Google is not ready, and must not pretend to be.
            QTest::mouseClick(page->findChildren<QPushButton*>()[0], Qt::LeftButton);
            QVERIFY(page->isVisible());

            QTest::mouseClick(button(page, "Continue without an account  →"), Qt::LeftButton);
            QVERIFY(window.home()->isVisible());
            // From here on, it only comes back when asked for.
            QTest::mouseClick(button(window.home(), "Welcome page"), Qt::LeftButton);
            QVERIFY(page->isVisible());
        }
        QVERIFY(Library(library()).choices().welcomed);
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
