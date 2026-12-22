#include "audio.h"

#include <QJsonObject>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <optional>

namespace flaci::generator {

namespace {

constexpr double Pi = std::numbers::pi;
constexpr int Rate = AudioRecording::SampleRate;
constexpr int WaveSize = 2048;
constexpr int MaximumHarmonics = 256;
constexpr int FilterBlock = 64;
constexpr int MaximumDepth = 32; ///< of the connections, protects against cycles

/// Value of an AudioParam over time. Has to be evaluated at increasing times.
class Parameter {
public:
    explicit Parameter(const QJsonObject &description) : m_value(description.value(QLatin1String("initial")).toDouble())
    {
        for (const QJsonValue &value : description.value(QLatin1String("events")).toArray())
            m_events.push_back({value[QLatin1String("type")].toString(), value[QLatin1String("value")].toDouble(),
                                value[QLatin1String("time")].toDouble(), value[QLatin1String("constant")].toDouble()});
        std::stable_sort(m_events.begin(), m_events.end(),
                         [](const Event &a, const Event &b) { return a.time < b.time; });
    }

    double at(double time)
    {
        while (m_next < m_events.size() && m_events[m_next].time <= time) {
            const Event &event = m_events[m_next++];
            if (event.type == QLatin1String("target")) {
                m_value = current(event.time);
                m_target = &event;
            } else {
                m_target = nullptr;
                m_value = event.value;
            }
            m_since = event.time;
        }
        return current(time);
    }

private:
    struct Event {
        QString type;
        double value;
        double time;
        double constant;
    };
    double current(double time) const
    {
        if (m_target) {
            if (m_target->constant <= 0)
                return m_target->value;
            return m_target->value + (m_value - m_target->value) * std::exp((m_since - time) / m_target->constant);
        }
        if (m_next < m_events.size()) {
            const Event &next = m_events[m_next];
            const double length = next.time - m_since;
            const double share = length > 0 ? (time - m_since) / length : 1;
            if (next.type == QLatin1String("linear"))
                return m_value + (next.value - m_value) * share;
            if (next.type == QLatin1String("exponential") && m_value * next.value > 0)
                return m_value * std::pow(next.value / m_value, share);
        }
        return m_value;
    }

