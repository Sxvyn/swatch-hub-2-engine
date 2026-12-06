// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lichii/swatch/swatch_sound.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <vector>
#include <QActionGroup>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#ifdef SWATCH_HAS_MULTIMEDIA
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QSoundEffect>
#endif

#include "lichii/swatch/swatch_home.h"

namespace SwatchHub {

namespace {

constexpr int Rate = 44100;
constexpr double Pi = std::numbers::pi;
// Bump when the synthesized sounds change, so old cached files are replaced
constexpr int SoundVersion = 1;

QSettings Store() {
    return QSettings(QStringLiteral("SwatchHub2"), QStringLiteral("SwatchHub2"));
}

double Midi(double note) {
    return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
}

/// Writes 16-bit PCM WAV (interleaved if stereo).
bool WriteWav(const QString& path, const std::vector<float>& samples, int channels) {
    float peak = 0.0001f;
    for (const float s : samples) {
        peak = std::max(peak, std::abs(s));
    }
    const float gain = peak > 0.89f ? 0.89f / peak : 1.0f;
    QByteArray data;
    data.resize(static_cast<qsizetype>(samples.size() * 2));
    auto* out = reinterpret_cast<qint16*>(data.data());
    for (std::size_t i = 0; i < samples.size(); ++i) {
        out[i] = static_cast<qint16>(std::lround(std::clamp(samples[i] * gain, -1.0f, 1.0f) * 32767));
    }
    QByteArray header;
    const auto put32 = [&header](quint32 v) {
        for (int i = 0; i < 4; ++i) header.append(static_cast<char>((v >> (8 * i)) & 0xff));
    };
    const auto put16 = [&header](quint16 v) {
        header.append(static_cast<char>(v & 0xff));
        header.append(static_cast<char>(v >> 8));
    };
    header.append("RIFF");
    put32(static_cast<quint32>(36 + data.size()));
    header.append("WAVEfmt ");
    put32(16);
    put16(1);
    put16(static_cast<quint16>(channels));
    put32(Rate);
    put32(static_cast<quint32>(Rate * channels * 2));
    put16(static_cast<quint16>(channels * 2));
    put16(16);
    header.append("data");
    put32(static_cast<quint32>(data.size()));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.write(header);
    f.write(data);
    return true;
}

/// A short bell-like blip: `notes` (frequency, start seconds) with a fast decay.
std::vector<float> Blip(std::initializer_list<std::pair<double, double>> notes, double length,
                        double decay, double amp) {
    std::vector<float> s(static_cast<std::size_t>(length * Rate), 0.0f);
    for (const auto& [freq, start] : notes) {
        const auto first = static_cast<std::size_t>(start * Rate);
        for (std::size_t i = first; i < s.size(); ++i) {
            const double t = double(i - first) / Rate;
            const double env = std::min(1.0, t / 0.002) * std::exp(-t / decay);
            s[i] += static_cast<float>(amp * env *
                                       (std::sin(2 * Pi * freq * t) +
                                        0.25 * std::sin(2 * Pi * freq * 2 * t) * std::exp(-t / (decay * 0.5))));
        }
    }
    // Soft end
    const std::size_t tail = std::min<std::size_t>(s.size(), Rate / 200);
    for (std::size_t i = 0; i < tail; ++i) {
        s[s.size() - 1 - i] *= static_cast<float>(i) / tail;
    }
    return s;
}

/// The built-in Home track: a calm, seamless 20 second loop (stereo). Electric-piano style
/// arpeggios over a soft pad and a round bass, F maj7 / G6 / E m7 / A m9.
std::vector<float> HomeTrack() {
    constexpr double Bpm = 96.0;
    constexpr double Beat = 60.0 / Bpm;
    constexpr double ChordLen = Beat * 8; // two bars
    const std::array<std::array<int, 4>, 4> chords{{
        {53, 57, 60, 64}, // Fmaj7
        {55, 59, 62, 64}, // G6
        {52, 55, 59, 62}, // Em7
        {57, 60, 64, 71}, // Am9 (no root doubling)
    }};
    const std::array<int, 4> roots{41, 43, 40, 45};
    const std::size_t frames = static_cast<std::size_t>(ChordLen * 4 * Rate);
    std::vector<double> left(frames, 0.0), right(frames, 0.0);

    // Adds a voice that may run past the end of the loop: the overflow wraps to the start
    const auto add = [&](double start, double length, double pan, auto&& voice) {
        const auto first = static_cast<std::size_t>(start * Rate);
        const auto count = static_cast<std::size_t>(length * Rate);
        const double l = std::cos(pan * Pi / 2), r = std::sin(pan * Pi / 2);
        for (std::size_t i = 0; i < count; ++i) {
            const double v = voice(double(i) / Rate);
            const std::size_t at = (first + i) % frames;
            left[at] += v * l;
            right[at] += v * r;
        }
    };

    for (int c = 0; c < 4; ++c) {
        const double start = c * ChordLen;
        // Pad: slow swell, two slightly detuned sines per note, overlapping the next chord
        for (const int n : chords[static_cast<std::size_t>(c)]) {
            const double f = Midi(n);
            add(start, ChordLen + 1.6, 0.5, [f](double t) {
                const double env = std::min(1.0, t / 1.4) * std::min(1.0, std::max(0.0, (ChordLen + 1.6 - t) / 1.8));
                return 0.035 * env *
                       (std::sin(2 * Pi * f * 1.0015 * t) + std::sin(2 * Pi * f * 0.9985 * t) +
                        0.25 * std::sin(2 * Pi * f * 2 * t));
            });
        }
        // Bass on beats 1 and 3
        for (int b = 0; b < 8; b += 2) {
            const double f = Midi(roots[static_cast<std::size_t>(c)]);
            add(start + b * Beat, Beat * 2.2, 0.5, [f](double t) {
                const double env = std::min(1.0, t / 0.01) * std::exp(-t / 0.7);
                return 0.16 * env * (std::sin(2 * Pi * f * t) + 0.15 * std::sin(2 * Pi * f * 2 * t));
            });
        }
        // Arpeggio: eighth notes, an octave up, swinging gently between left and right
        static constexpr std::array<int, 16> pattern{0, 1, 2, 3, 2, 1, 2, 3, 0, 2, 1, 3, 2, 3, 1, 2};
        for (int k = 0; k < 16; ++k) {
            const int note = chords[static_cast<std::size_t>(c)][static_cast<std::size_t>(pattern[static_cast<std::size_t>(k)])] + 12;
            const double f = Midi(note);
            const double accent = (k % 4 == 0) ? 1.0 : 0.78;
            const double pan = 0.5 + 0.22 * std::sin(k * Pi / 4);
            const auto pluck = [f, accent](double t) {
                const double env = std::min(1.0, t / 0.004) * std::exp(-t / 0.42);
                return 0.085 * accent * env *
                       (std::sin(2 * Pi * f * t) + 0.35 * std::sin(2 * Pi * f * 2 * t) * std::exp(-t / 0.15) +
                        0.08 * std::sin(2 * Pi * f * 3 * t) * std::exp(-t / 0.08));
            };
            add(start + k * Beat / 2, 1.8, pan, pluck);
            // Echo, three eighths later, from the other side
            add(start + k * Beat / 2 + Beat * 1.5, 1.8, 1.0 - pan,
                [pluck](double t) { return 0.28 * pluck(t); });
        }
    }

    std::vector<float> out(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        out[i * 2] = static_cast<float>(std::tanh(left[i] * 1.2));
        out[i * 2 + 1] = static_cast<float>(std::tanh(right[i] * 1.2));
    }
    return out;
}

QString SoundsFolder() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (base.isEmpty()) {
        base = QDir::tempPath();
    }
    const QString dir = base + QStringLiteral("/swatch-sounds");
    QDir().mkpath(dir);
    return dir;
}

/// Path of a generated sound, creating it the first time.
QString Generated(const QString& name, const std::function<std::vector<float>()>& make, int channels) {
    const QString path = SoundsFolder() + QStringLiteral("/%1-v%2.wav").arg(name).arg(SoundVersion);
    if (!QFileInfo::exists(path)) {
        WriteWav(path, make(), channels);
    }
    return path;
}

} // namespace

