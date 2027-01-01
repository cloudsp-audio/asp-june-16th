#pragma once

#include "components/math/DoublePair.h"
#include "devices/june-16th/June16thConfig.h"
#include "devices/june-16th/June16thParameters.h"
#include "devices/june-16th/Lfo.h"
#include "devices/june-16th/SoftCurve.h"

#include <array>
#include <cstddef>
#include <vector>

namespace analog::june_16th {

// A few samples of both sides.
struct StereoPart {
    static constexpr int longest = static_cast<int>(SoftCurve::longestPart);
    std::array<float, longest> left, right;
};

// The copy of the default revision, both sides at once: bass cut, soft curve, delay line,
// treble cut. FITTED to a secondary reference, not hardware validation. The same work in
// every mode.
class SampledCopy {
  public:
    static constexpr std::size_t readValues = 8; // of the line, for one output value

    // Allocates.
    void prepare(const June16thConfig &config, double sampleRate);
    void reset() noexcept;

    // copy may be the input. Moves the LFO on. mode: the last active one.
    void process(const StereoPart &input, StereoPart &copy, int count, Lfo &lfo,
                 Mode mode) noexcept;

    // Of the soft curve: 1, 2, 4, 8 or 16. While it sounds, the next parts fade to it.
    void setOversampling(int factor) noexcept { wantedFactor_ = factor; }

    // Call it before lfo.setMode(): the delay glides from where it is to the law of the new mode.
    void startGlide(const Lfo &lfo, Mode oldMode, Mode newMode) noexcept;

    // The line has been written over the longest delay, or will be after `more` samples.
    [[nodiscard]] bool isFilled(int more = 0) const noexcept {
        return filledCount_ + static_cast<std::size_t>(more) >= longestDelay_;
    }
    void clearRemains() noexcept; // after a long silence
    // The movement runs on, sample by sample as in process(), the LFO too.
    void rest(int samples, Lfo &lfo, Mode mode) noexcept;

  private:
    static constexpr std::size_t longestSpan = 8;

    // Delay in samples against the LFO: left middle + half x value, right middle - half x value.
    struct DelayLaw {
        double middle = 0.0, half = 0.0;
        // Share of the way to the wanted delay, per sample and per longest stretch.
        double follow = 1.0, followStretch = 1.0;
        // The treble loss at a delay of x samples: loss0 + loss1 x + loss2 x^2.
        double loss0 = 0.0, loss1 = 0.0, loss2 = 0.0;
    };
    // b0 + b1 z^-1 over 1 + a1 z^-1 + a2 z^-2.
    struct Section {
        double b0 = 1.0, b1 = 0.0, a1 = 0.0, a2 = 0.0;
        [[nodiscard]] double delaySamples() const noexcept; // at 0 Hz
        [[nodiscard]] double gainAt(double hz, double sampleRate) const noexcept;
    };
    // The treble cut, with its feedback from 4 and 8 samples before: four samples at once.
    static constexpr std::size_t cutTaps = 8;
    struct TrebleCut {
        std::array<float, cutTaps> now{}; // from the newest input on
        float back4 = 0.0f, back8 = 0.0f;
    };
    // The last values of one side at each stage, oldest first.
    struct BassState {
        std::array<float, 4> input{};
        std::array<double, 4> low{};
        bool operator==(const BassState &) const = default;
    };
    struct SideState {
        BassState bass;
        std::array<float, 2 * longestSpan> read{};
        std::array<float, cutTaps> shaped{}, copy{};
    };
    // What is left of the distance that a glide takes to 0, both sides.
    struct Glide {
        std::array<double, 2> start{}, speed{}; // samples; per sample, at the start
        double follow = 1.0;                    // DelayLaw::follow at the start
    };

    // The factors of the values read at one place between two samples, oldest first.
    using ReadFactors = std::array<float, readValues>;

