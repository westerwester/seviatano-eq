/*
  ==============================================================================
    SEVIATANO EQ - FilterDesign.cpp
  ==============================================================================
*/
#include "FilterDesign.h"

namespace sev
{
namespace
{
    using cd = std::complex<double>;

    inline double sq (double x) noexcept { return x * x; }

    enum class Kind { Bell, LowShelf, HighShelf, Tilt, LP2, HP2, BP2, Notch2, AP2, LP1, HP1 };

    /** Analog section normalised to the band frequency (s -> s / w0). */
    struct ASec
    {
        Kind   kind = Kind::Bell;
        double q    = 0.7071;
        double A    = 1.0;   // 10^(gainDb/40)
    };

    /** H(s) = (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0) */
    struct ACoeffs { double n2, n1, n0, d2, d1, d0; };

    ACoeffs analogCoeffs (const ASec& s) noexcept
    {
        const double q = s.q, A = s.A, sA = std::sqrt (A);

        switch (s.kind)
        {
            case Kind::Bell:      return { 1.0, A / q, 1.0,   1.0, 1.0 / (A * q), 1.0 };
            case Kind::LowShelf:  return { A, A * sA / q, A * A, A, sA / q, 1.0 };
            case Kind::HighShelf: return { A * A, A * sA / q, A, 1.0, sA / q, A };
            case Kind::Tilt:      return { A, sA / q, 1.0,     1.0, sA / q, A };   // high shelf / A
            case Kind::LP2:       return { 0.0, 0.0, 1.0,      1.0, 1.0 / q, 1.0 };
            case Kind::HP2:       return { 1.0, 0.0, 0.0,      1.0, 1.0 / q, 1.0 };
            case Kind::BP2:       return { 0.0, 1.0 / q, 0.0,  1.0, 1.0 / q, 1.0 };
            case Kind::Notch2:    return { 1.0, 0.0, 1.0,      1.0, 1.0 / q, 1.0 };
            case Kind::AP2:       return { 1.0, -1.0 / q, 1.0, 1.0, 1.0 / q, 1.0 };
            case Kind::LP1:       return { 0.0, 0.0, 1.0,      0.0, 1.0, 1.0 };
            case Kind::HP1:       return { 0.0, 1.0, 0.0,      0.0, 1.0, 1.0 };
        }
        return { 0.0, 0.0, 1.0, 0.0, 0.0, 1.0 };
    }

    cd evalAnalog (const ACoeffs& c, double omega) noexcept
    {
        const cd s (0.0, omega);
        return (c.n2 * s * s + c.n1 * s + c.n0) / (c.d2 * s * s + c.d1 * s + c.d0);
    }

    bool isFirstOrder (Kind k) noexcept { return k == Kind::LP1 || k == Kind::HP1; }

    bool supportsMatched (Kind) noexcept { return true; }

    //==========================================================================
    // Bilinear transform with pre-warping at w0
    Biquad bilinear2 (const ACoeffs& c, double w0) noexcept
    {
        const double K = std::tan (0.5 * w0), K2 = K * K;
        const double a0 = c.d2 + c.d1 * K + c.d0 * K2;
        Biquad b;
        b.b0 = (c.n2 + c.n1 * K + c.n0 * K2) / a0;
        b.b1 = 2.0 * (c.n0 * K2 - c.n2) / a0;
        b.b2 = (c.n2 - c.n1 * K + c.n0 * K2) / a0;
        b.a1 = 2.0 * (c.d0 * K2 - c.d2) / a0;
        b.a2 = (c.d2 - c.d1 * K + c.d0 * K2) / a0;
        return b;
    }

    Biquad bilinear1 (const ACoeffs& c, double w0) noexcept
    {
        const double K  = std::tan (0.5 * w0);
        const double a0 = c.d1 + c.d0 * K;
        Biquad b;
        b.b0 = (c.n1 + c.n0 * K) / a0;
        b.b1 = (c.n0 * K - c.n1) / a0;
        b.a1 = (c.d0 * K - c.d1) / a0;
        b.b2 = b.a2 = 0.0;
        return b;
    }

    //==========================================================================
    // Magnitude-matched designs
    struct Phi { double p0, p1, p2; };