    double m_value;
    double m_since = 0;
    std::vector<Event> m_events;
    size_t m_next = 0;
    const Event *m_target = nullptr;
};

/// One period without the overtones that cannot be represented at `frequency`.
std::vector<float> waveform(const QJsonObject &source, double frequency)
{
    const QString type = source.value(QLatin1String("type")).toString();
    const QJsonObject custom = source.value(QLatin1String("wave")).toObject();
    const QJsonArray real = custom.value(QLatin1String("real")).toArray();
    const QJsonArray imag = custom.value(QLatin1String("imag")).toArray();
    const int possible = int(std::min<double>(MaximumHarmonics, Rate / 2.0 / std::max(1.0, std::abs(frequency))));
    std::vector<double> wave(WaveSize);
    const auto add = [&wave](int harmonic, double cosine, double sine) {
        if (cosine == 0 && sine == 0)
            return;
        for (int i = 0; i < WaveSize; ++i) {
            const double angle = 2 * Pi * ((qint64(i) * harmonic) % WaveSize) / WaveSize;
            wave[i] += cosine * std::cos(angle) + sine * std::sin(angle);
        }
    };
    if (!custom.isEmpty()) {
        for (int n = 1; n < real.size() && n <= std::max(1, possible); ++n)
            add(n, real[n].toDouble(), imag[n].toDouble());
    } else {
        for (int n = 1; n <= std::max(1, possible); ++n) {
            const bool odd = n % 2 == 1;
            if (type == QLatin1String("sawtooth"))
                add(n, 0, (odd ? 2 : -2) / (Pi * n));
            else if (type == QLatin1String("square"))
                add(n, 0, odd ? 4 / (Pi * n) : 0);
            else if (type == QLatin1String("triangle"))
                add(n, 0, odd ? (n % 4 == 1 ? 8 : -8) / (Pi * Pi * n * n) : 0);
            else if (n == 1)
                add(1, 0, 1);
        }
    }
    double peak = 0;
    for (const double value : wave)
        peak = std::max(peak, std::abs(value));
    std::vector<float> result(WaveSize);
    for (int i = 0; i < WaveSize; ++i)
        result[i] = float(peak > 0 ? wave[i] / peak : 0);
    return result;
}

/// Biquad filter with the coefficients of the Web Audio specification.
void filter(const QJsonObject &node, double start, std::vector<float> &samples)
{
    const QString type = node.value(QLatin1String("type")).toString();
    Parameter frequency(node.value(QLatin1String("frequency")).toObject());
    Parameter quality(node.value(QLatin1String("Q")).toObject());
    Parameter gain(node.value(QLatin1String("gain")).toObject());
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    for (size_t i = 0; i < samples.size(); ++i) {
        if (i % FilterBlock == 0) {
            const double time = start + double(i) / Rate;
            const double w = 2 * Pi * std::clamp(frequency.at(time), 1.0, Rate / 2.0 - 1) / Rate;
            const double q = quality.at(time), c = std::cos(w), s = std::sin(w);
            const double a = std::pow(10, gain.at(time) / 40);
            const bool pass = type == QLatin1String("lowpass") || type == QLatin1String("highpass");
            const double alpha = s / 2 / (pass ? std::pow(10, q / 20) : std::max(q, 1e-4));
            const double shelf = s / 2 * std::sqrt(2.0) * 2 * std::sqrt(a);
            double a0 = 1 + alpha;
            a1 = -2 * c;
            a2 = 1 - alpha;
            if (type == QLatin1String("lowpass")) {
                b0 = b2 = (1 - c) / 2;
                b1 = 1 - c;
            } else if (type == QLatin1String("highpass")) {
                b0 = b2 = (1 + c) / 2;
                b1 = -(1 + c);
            } else if (type == QLatin1String("bandpass")) {
                b0 = alpha;
                b1 = 0;
                b2 = -alpha;
            } else if (type == QLatin1String("notch")) {
                b0 = b2 = 1;
                b1 = -2 * c;
            } else if (type == QLatin1String("allpass")) {
                b0 = 1 - alpha;
                b1 = -2 * c;
                b2 = 1 + alpha;
            } else if (type == QLatin1String("peaking")) {
                b0 = 1 + alpha * a;
                b1 = -2 * c;
                b2 = 1 - alpha * a;
                a0 = 1 + alpha / a;
                a2 = 1 - alpha / a;
            } else if (type == QLatin1String("lowshelf") || type == QLatin1String("highshelf")) {
                const double k = type == QLatin1String("lowshelf") ? 1 : -1;
                b0 = a * ((a + 1) - k * (a - 1) * c + shelf);
                b1 = k * 2 * a * ((a - 1) - k * (a + 1) * c);
                b2 = a * ((a + 1) - k * (a - 1) * c - shelf);
                a0 = (a + 1) + k * (a - 1) * c + shelf;
                a1 = k * -2 * ((a - 1) + k * (a + 1) * c);
                a2 = (a + 1) + k * (a - 1) * c - shelf;
            }
            for (double *coefficient : {&b0, &b1, &b2, &a1, &a2})
                *coefficient /= a0;
        }
        const double x = samples[i];
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        samples[i] = float(y);
    }
}

void mix(std::vector<float> &output, double start, const std::vector<float> &samples, double volume)
{
    const size_t offset = size_t(std::max(0.0, std::round(start * Rate)));
    const size_t limit = size_t(AudioRecording::Limit * Rate);
    if (offset >= limit)
        return;
    const size_t count = std::min(samples.size(), limit - offset);
    if (output.size() < offset + count)
        output.resize(offset + count);
    for (size_t i = 0; i < count; ++i)
        output[offset + i] += float(samples[i] * volume);
}

template <typename T> void append(QByteArray &data, T value)
{
    value = qToLittleEndian(value);
    data.append(reinterpret_cast<const char *>(&value), sizeof value);
}

} // namespace

int AudioRecording::addSamples(const QByteArray &floats, double rate)
{
    Samples samples{std::vector<float>(size_t(floats.size()) / sizeof(float)), rate > 0 ? rate : Rate};
    std::memcpy(samples.data.data(), floats.constData(), samples.data.size() * sizeof(float));
    m_samples.append(samples);
    return int(m_samples.size()) - 1;
}

bool AudioRecording::addFile(double time, const QByteArray &wav, double volume)
{
    if (!wav.startsWith("RIFF") || wav.mid(8, 4) != "WAVE")
        return false;
    int channels = 0, bits = 0;
    double rate = 0;
    for (qsizetype position = 12; position + 8 <= wav.size();) {
        const QByteArray name = wav.mid(position, 4);
        const char *content = wav.constData() + position + 8;
        // the length may be wrong, audiosynth.js doubles it
        const qsizetype length = std::min<qsizetype>(qFromLittleEndian<quint32>(content - 4), wav.size() - position - 8);
        if (name == "fmt " && length >= 16) {
            if (qFromLittleEndian<quint16>(content) != 1)
                return false;
            channels = qFromLittleEndian<quint16>(content + 2);
            rate = qFromLittleEndian<quint32>(content + 4);
            bits = qFromLittleEndian<quint16>(content + 14);
        } else if (name == "data") {
            if (channels < 1 || rate <= 0 || (bits != 8 && bits != 16))
                return false;
            const qsizetype frame = channels * bits / 8;
            Samples samples{std::vector<float>(size_t(length / frame)), rate};
            for (size_t i = 0; i < samples.data.size(); ++i) {
                double sum = 0;
                for (int channel = 0; channel < channels; ++channel) {
                    const char *value = content + qsizetype(i) * frame + channel * bits / 8;
                    sum += bits == 16 ? qFromLittleEndian<qint16>(value) / 32768.0 : (uchar(*value) - 128) / 128.0;
                }
                samples.data[i] = float(sum / channels);
            }
            m_files.append({time, volume, samples});
            return true;
        }
        position += 8 + length + length % 2;
    }
    return false;
}

void AudioRecording::pass(int id, double start, std::vector<float> samples, std::vector<float> &output, int depth) const
{
    if (depth > MaximumDepth)
        return;
    const QJsonObject node = m_nodes.at(id).toObject();
    const QString kind = node.value(QLatin1String("kind")).toString();
    if (kind == QLatin1String("destination")) {
        mix(output, start, samples, 1);
        return;
    }
    if (kind == QLatin1String("gain")) {
        Parameter gain(node.value(QLatin1String("gain")).toObject());
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] *= float(gain.at(start + double(i) / Rate));
    } else if (kind == QLatin1String("filter")) {
        filter(node, start, samples);
    }
    const QJsonArray connections = node.value(QLatin1String("connections")).toArray();
    for (const QJsonValue &connection : connections) {
        std::vector<float> part = samples;
        // disconnected while the sound was played
        if (const QJsonValue until = connection[QLatin1String("until")]; !until.isNull())
            part.resize(size_t(std::clamp((until.toDouble() - start) * Rate, 0.0, double(samples.size()))));
        if (!part.empty())
            pass(connection[QLatin1String("to")].toInt(), start, std::move(part), output, depth + 1);
    }
}

