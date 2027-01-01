#pragma once

#include <array>
#include <cstddef>

namespace analog::june_16th {

// The chip's soft curve on one side, c tanh(x / c) at once, twice or up to 16 times the sample
// rate, so that the harmonics of the treble do not fold back. Short half-band filters lead there
// and back. They carry only what the curve changes, so quiet sound passes with a gain of exactly 1
// up to the top.
class SoftCurve {
  public:
    static constexpr int delaySamples = 15;     // at factor 1 and 2
    static constexpr int fineDelaySamples = 21; // at factor 4 and above
    static constexpr std::size_t longestPart = 64;

    void reset() noexcept;

    // Before the others in each part: the same input for every factor. Whole groups of four; what
    // lies past count is not used.
    void take(const float *input, std::size_t count) noexcept;
    // The outputs of the factors, one or more of them per part. A factor that was left out before
    // needs fineDelaySamples + longestPart samples until its output is right again.
    void curveOnce(float *output, std::size_t count) const noexcept;
    void curveTwice(float *output, std::size_t count) noexcept;
    void curveFine(int factor, float *output, std::size_t count) noexcept;
    void finish(std::size_t count) noexcept; // after the others

  private:
    // The change that the curve makes, at the rate of its input.
    struct Curve {
        static constexpr int delay = 0;
        void process(const float *input, float *change, std::size_t count) noexcept;
    };
    // The change of Inner, which runs at twice the rate; `pad` samples later than needed.
    template <int pairs, typename Inner, int pad, std::size_t longest> class Doubled {
      public:
        static constexpr int delay = 2 * pairs - 1 + Inner::delay / 2 + pad;
        static_assert(Inner::delay % 2 == 0);
        void process(const float *input, float *change, std::size_t count) noexcept;

      private:
        static constexpr std::size_t kept = 2 * pairs - 1, keptEven = pairs - 1 + pad,
                                     keptOdd = kept + pad;
        std::array<float, kept> input_{};
        std::array<float, keptEven> even_{};
        std::array<float, keptOdd> odd_{};
        Inner inner_;
    };
    using Fine4 = Doubled<8, Doubled<4, Curve, 5, 128>, 0, 64>;
    using Fine8 = Doubled<8, Doubled<4, Doubled<3, Curve, 1, 256>, 2, 128>, 0, 64>;
    using Fine16 =
        Doubled<8, Doubled<4, Doubled<3, Doubled<2, Curve, 1, 512>, 1, 256>, 1, 128>, 0, 64>;
    static_assert(Fine4::delay == fineDelaySamples && Fine8::delay == fineDelaySamples &&
                  Fine16::delay == fineDelaySamples);

    static constexpr std::size_t kept = fineDelaySamples;
    static constexpr std::size_t keptChange = 15; // of the change, at factor 2
    std::array<float, kept + longestPart + 4> input_{};
    std::array<float, keptChange> onSample_{}, between_{}; // at the input samples and between them
    Fine4 fine4_;
    Fine8 fine8_;
    Fine16 fine16_;
};

} // namespace analog::june_16th