    Phi phiAt (double w) noexcept
    {
        const double s  = std::sin (0.5 * w);
        const double p1 = s * s;
        const double p0 = 1.0 - p1;
        return { p0, p1, 4.0 * p0 * p1 };
    }

    /** Impulse-invariant poles for natural frequency wn (rad/sample) and damping zeta. */
    void matchedPoles (double wn, double zeta, double& a1, double& a2) noexcept
    {
        if (zeta < 1.0)
        {
            const double r  = std::exp (-zeta * wn);
            const double wd = wn * std::sqrt (1.0 - zeta * zeta);
            a1 = -2.0 * r * std::cos (wd);
            a2 = r * r;
        }
        else
        {
            const double root = std::sqrt (zeta * zeta - 1.0);
            const double p1 = std::exp ((-zeta + root) * wn);
            const double p2 = std::exp ((-zeta - root) * wn);
            a1 = -(p1 + p2);
            a2 = p1 * p2;
        }
    }

    struct PoleTerms
    {
        double A0, A1, A2;
        double at (const Phi& f) const noexcept { return A0 * f.p0 + A1 * f.p1 + A2 * f.p2; }
    };

    PoleTerms poleTerms (const Biquad& b) noexcept
    {
        return { sq (1.0 + b.a1 + b.a2), sq (1.0 - b.a1 + b.a2), -4.0 * b.a2 };
    }

    void setPolesFromAnalog (const ACoeffs& c, double w0, Biquad& b) noexcept
    {
        const double wn   = w0 * std::sqrt (c.d0 / c.d2);
        const double zeta = c.d1 / (2.0 * std::sqrt (c.d0 * c.d2));
        matchedPoles (wn, zeta, b.a1, b.a2);
    }

    /** Solve numerator from |H|^2 at DC, Nyquist and w0 (B-terms), then factor. */
    void factorNumerator (double B0, double B1, double B2, Biquad& b) noexcept
    {
        const double s = std::sqrt (std::max (0.0, B0));
        const double d = std::sqrt (std::max (0.0, B1));
        const double W = 0.5 * (s + d);
        const double disc = std::max (0.0, W * W + B2);
        b.b0 = 0.5 * (W + std::sqrt (disc));
        b.b2 = W - b.b0;
        b.b1 = 0.5 * (s - d);
    }

    Biquad matchedThreePoint (const ACoeffs& c, double w0) noexcept
    {
        Biquad b;
        setPolesFromAnalog (c, w0, b);
        const auto P  = poleTerms (b);
        const Phi  fm = phiAt (w0);

        const double T0  = std::norm (evalAnalog (c, 0.0));
        const double Tpi = std::norm (evalAnalog (c, kPi / w0));
        const double Tm  = std::norm (evalAnalog (c, 1.0));

        const double B0 = T0 * P.A0;
        const double B1 = Tpi * P.A1;
        const double B2 = (Tm * P.at (fm) - B0 * fm.p0 - B1 * fm.p1) / fm.p2;
        factorNumerator (B0, B1, B2, b);
        return b;
    }

    Biquad matchedLP2 (double w0, double q) noexcept
    {
        Biquad b;
        matchedPoles (w0, 0.5 / q, b.a1, b.a2);
        const auto P  = poleTerms (b);
        const Phi  f  = phiAt (w0);
        const double B0 = P.A0;                                       // |H(0)| = 1
        const double B1 = std::max (0.0, (q * q * P.at (f) - B0 * f.p0) / f.p1); // |H(w0)| = Q
        const double r0 = std::sqrt (B0), r1 = std::sqrt (B1);
        b.b0 = 0.5 * (r0 + r1);
        b.b1 = r0 - b.b0;
        b.b2 = 0.0;
        return b;
    }

    Biquad matchedHP2 (double w0, double q) noexcept
    {
        Biquad b;
        matchedPoles (w0, 0.5 / q, b.a1, b.a2);
        const auto P = poleTerms (b);
        const Phi  f = phiAt (w0);
        b.b0 = q * std::sqrt (std::max (0.0, P.at (f))) / (4.0 * f.p1); // |H(w0)| = Q
        b.b1 = -2.0 * b.b0;
        b.b2 = b.b0;
        return b;
    }