void AudioRecording::renderSource(const QJsonObject &source, std::vector<float> &output) const
{
    const double start = source.value(QLatin1String("startTime")).toDouble();
    const QJsonValue stop = source.value(QLatin1String("stopTime"));
    double end = std::min(Limit, stop.isNull() ? Limit : stop.toDouble());
    std::vector<float> samples;
    if (source.value(QLatin1String("kind")).toString() == QLatin1String("oscillator")) {
        if (end <= start)
            return;
        Parameter frequency(source.value(QLatin1String("frequency")).toObject());
        Parameter detune(source.value(QLatin1String("detune")).toObject());
        const auto pitch = [&](double time) { return frequency.at(time) * std::exp2(detune.at(time) / 1200); };
        const std::vector<float> wave = waveform(source, pitch(start));
        samples.resize(size_t((end - start) * Rate));
        double phase = 0;
        for (size_t i = 0; i < samples.size(); ++i) {
            const double position = phase * WaveSize;
            const int index = int(position);
            const double share = position - index;
            samples[i] = float(wave[size_t(index) % WaveSize] * (1 - share) + wave[size_t(index + 1) % WaveSize] * share);
            phase += pitch(start + double(i) / Rate) / Rate;
            phase -= std::floor(phase);
        }
    } else {
        const int id = source.value(QLatin1String("samples")).toInt(-1);
        if (id < 0 || id >= m_samples.size() || m_samples[id].data.empty())
            return;
        const Samples &buffer = m_samples[id];
        Parameter speed(source.value(QLatin1String("playbackRate")).toObject());
        const double step = buffer.rate / Rate * std::max(1e-3, speed.at(start));
        const bool loop = source.value(QLatin1String("loop")).toBool();
        if (!loop)
            end = std::min(end, start + double(buffer.data.size()) / step / Rate);
        if (end <= start)
            return;
        samples.resize(size_t((end - start) * Rate));
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] = buffer.data[size_t(double(i) * step) % buffer.data.size()];
    }
    pass(source.value(QLatin1String("id")).toInt(), start, std::move(samples), output, 0);
}

QByteArray AudioRecording::render(const std::function<bool()> &cancelled) const
{
    std::vector<float> output;
    for (const File &file : m_files) {
        std::vector<float> samples(size_t(double(file.samples.data.size()) * Rate / file.samples.rate));
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] = file.samples.data[std::min(size_t(double(i) * file.samples.rate / Rate), file.samples.data.size() - 1)];
        mix(output, file.time, samples, std::clamp(file.volume, 0.0, 1.0));
    }
    for (const QJsonValue &node : m_nodes) {
        if (cancelled && cancelled())
            return {};
        if (node[QLatin1String("startTime")].isDouble())
            renderSource(node.toObject(), output);
    }
    float peak = 0;
    for (const float value : output)
        peak = std::max(peak, std::abs(value));
    if (peak < 1e-5f)
        return {};
    // takes the place of the compressor
    const float scale = peak > 1 ? 1 / peak : 1;

    const quint32 bytes = quint32(output.size() * 2);
    QByteArray wav("RIFF");
    append<quint32>(wav, 36 + bytes);
    wav += "WAVEfmt ";
    append<quint32>(wav, 16);
    append<quint16>(wav, 1); // PCM
    append<quint16>(wav, 1); // mono
    append<quint32>(wav, Rate);
    append<quint32>(wav, Rate * 2);
    append<quint16>(wav, 2);
    append<quint16>(wav, 16);
    wav += "data";
    append<quint32>(wav, bytes);
    wav.reserve(wav.size() + qsizetype(bytes));
    for (const float value : output)
        append<qint16>(wav, qint16(std::lround(value * scale * 32767)));
    return wav;
}

} // namespace flaci::generator
