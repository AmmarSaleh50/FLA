// Calculates the sound a script has played with resources/js/webaudio.js.
#pragma once
#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QList>
#include <functional>
#include <vector>

namespace flaci::generator {

class AudioRecording {
public:
    static constexpr int SampleRate = 44100;
    static constexpr double Limit = 600; ///< seconds

    /// Samples (32 bit floats) for the nodes of kind "buffer"; returns their id.
    int addSamples(const QByteArray &floats, double rate);
    /// A PCM file (WAV) started at `time`; false if the format is not supported.
    bool addFile(double time, const QByteArray &wav, double volume);
    void setGraph(const QJsonArray &nodes) { m_nodes = nodes; }

    /// WAV file (mono, 16 bit), empty if nothing can be heard. Stops early if `cancelled` returns true.
    QByteArray render(const std::function<bool()> &cancelled = {}) const;

private:
    struct Samples {
        std::vector<float> data;
        double rate;
    };
    void renderSource(const QJsonObject &source, std::vector<float> &output) const;
    void pass(int node, double start, std::vector<float> samples, std::vector<float> &output, int depth) const;

    QList<Samples> m_samples;
    struct File {
        double time;
        double volume;
        Samples samples;
    };
    QList<File> m_files;
    QJsonArray m_nodes;
};

} // namespace flaci::generator