struct Sound::Impl {
#ifdef SWATCH_HAS_MULTIMEDIA
    std::array<QSoundEffect*, 4> effects{};
    QMediaPlayer* player = nullptr;
    QAudioOutput* output = nullptr;
    QTimer fade;
    double level = 0.0;  // current music level 0..1
    double target = 0.0; // where the fade is heading
#endif
};

Sound::Sound(QObject* parent) : QObject(parent), impl(new Impl) {
    auto s = Store();
    sounds_on = s.value(QStringLiteral("sound/menu_sounds"), true).toBool();
    music_on = s.value(QStringLiteral("sound/home_music"), true).toBool();
    volume = std::clamp(s.value(QStringLiteral("sound/volume"), 60).toInt(), 0, 100);
    music_file = s.value(QStringLiteral("sound/music_file")).toString();

#ifdef SWATCH_HAS_MULTIMEDIA
    const std::array<QString, 4> files{
        Generated(QStringLiteral("move"), [] { return Blip({{1568.0, 0.0}}, 0.09, 0.018, 0.22); }, 1),
        Generated(QStringLiteral("select"), [] { return Blip({{1046.5, 0.0}, {1568.0, 0.045}}, 0.22, 0.05, 0.25); }, 1),
        Generated(QStringLiteral("back"), [] { return Blip({{1568.0, 0.0}, {1046.5, 0.045}}, 0.22, 0.05, 0.22); }, 1),
        Generated(QStringLiteral("open"), [] { return Blip({{784.0, 0.0}, {1174.7, 0.0}, {1568.0, 0.03}}, 0.3, 0.08, 0.16); }, 1),
    };
    for (std::size_t i = 0; i < files.size(); ++i) {
        auto* e = new QSoundEffect(this);
        e->setSource(QUrl::fromLocalFile(files[i]));
        impl->effects[i] = e;
    }
    impl->output = new QAudioOutput(this);
    impl->output->setVolume(0.0f);
    impl->player = new QMediaPlayer(this);
    impl->player->setAudioOutput(impl->output);
    impl->player->setLoops(QMediaPlayer::Infinite);
    impl->fade.setInterval(30);
    connect(&impl->fade, &QTimer::timeout, this, [this] {
        const double step = 0.04;
        if (std::abs(impl->target - impl->level) <= step) {
            impl->level = impl->target;
            impl->fade.stop();
            if (impl->level <= 0.0) {
                impl->player->pause();
            }
        } else {
            impl->level += impl->target > impl->level ? step : -step;
        }
        impl->output->setVolume(static_cast<float>(impl->level * volume / 100.0 * 0.8));
    });
#endif
    Apply();
}