    Biquad matchedNotch (double w0, double q) noexcept
    {
        Biquad b;
        matchedPoles (w0, 0.5 / q, b.a1, b.a2);
        const double c = std::cos (w0);
        const double k = (1.0 + b.a1 + b.a2) / (2.0 - 2.0 * c);       // unity DC gain
        b.b0 = k;
        b.b1 = -2.0 * c * k;
        b.b2 = k;
        return b;
    }

    Biquad matchedAP (double w0, double q) noexcept
    {
        Biquad b;
        matchedPoles (w0, 0.5 / q, b.a1, b.a2);
        b.b0 = b.a2;
        b.b1 = b.a1;
        b.b2 = 1.0;
        return b;
    }

    Biquad matchedFirstOrder (bool highPass, double w0) noexcept
    {
        Biquad b;
        const double p = std::exp (-w0);
        const double omegaNyq = kPi / w0;
        b.a1 = -p;
        b.a2 = 0.0;
        b.b2 = 0.0;
        if (highPass)
        {
            const double Tn = omegaNyq / std::sqrt (1.0 + omegaNyq * omegaNyq);
            b.b0 = 0.5 * Tn * (1.0 + p);
            b.b1 = -b.b0;
        }
        else
        {
            const double Tn = 1.0 / std::sqrt (1.0 + omegaNyq * omegaNyq);
            b.b0 = 0.5 * ((1.0 - p) + (1.0 + p) * Tn);
            b.b1 = 0.5 * ((1.0 - p) - (1.0 + p) * Tn);
        }
        return b;
    }

    Biquad invert (const Biquad& b) noexcept
    {
        Biquad r;
        r.b0 = 1.0 / b.b0;
        r.b1 = b.a1 / b.b0;
        r.b2 = b.a2 / b.b0;
        r.a1 = b.b1 / b.b0;
        r.a2 = b.b2 / b.b0;
        return r;
    }

    /** Bell / shelf / tilt. Cuts are realised as the exact inverse of the mirrored
        boost (bell(1/A) = 1/bell(A), shelf likewise), which keeps the poles where
        impulse invariance is accurate and gives perfectly symmetric boost/cut. */
    Biquad matchedGain (const ASec& s, double w0) noexcept
    {
        const bool isHigh = (s.kind == Kind::HighShelf || s.kind == Kind::Tilt);
        // Bell & low shelf: poles are safe for boosts. High shelf: poles are safe for cuts.
        const bool directIsSafe = isHigh ? (s.A <= 1.0) : (s.A >= 1.0);
        const Kind protoKind = (s.kind == Kind::Tilt) ? Kind::HighShelf : s.kind;

        ASec proto { protoKind, s.q, directIsSafe ? s.A : 1.0 / s.A };
        Biquad b = matchedThreePoint (analogCoeffs (proto), w0);

        if (! directIsSafe)
        {
            if (std::abs (b.b0) < 1.0e-12)
                return bilinear2 (analogCoeffs (s), w0);
            b = invert (b);
        }

        if (s.kind == Kind::Tilt)
            b.scale (1.0 / s.A);

        if (! b.isFinite() || ! b.isStable())
            return bilinear2 (analogCoeffs (s), w0);
        return b;
    }

    Biquad digitise (const ASec& s, double w0, FilterDesign::Method m) noexcept
    {
        const auto c = analogCoeffs (s);
        bool matched = supportsMatched (s.kind);
        if (m == FilterDesign::Method::Bilinear)  matched = false;
        else if (m == FilterDesign::Method::Auto) matched = matched && w0 >= FilterDesign::kMatchedMinW;

        if (! matched)
            return isFirstOrder (s.kind) ? bilinear1 (c, w0) : bilinear2 (c, w0);

        switch (s.kind)
        {
            case Kind::LP2:    return matchedLP2 (w0, s.q);
            case Kind::HP2:    return matchedHP2 (w0, s.q);
            case Kind::Notch2: return matchedNotch (w0, s.q);
            case Kind::AP2:    return matchedAP (w0, s.q);
            case Kind::LP1:    return matchedFirstOrder (false, w0);
            case Kind::HP1:    return matchedFirstOrder (true, w0);
            case Kind::BP2:    return matchedThreePoint (c, w0);
            case Kind::Bell:
            case Kind::LowShelf:
            case Kind::HighShelf:
            case Kind::Tilt:   return matchedGain (s, w0);
            default:           return bilinear2 (c, w0);
        }
    }