    // Delay, loss and factors are solved every longestStretch samples and move on straight lines
    // between. During a glide it is every sample. The grid belongs to the samples, not to the
    // blocks.
    static constexpr int longestStretch = 16;
    struct SideStretch {
        int whole = -1; // whole samples of the delay; -1: `end` is not known
        ReadFactors start{}, step{}, end{};
        float loss = 0.0f, lossStep = 0.0f;
    };

    static void solveSide(SideStretch &side, double start, double end,
                          float samplesInverse) noexcept;
    void solveStretch() noexcept;
    void moveStretch(LfoRun &movement, Mode mode) noexcept;
    [[nodiscard]] static Section pairSection(double hz, double q, double sampleRate) noexcept;
    void solvePair(double sampleRate) noexcept;
    void solveCut() noexcept;
    void cutBass(BassState &state, const float *input, float *high,
                 std::size_t count) const noexcept;
    void store(const StereoPart &input, std::size_t count) noexcept;
    void curve(std::size_t side, const float *high, std::size_t count) noexcept;
    void moveFactor(std::size_t count) noexcept;
    // Reads the line and adds the treble loss: shaped goes on behind its cutTaps last values.
    struct Shaped {
        std::array<float, cutTaps + StereoPart::longest + longestStretch> left, right;
    };
    void read(Shaped &shaped, std::size_t count, Lfo &lfo, Mode mode) noexcept;
    void cutTreble(const Shaped &shaped, StereoPart &copy, std::size_t count) noexcept;
    [[nodiscard]] std::array<double, 2> glideLeft() const noexcept;
    [[nodiscard]] std::array<double, 2> glideSpeed() const noexcept;

    std::array<DelayLaw, 4> delayLaws_{}; // by mode
    std::array<SideStretch, 2> stretches_;
    math::DoublePair delayStart_{}, delayEnd_{}, lossStart_{}, lossEnd_{};
    int stretchLength_ = longestStretch, stretchAge_ = longestStretch;
    Section pair_;
    TrebleCut cut_;
    std::size_t lossSpan_ = 1; // samples between the values that make the treble loss
    double bassKeep4_ = 1.0;
    std::array<float, 4> bassSteps_{}; // for the inputs 4, 3, 2 and 1 samples before
    double gain_ = 1.0;
    // Newest value last. Straight, not a ring: when it is full, the newest longestDelay_ move to
    // the front.
    std::array<std::vector<float>, 2> lines_;
    std::size_t position_ = 0; // of the next value
    std::array<SoftCurve, 2> curves_;
    // The same input on both sides for so long that both lines and curves hold the same: the first
    // ones serve both sides, and the second ones stand still.
    bool isShared_ = true;
    bool isBassShared_ = true;                    // the same for the state of the bass cut
    std::size_t equalCount_ = 0, equalAfter_ = 1; // samples in a row, up to equalAfter_

    // The curve runs at factor 2, at otherFactor_ or, while factorPlace_ moves from 0 (only 2) to
    // factorFade_ (only the other one), at both. So a change between two others leads through 2.
    int wantedFactor_ = 2, otherFactor_ = 1;
    int factorPlace_ = 0, factorFade_ = 1;
    int factorWait_ = 0; // samples until the one that comes in has filled its filters
    bool canBeFine_ = false;
    struct FactorPart {
        bool isTwice = true, isOther = false;
        std::array<float, StereoPart::longest> share; // of the other one, while both run
    };
    FactorPart factorPart_;
    std::size_t filledCount_ = 0, longestDelay_ = 0;
    std::array<SideState, 2> states_{};
    double shortestDelay_ = 0.0;
    bool hasDelay_ = false; // delayEnd_ follows the LFO
    Glide glide_;
    double follow_ = 1.0;                         // DelayLaw::follow, gliding too
    double glideLength_ = 1.0, settledAge_ = 1.0; // samples; no glide from settledAge_ on
    double glideAge_ = 1.0;
};

} // namespace analog::june_16th