Sound::~Sound() {
    delete impl;
}

void Sound::Play(int which) {
#ifdef SWATCH_HAS_MULTIMEDIA
    if (!sounds_on || which < 0 || which >= int(impl->effects.size())) {
        return;
    }
    QSoundEffect* e = impl->effects[static_cast<std::size_t>(which)];
    e->setVolume(static_cast<float>(volume / 100.0));
    e->stop();
    e->play();
#else
    (void)which;
#endif
}

void Sound::SetVisible(int source, bool visible) {
    const unsigned bit = 1u << std::clamp(source, 0, 30);
    visible_mask = visible ? (visible_mask | bit) : (visible_mask & ~bit);
    Apply();
}

void Sound::Apply() {
#ifdef SWATCH_HAS_MULTIMEDIA
    const QUrl want = QUrl::fromLocalFile(
        music_file.isEmpty() || !QFileInfo::exists(music_file)
            ? Generated(QStringLiteral("home-music"), [] { return HomeTrack(); }, 2)
            : music_file);
    if (impl->player->source() != want) {
        impl->player->setSource(want);
    }
    const bool play = music_on && visible_mask != 0 && volume > 0;
    impl->target = play ? 1.0 : 0.0;
    if (play && impl->player->playbackState() != QMediaPlayer::PlayingState) {
        impl->player->play();
    }
    impl->output->setVolume(static_cast<float>(impl->level * volume / 100.0 * 0.8));
    if (impl->level != impl->target) {
        impl->fade.start();
    }
#endif
}

void Sound::Save() const {
    auto s = Store();
    s.setValue(QStringLiteral("sound/menu_sounds"), sounds_on);
    s.setValue(QStringLiteral("sound/home_music"), music_on);
    s.setValue(QStringLiteral("sound/volume"), volume);
    s.setValue(QStringLiteral("sound/music_file"), music_file);
}

void Sound::ShowMenu(QWidget* parent, QPoint global_pos) {
    QMenu menu(parent);
#ifndef SWATCH_HAS_MULTIMEDIA
    menu.addAction(tr("Sound isn't available in this build"))->setEnabled(false);
#endif
    QAction* sounds = menu.addAction(tr("Menu sounds"));
    sounds->setCheckable(true);
    sounds->setChecked(sounds_on);
    connect(sounds, &QAction::toggled, this, [this](bool on) {
        sounds_on = on;
        Save();
        Play(SoundSelect);
    });
    QAction* music = menu.addAction(tr("Home music"));
    music->setCheckable(true);
    music->setChecked(music_on);
    connect(music, &QAction::toggled, this, [this](bool on) {
        music_on = on;
        Save();
        Apply();
    });

    QMenu* vol = menu.addMenu(tr("Volume"));
    auto* group = new QActionGroup(vol);
    const std::array<std::pair<QString, int>, 4> levels{{
        {tr("Low"), 30}, {tr("Medium"), 60}, {tr("High"), 85}, {tr("Max"), 100}}};
    for (const auto& [label, value] : levels) {
        QAction* a = vol->addAction(label);
        a->setCheckable(true);
        a->setChecked(volume == value);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, value] {
            volume = value;
            Save();
            Apply();
            Play(SoundSelect);
        });
    }

    menu.addSeparator();
    menu.addAction(tr("Choose music file..."), this, [this, parent] {
        const QString file = QFileDialog::getOpenFileName(
            parent, tr("Home music"), QFileInfo(music_file).absolutePath(),
            tr("Audio (*.mp3 *.wav *.ogg *.flac *.m4a *.aac *.wma)"));
        if (file.isEmpty()) {
            return;
        }
        music_file = file;
        music_on = true;
        Save();
        Apply();
    });
    QAction* builtin = menu.addAction(tr("Use the built-in music"), this, [this] {
        music_file.clear();
        Save();
        Apply();
    });
    builtin->setEnabled(!music_file.isEmpty());
    menu.exec(global_pos);
}

} // namespace SwatchHub
