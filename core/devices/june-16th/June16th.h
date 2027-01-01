#pragma once

#include "components/DeviceProcessor.h"
#include "devices/june-16th/InputNoise.h"
#include "devices/june-16th/June16thConfig.h"
#include "devices/june-16th/June16thParameters.h"
#include "devices/june-16th/Lfo.h"
#include "devices/june-16th/MixLaw.h"
#include "devices/june-16th/NoiseGate.h"
#include "devices/june-16th/SampledCopy.h"
#include "devices/june-16th/WetLine.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace analog::june_16th {

// The whole chorus panel, spec section 4: two wet lines (S1 to S4) on one LFO (P1, P2), the sum
// with the dry signal (S5) and the switching (P3). Channel 1 feeds the left line, channel 2 the
// right one.
class June16th final : public analog::DeviceProcessor {
  public:
    // Config is fixed per instance. Throws std::invalid_argument if it is out of range.
    explicit June16th(const June16thConfig &config = {});

    // numChannels 1..2. Throws std::runtime_error if a filter cannot be solved.
    void prepare(double sampleRate, int maxBlockSize, int numChannels) override;
    // Clears all state and goes straight to the latest values, without a fade.
    void reset() noexcept override;
    // numSamples 0..maxBlockSize; numChannels <= the prepared count.
    void process(float *const *io, int numChannels, int numSamples) noexcept override;
    // Values are clamped, all but mix and width also rounded to a step. Safe from any thread.
    bool setParameter(std::string_view id, double value) noexcept override;
    // Of the soft curve only: 1, 2, 4, 8 or 16, others go to the next lower one. Tone, delay and
    // latency stay. Safe from any thread.
    void setOversamplingFactor(int factor) noexcept;

    [[nodiscard]] int getLatencySamples() const noexcept override { return 0; }
    // Upper bound until the output stays below -120 dBFS after signals up to +12 dBFS, noise off.
    [[nodiscard]] int getTailSamples() const noexcept override { return tailSamples_; }
    [[nodiscard]] int getSettleSamples() const noexcept override { return tailSamples_; }
    // The dry path is direct.
    [[nodiscard]] double getFilterDelaySamples() const noexcept override { return 0.0; }
    [[nodiscard]] std::uint64_t getStageResetCount() const noexcept override {
        return stageResetCount_;
    }

  private:
    static constexpr std::size_t maxChannels = 2;
    using Frame = std::array<double, maxChannels>;

    struct Gains {
        double fade;
        double dryChange; // the dry gain less 1, with the fade
        double copy;
        double mono; // share of the mean in the input
        double side; // 1 is the natural width
    };

    struct MovingGains;

    [[nodiscard]] Mode requestedMode() const noexcept;
    void applyMixAndNoise() noexcept;
    void applyMode(Mode mode) noexcept;
    void changeActiveMode(Mode mode) noexcept;
    void advanceFade(bool isFilled) noexcept;
    [[nodiscard]] double fadeGain() const noexcept;
    [[nodiscard]] bool isFilled(std::size_t channels) const noexcept;
    void resetLines() noexcept;
    void jumpToTargetGains() noexcept;
    static void blendToMono(Frame &frame, double share) noexcept;
    static void scaleSide(Frame &frame, double gain) noexcept;
    void addNoise(Frame &frame, double fade) noexcept;
    [[nodiscard]] bool isSteady() const noexcept;
    [[nodiscard]] bool canRest(const float *const *io, std::size_t channels,
                               int samples) const noexcept;
    void rest(float *const *io, std::size_t channels, int samples) noexcept;
    [[nodiscard]] Gains nextGains() noexcept;
    void moveGains(MovingGains &moving, int count, bool isStereo) noexcept;
    // The default revision. Gives the number of samples until it stopped in Off.
    [[nodiscard]] int processSampled(float *const *io, std::size_t channels, int samples,
                                     bool isSteady) noexcept;
    [[nodiscard]] bool addSteadyNoise(StereoPart &part, int count) noexcept;
    void noteSilence(int silence, int count) noexcept;
    [[nodiscard]] Frame processFrame(Frame dry, std::size_t channels, const Gains &gains) noexcept;
    void passThrough(float *const *io, std::size_t channels, int start, int end) noexcept;

    June16thConfig config_;
    std::array<std::atomic<double>, parameterCount> targets_;
    std::atomic<int> oversamplingFactor_{2};
    Lfo lfo_;
    bool isSampled_ = true;                  // the default revision: copy_, not lines_
    std::array<WetLine, maxChannels> lines_; // v1 and v2
    SampledCopy copy_;
    // Samples of silence into copy_, up to restSamples_: there it is cleared.
    int silentSamples_ = 0, restSamples_ = 1;
    InputNoise noise_;
    NoiseGate noiseGate_;
    SmoothedGain dryGain_, copyGain_, noiseGain_, monoShare_, sideGain_;
    Mode activeMode_ = Mode::one; // the last one that was not Off
    bool isOn_ = true;
    bool isRunning_ = true; // false: Off, faded out, lines stopped and empty
    int fadeLength_ = 1;
    int fadePosition_ = 1; // fadeLength_ is the full wet part
    int offWait_ = 0, onWait_ = 0;
    std::int64_t idleSamples_ = 0; // in Off, by which lfo_ is behind
    int waitSamples_ = 0;          // left before the fade starts
    int tailSamples_ = 0;
    int maxBlockSize_ = 0;
    std::size_t numChannels_ = 0;
    std::uint64_t stageResetCount_ = 0;
};

} // namespace analog::june_16th