    //==========================================================================
    constexpr double kButterworthQ = 0.70710678118654752;

    /** Builds the analog section list for a band. Returns the number of sections. */
    int buildSections (const BandParams& p, ASec* out) noexcept
    {
        const double q = std::clamp (p.q, kMinQ, kMaxQ);
        const double A = std::pow (10.0, std::clamp (p.gainDb, kMinGainDb, kMaxGainDb) / 40.0);
        int n = 0;

        // Cut family. Butterworth = maximally flat (-3 dB at the cutoff).
        // Linkwitz-Riley = squared Butterworth (-6 dB at the cutoff, softer knee,
        // sums flat with the complementary filter). In both, Q = 0.707 is the
        // neutral setting and other values add resonance to the dominant section.
        auto addCutFamily = [&] (bool highPass, bool butterworth)
        {
            const int order = slopeToOrder (p.slope);
            const Kind k2 = highPass ? Kind::HP2 : Kind::LP2;
            const Kind k1 = highPass ? Kind::HP1 : Kind::LP1;

            double qs[kMaxSections + 2];
            int pairs = 0;
            bool firstOrder = false;

            if (butterworth)
            {
                firstOrder = (order % 2 == 1);
                pairs = FilterDesign::butterworthQs (order, qs);
            }
            else if (order == 1)
            {
                firstOrder = true;
            }
            else if (order == 3)
            {
                firstOrder = true;          // triple real pole: 1st order + critically damped pair
                qs[pairs++] = 0.5;
            }
            else
            {
                const int half = order / 2;  // LR(order) = BW(half)^2
                double bw[kMaxSections];
                const int bwPairs = FilterDesign::butterworthQs (half, bw);
                for (int i = 0; i < bwPairs; ++i) { qs[pairs++] = bw[i]; qs[pairs++] = bw[i]; }
                if (half % 2 == 1)
                    qs[pairs++] = 0.5;      // the two first-order poles form one Q = 0.5 pair
            }

            if (pairs > 0)
            {
                int maxIdx = 0;
                for (int i = 1; i < pairs; ++i)
                    if (qs[i] > qs[maxIdx]) maxIdx = i;
                qs[maxIdx] *= q / kButterworthQ;
            }

            if (firstOrder)
                out[n++] = { k1, kButterworthQ, 1.0 };

            for (int i = 0; i < pairs && n < kMaxSections; ++i)
                out[n++] = { k2, std::clamp (qs[i], kMinQ, kMaxQ * 2.0), 1.0 };
        };

        switch (p.type)
        {
            case FilterType::Bell:      out[n++] = { Kind::Bell, FilterDesign::effectiveQ (p), A }; break;
            case FilterType::LowShelf:  out[n++] = { Kind::LowShelf,  std::clamp (q, 0.1, 6.0), A }; break;
            case FilterType::HighShelf: out[n++] = { Kind::HighShelf, std::clamp (q, 0.1, 6.0), A }; break;
            case FilterType::TiltShelf: out[n++] = { Kind::Tilt,      std::clamp (q, 0.1, 6.0), A }; break;
            case FilterType::Notch:     out[n++] = { Kind::Notch2, q, 1.0 }; break;
            case FilterType::BandPass:  out[n++] = { Kind::BP2,    q, 1.0 }; break;
            case FilterType::AllPass:   out[n++] = { Kind::AP2,    q, 1.0 }; break;
            case FilterType::LowCut:    addCutFamily (true,  true);  break;
            case FilterType::HighCut:   addCutFamily (false, true);  break;
            case FilterType::HighPass:  addCutFamily (true,  false); break;
            case FilterType::LowPass:   addCutFamily (false, false); break;
        }
        return n;
    }
} // namespace

//==============================================================================
int FilterDesign::butterworthQs (int order, double* qsOut) noexcept
{
    int n = 0;
    if (order % 2 == 0)
    {
        for (int k = 0; k < order / 2; ++k)
            qsOut[n++] = 1.0 / (2.0 * std::cos ((2.0 * k + 1.0) * kPi / (2.0 * order)));
    }
    else
    {
        for (int k = 1; k <= (order - 1) / 2; ++k)
            qsOut[n++] = 1.0 / (2.0 * std::cos (k * kPi / order));
    }
    return n;
}

double FilterDesign::effectiveQ (const BandParams& p) noexcept
{
    const double q = std::clamp (p.q, kMinQ, kMaxQ);
    if (p.type == FilterType::Bell && p.shape == BellShape::Proportional)
    {
        // Analog-console style: the bell gets narrower as the gain increases
        // (Q is 0.71x at 0 dB, 1x at 6 dB, 2x at 18 dB, 2.8x at 24 dB).
        const double g = std::abs (std::clamp (p.gainDb, kMinGainDb, kMaxGainDb));
        return std::clamp (q * std::pow (10.0, (g - 6.0) / 40.0), kMinQ, kMaxQ);
    }
    return q;
}

void FilterDesign::design (const BandParams& p, double fs, Cascade& out, Method m) noexcept
{
    out.clear();
    ASec secs[kMaxSections + 1];
    const int n = buildSections (p, secs);
    const double f  = clampDesignFrequency (p.freq, fs);
    const double w0 = kTwoPi * f / fs;

    for (int i = 0; i < n && i < kMaxSections; ++i)
        out.add (digitise (secs[i], w0, m));

    // Never hand an unstable/NaN filter to the audio thread.
    if (! out.isFinite() || ! out.isStable())
        out.clear();
}

Biquad FilterDesign::designAudition (const BandParams& p, double fs) noexcept
{
    const double f  = clampDesignFrequency (p.freq, fs);
    const double w0 = kTwoPi * f / fs;
    ASec s;

    switch (p.type)
    {
        case FilterType::LowShelf:
        case FilterType::LowCut:
        case FilterType::HighPass:
            s = { Kind::LP2, kButterworthQ, 1.0 };   // the region a low-cut / low-shelf acts on
            break;
        case FilterType::HighShelf:
        case FilterType::HighCut:
        case FilterType::LowPass:
            s = { Kind::HP2, kButterworthQ, 1.0 };
            break;
        case FilterType::TiltShelf:
            s = { Kind::BP2, 0.5, 1.0 };
            break;
        case FilterType::Bell:
        case FilterType::Notch:
        case FilterType::BandPass:
        case FilterType::AllPass:
        default:
            s = { Kind::BP2, std::clamp (effectiveQ (p), 0.3, kMaxQ), 1.0 };
            break;
    }

    // Bilinear on purpose: its band-pass has exactly zero phase at the centre,
    // so "Mute" (x - bandpass(x)) cancels the band centre completely.
    auto b = digitise (s, w0, Method::Bilinear);
    if (! b.isFinite() || ! b.isStable())
        b = Biquad::identity();
    return b;
}

std::complex<double> FilterDesign::analogResponse (const BandParams& p, double freqHz) noexcept
{
    ASec secs[kMaxSections + 1];
    const int n = buildSections (p, secs);
    const double omega = freqHz / std::max (1.0e-9, p.freq);
    cd h (1.0, 0.0);
    for (int i = 0; i < n; ++i)
        h *= evalAnalog (analogCoeffs (secs[i]), omega);
    return h;
}

//==============================================================================
void BandResponse::build (const BandSettings& s, double fs, double dynOffsetDb) noexcept
{
    cascade.clear();
    audition = Biquad::identity();

    if (! s.enabled)
    {
        mode = Mode::Identity;
        return;
    }

    if (s.mute)
    {
        mode = Mode::Mute;
        audition = FilterDesign::designAudition (s.p, fs);
        return;
    }

    if (s.bypass)
    {
        mode = Mode::Identity;
        return;
    }

    mode = Mode::Filter;
    BandParams p = s.p;
    p.gainDb = std::clamp (p.gainDb + dynOffsetDb, kMinGainDb, kMaxGainDb);
    FilterDesign::design (p, fs, cascade);
}

} // namespace sev
