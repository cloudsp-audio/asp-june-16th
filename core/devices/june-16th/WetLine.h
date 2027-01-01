#pragma once

#include "devices/june-16th/CircuitValues.h"
#include "devices/june-16th/DelayLaw.h"
#include "devices/june-16th/FilterModes.h"
#include "devices/june-16th/June16thConfig.h"
#include "devices/june-16th/June16thParameters.h"
#include "devices/june-16th/Lfo.h"

#include <array>
#include <cstddef>

namespace analog::june_16th {

// Not circuit values. The input is read as a straight line between samples, which costs
// sinc^2(f / rate) of treble; a small filter before it gives that back.
inline constexpr double inputCorrectionPeakGain = 1.845658; // sum of its absolute impulse response
inline constexpr double inputCorrectionLead = 0.222084;     // samples it is early at low tones

[[nodiscard]] double chipOutputOhms(const June16thConfig &config, Side side) noexcept; // spec S4

// Spec S3: gain of the unloaded chip.
[[nodiscard]] double chipGain(const June16thConfig &config, Side side) noexcept;

// Spec S1 to S4 of one side for v1 and v2, without the 47 / 39 of the mixer. The delay line is
// clocked at its own exact times; both filters are evaluated exactly at those times.
// Departs from the hardware: two ticks per clock period and the mean of two values as the output.
// Tone and delay stay the same, but the false tones around the clock are mostly gone.
class WetLine {
  public:
    void prepare(const June16thConfig &config, Side side, const FilterModes &pre,
                 const FilterModes &post, double sampleRate) noexcept;
    void reset() noexcept;

    // mode: the last active one, not Off.
    [[nodiscard]] double processSample(double input, const Lfo &lfo, Mode mode) noexcept;

    // Nothing but remains below -240 dBFS in the filters and the delay line, no glide.
    [[nodiscard]] bool isEmpty() const noexcept;
    void clearRemains() noexcept; // of an empty line
    // processSample() of a cleared line with silent input: only its clock runs on.
    void rest(const Lfo &lfo, Mode mode) noexcept;

    // The clock period in samples at the start of this one, a running glide included.
    [[nodiscard]] double periodNow(const Lfo &lfo, Mode mode) const noexcept;
    // Lets the period glide from oldPeriod to that of newMode. Call it after lfo.setMode().
    void startGlide(double oldPeriod, const Lfo &lfo, Mode newMode) noexcept;

    [[nodiscard]] bool isFilled() const noexcept { return filledCount_ == lineLength; }

  private:
    static constexpr std::size_t ticksPerPeriod = 2;
    static constexpr std::size_t lineLength = storedValues * ticksPerPeriod;

    // Complex numbers are kept as two doubles: std::complex multiplication has a slow NaN path in
    // some compilers. Order: real modes, real parts of the pairs, their imaginary parts.
    using ModeState = std::array<double, 6>;

    // One filter's modes. Times are in samples.
    struct ModeBank {
        std::size_t realCount = 0, pairCount = 0;
        [[nodiscard]] std::size_t re(std::size_t pair) const noexcept { return realCount + pair; }
        [[nodiscard]] std::size_t im(std::size_t pair) const noexcept {
            return realCount + pairCount + pair;
        }
        ModeState pole{}, decay{}; // decay: over one sample
        ModeState gain{};          // what an excitation of 1 adds to each mode

        // gain = residue / pole^poleOrder.
        void prepare(const FilterModes &modes, int poleOrder, double sampleRate) noexcept;
        void advance(ModeState &state) const noexcept; // by one sample
        void excite(ModeState &state, double amount) const noexcept;
        // As if the excitation had come `age` ago.
        void exciteEarlier(ModeState &state, double amount, double age) const noexcept;
        [[nodiscard]] double output(const ModeState &state) const noexcept;
        [[nodiscard]] double outputLater(const ModeState &state, double time) const noexcept;
    };

    [[nodiscard]] double periodAt(double fraction, const Lfo &lfo, Mode mode) const noexcept;
    template <typename Tick> void runClock(const Lfo &lfo, Mode mode, Tick tick) noexcept;
    void tick(double fraction) noexcept;
    // What is left, at `fraction` of this sample, of the distance that a glide takes to 0.
    [[nodiscard]] double glideLeft(double fraction) const noexcept;

    ModeBank pre_, post_;
    double preSlopeGain_ = 0.0;
    double chipGain_ = 1.0;
    // The clock period in samples against the LFO of line 1.
    struct PeriodLaw {
        double middle = 0.0, half = 0.0;
    };
    std::array<PeriodLaw, 4> periodLaws_{}; // by mode

    ModeState preState_{}, postState_{};
    double previousInput_ = 0.0;
    double previousCorrected_ = 0.0;
    double slope_ = 0.0; // of the straight line in this sample
    std::array<double, lineLength> stored_{};
    std::size_t position_ = 0;
    std::size_t filledCount_ = 0;
    double previousRead_ = 0.0; // from the line, one tick ago
    double held_ = 0.0;         // chip output
    double nextTick_ = 1.0;     // samples from the start of this one
    double glideLength_ = 0.0;
    double glideAge_ = 0.0;   // samples since the mode change; glideLength_ and above: no glide
    double glideStart_ = 0.0; // samples per period
};

} // namespace analog::june_16th
