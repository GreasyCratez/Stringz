// stringz_bank.h - Polyphonic ERB-PS2 algebraic harmonic bank for Stringz.
//
// SPDX-License-Identifier: MIT
//
// Builds on the constant-ERB finite-window complex filter-bank phase-scaling approach (E. Thuillier, Aalto 2016)
// using pure algebraic powers on unit band phasors (no frequency estimation, no oscillator banks):
//   vDry  (1x), vUp1 (2x), vNazard (3x), vUp2 (4x), vDn1 (0.5x half-angle)
// Supports per-band bow Attack swell, low-register-only sub-octave weighting (for Symphonic cello/contrabass
// extension below ~200 Hz), and stereo partial spread. Allocation-free after build().
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>

namespace stg {

constexpr float kPi = 3.14159265358979f;
constexpr double kPiD = 3.14159265358979323846;

typedef float v4 __attribute__((vector_size(16), aligned(16)));
typedef int32_t v4i __attribute__((vector_size(16), aligned(16)));
inline v4 splat(float x) { return (v4){ x, x, x, x }; }
inline v4 vmin(v4 a, v4 b) { return a < b ? a : b; }
inline v4 vmax(v4 a, v4 b) { return a > b ? a : b; }
inline float hsum(v4 a) { return a[0] + a[1] + a[2] + a[3]; }

inline v4 rsqrt(v4 x)
{
    const v4i i = 0x5f375a86 - ((v4i)x >> 1);
    v4 y = (v4)i;
    y = y * (1.5f - 0.5f * x * y * y);
    return y * (1.5f - 0.5f * x * y * y);
}
inline v4 rsqrt14(v4 x)
{
    const v4 y = 1.3790f + x * (-0.4460f + x * 0.0573f);
    return y * (1.5f - 0.5f * x * y * y);
}

constexpr int kMaxGroups = 24, kMaxBands = kMaxGroups * 4;
constexpr int kDecTaps = 24, kIntTaps = 16;
enum VoiceIdx { vFund, vUp1, vUp2, vNazard, vDn1, kNumBandVoices };
constexpr double kTau = 0.0096, kWindow = 0.050, kRing = 0.060, kStep = 25.0;
constexpr int kHist = 8192, kKeep = 2600;
constexpr double kMul[kNumBandVoices] = { 1.0, 2.0, 4.0, 3.0, 0.5 };

struct Coefs { v4 ar[kMaxGroups], ai[kMaxGroups], k0[kMaxGroups], k1r[kMaxGroups], k1i[kMaxGroups], k2r[kMaxGroups], k2i[kMaxGroups]; };

struct Tables {
    typedef std::complex<double> Z;
    double fs = 0.0;
    int nLow = 0, nHigh = 0, groups = 0, lowGroups = 0;
    double fc[kMaxBands], sc[kMaxBands], acc[2][kMaxBands], rr[kMaxBands], gain[kMaxBands];
    int half[kMaxBands];
    Coefs co;
    v4 pan[kMaxGroups];
    v4 lowSubMask[kMaxGroups];  // 1.0 below 196 Hz (G3), smooth rolloff to 0 by 260 Hz (Symphonic sub-octave)
    v4 wr[kNumBandVoices][kMaxGroups], wi[kNumBandVoices][kMaxGroups];
    float dec[kDecTaps], itp[4][kIntTaps];
    std::complex<float> seam1;
    double lowDelay = 0.0;

    static double erb(double f) { return 24.7 * (0.00437 * f + 1.0); }
    static double scale(double f) { return std::min(1.0, 58.8 / erb(f)); }

    Z raw(int b, double f) const
    {
        const double rate = b < nLow ? fs / 4.0 : fs, w = 2.0 * kPiD * (fc[b] - f) / rate;
        const Z z = std::polar(rr[b], w), zL = std::polar(std::pow(rr[b], half[b]), w * half[b]);
        const Z q = (1.0 - zL) / (1.0 - z);
        return q * q;
    }
    Z response(int b, double f) const { return raw(b, f) * gain[b] * std::polar(1.0, b < nLow ? -2.0 * kPiD * f * lowDelay : 0.0); }

    static void windowedSinc(float* h, int n, double cut, double gainVal)
    {
        double sum = 0.0, t[65];
        auto bessel = [](double x) { double s = 1.0, k = 1.0; for (int i = 1; i < 24; ++i) { k *= (x / (2.0 * i)) * (x / (2.0 * i)); s += k; } return s; };
        for (int i = 0; i < n; ++i)
        {
            const double c = i - 0.5 * (n - 1), w = 2.0 * c / (n + 1);
            t[i] = (std::fabs(c) < 1e-9 ? 2.0 * cut : std::sin(2.0 * kPiD * cut * c) / (kPiD * c)) * bessel(6.5 * std::sqrt(1.0 - w * w));
            sum += t[i];
        }
        for (int i = 0; i < n; ++i) h[i] = (float)(t[i] * gainVal / sum);
    }

    void build(double sampleRate)
    {
        fs = sampleRate;
        const double seam = 1050.0, top = std::min(8400.0, 0.21 * fs);
        nLow = nHigh = 0;
        double f = 40.0;
        while (nLow < kMaxBands - 40 && (f < seam || (nLow & 3))) { fc[nLow++] = f; f += kStep / scale(f); }
        int n = nLow;
        while (n < kMaxBands && (f < top || (n & 3))) { fc[n++] = f; f += kStep / scale(f); }
        nHigh = n - nLow; groups = n / 4; lowGroups = nLow / 4;
        for (int b = 0; b < n; ++b)
        {
            const double rate = b < nLow ? fs / 4.0 : fs;
            sc[b] = scale(fc[b]);
            rr[b] = std::exp(-1.0 / (kRing * sc[b] * rate));
            half[b] = std::max(4, (int)(0.5 * kWindow * sc[b] * rate + 0.5));
            gain[b] = 1.0; gain[b] = 1.0 / std::abs(raw(b, fc[b]));
        }
        windowedSinc(dec, kDecTaps, 0.085, 1.0);
        float proto[4 * kIntTaps];
        windowedSinc(proto, 4 * kIntTaps, 0.125, 4.0);
        for (int p = 0; p < 4; ++p) for (int k = 0; k < kIntTaps; ++k) itp[p][k] = proto[p + 4 * k];
        lowDelay = (0.5 * (kDecTaps - 1) + 0.5 * (4 * kIntTaps - 1)) / fs;

        for (int kind = 0; kind < 2; ++kind)
        {
            auto phaseOf = [&](int b, double x)
            {
                const double low = b < nLow ? lowDelay : 0.0, tau = kTau * sc[b] + (kind == 0 ? 0.0 : lowDelay);
                return -2.0 * kPiD * ((x - fc[b]) * (tau - low) + x * low);
            };
            acc[kind][0] = 0.0;
            for (int b = 1; b < n; ++b)
            {
                const double x = 0.5 * (fc[b] + fc[b - 1]);
                acc[kind][b] = acc[kind][b - 1] - (phaseOf(b, x) - phaseOf(b - 1, x));
            }
        }
        const int nn = n;
        const double dInt = 0.5 * (4 * kIntTaps - 1) / fs, fx = 0.5 * (fc[nLow] + fc[nLow - 1]);
        seam1 = std::complex<float>(std::polar(1.0, -2.0 * kPiD * fx * dInt * 0.5));

        static const double kTop[kNumBandVoices] = { 1.0, 0.24, 0.12, 0.16, 1.0 };
        double cal[kNumBandVoices][kMaxBands];
        for (auto& c : cal) for (double& e : c) e = 1.0;
        for (int pass = 0; pass < 2; ++pass)
        {
            double got[kNumBandVoices][kMaxBands];
            for (int b = 0; b < nn; ++b)
            {
                Z sum[kNumBandVoices] = {};
                for (int k = std::max(0, b - 14); k <= std::min(nn - 1, b + 14); ++k)
                {
                    const Z h = response(k, fc[b]);
                    const double m = std::abs(h);
                    const double t[2] = { std::arg(h * std::polar(1.0, acc[0][k] - acc[0][b])), std::arg(h * std::polar(1.0, acc[1][k] - acc[1][b])) };
                    for (int v = 0; v < kNumBandVoices; ++v) sum[v] += cal[v][k] * m * std::polar(1.0, kMul[v] * t[v != vUp1]);
                }
                for (int v = 0; v < kNumBandVoices; ++v) got[v][b] = std::abs(sum[v]);
            }
            for (int v = 0; v < kNumBandVoices; ++v) for (int b = 0; b < nn; ++b) cal[v][b] /= std::max(0.02, got[v][b]);
        }
        for (int b = 0; b < nn; ++b)
        {
            const int G = b >> 2, L = b & 3;
            fill(co, b, rr[b], gain[b], 1.0);
            pan[G][L] = (float)std::sin(2.6 * 21.4 * std::log10(1.0 + 0.00437 * fc[b]));
            // Smooth sub-register weight: 1.0 up to 190 Hz, cosine ramp to 0 by 280 Hz
            const double lf = fc[b];
            lowSubMask[G][L] = lf <= 190.0 ? 1.0f : (lf >= 280.0 ? 0.0f : (float)(0.5 * (1.0 + std::cos(kPiD * (lf - 190.0) / 90.0))));
            for (int v = 0; v < kNumBandVoices; ++v)
            {
                double lim = kTop[v] * fs;
                double k = 2.0 * cal[v][b] * (kMul[v] <= 1.0 ? 1.0 : std::min(1.0, std::max(0.0, (lim - fc[b]) / (0.12 * lim))));
                if (v == vUp1) k /= std::sqrt(1.0 + std::pow(fc[b] / 2800.0, 2.0));
                if (v == vUp2 || v == vNazard) k /= std::sqrt(1.0 + std::pow(fc[b] / 1400.0, 2.0));
                wr[v][G][L] = (float)(k * std::cos(kMul[v] * acc[v != vUp1][b]));
                wi[v][G][L] = (float)(k * std::sin(kMul[v] * acc[v != vUp1][b]));
            }
        }
    }

    void fill(Coefs& c, int b, double r, double g, double taps) const
    {
        const double w = 2.0 * kPiD * fc[b] / (b < nLow ? fs / 4.0 : fs), rh = std::pow(r, half[b]) * g * taps;
        const int G = b >> 2, L = b & 3;
        c.ar[G][L] = (float)(r * std::cos(w)); c.ai[G][L] = (float)(r * std::sin(w));
        c.k0[G][L] = (float)g;
        c.k1r[G][L] = (float)(-2.0 * rh * std::cos(w * half[b])); c.k1i[G][L] = (float)(-2.0 * rh * std::sin(w * half[b]));
        const double r2 = std::pow(r, 2 * half[b]) * g * taps;
        c.k2r[G][L] = (float)(r2 * std::cos(2.0 * w * half[b])); c.k2i[G][L] = (float)(r2 * std::sin(2.0 * w * half[b]));
    }
};

struct BankCtl {
    float fund = 0.8f, up1 = 0.3f, up2 = 0.0f, naz = 0.15f, dn1 = 0.0f;
    bool lowSubOnly = false;
    float attack = 0.05f;
    float releaseHold = 0.03f;
    float starve = 0.0f;   // BENT starve threshold
};

struct BankOut { float main = 0.0f, side = 0.0f, sub = 0.0f; };

class StringBank {
public:
    void clear()
    {
        for (int G = 0; G < kMaxGroups; ++G)
        {
            z1r[G] = z1i[G] = z2r[G] = z2i[G] = ms[G] = me[G] = mm[G] = hi[G] = splat(0.0f);
            hr[G] = splat(1.0f);
            w3r[G] = w3i[G] = splat(0.0f);
        }
        for (int b = 0; b < kMaxBands; ++b) { sg[b] = 1.0f; c1[b] = 0.0f; }
        std::memset(din, 0, sizeof din); std::memset(xl, 0, sizeof xl); std::memset(xh, 0, sizeof xh);
        pl = ph = kKeep;
        for (v4& h : hist) h = splat(0.0f);
        decPos = phase = histPos = tick = 0;
        first = true;
    }

    void process(const Tables& t, const BankCtl& c, const float* in, BankOut* out, int n)
    {
        if (first) { first = false; retarget(t, true); }
        const float fsL = (float)t.fs * 0.25f, fsH = (float)t.fs;
        const Rates lo = rates(c, fsL), hiR = rates(c, fsH);
        for (int i = 0; i < n; ++i)
        {
            din[decPos] = din[decPos + kDecTaps] = in[i];
            decPos = decPos + 1 == kDecTaps ? 0 : decPos + 1;
            if (phase == 0)
            {
                float x = 0.0f;
                const float* d = din + decPos;
                for (int k = 0; k < kDecTaps; ++k) x += t.dec[k] * d[k];
                histPos = histPos == 0 ? kIntTaps - 1 : histPos - 1;
                hist[histPos] = hist[histPos + kIntTaps] = run(t, c, lo, 0, t.lowGroups, push(xl, pl, x));
            }
            v4 s = splat(0.0f);
            const float* h = t.itp[phase];
            for (int k = 0; k < kIntTaps; ++k) s += h[k] * hist[histPos + k];
            phase = (phase + 1) & 3;
            s += run(t, c, hiR, t.lowGroups, t.groups, push(xh, ph, in[i]));
            out[i].main = s[0]; out[i].side = s[1]; out[i].sub = s[2];
            if (++tick >= 32) { tick = 0; align(t); }
        }
    }

private:
    struct Rates { float atk, rel, turn; };
    static Rates rates(const BankCtl& c, float fs)
    {
        Rates r;
        r.atk = c.attack > 0.002f ? 1.0f / (c.attack * fs) : 1.0e9f;
        r.rel = 1.0f - 1.0f / (std::max(0.025f, c.releaseHold) * fs);
        r.turn = 1.0f - std::exp(-1.0f / (0.003f * fs));
        return r;
    }

    static const float* push(float* buf, int& p, float x)
    {
        if (++p >= kHist) { std::memmove(buf, buf + kHist - kKeep, kKeep * sizeof(float)); p = kKeep; }
        buf[p] = x;
        return buf + p;
    }

    v4 run(const Tables& t, const BankCtl& c, const Rates& r, int from, int to, const float* x)
    {
        const bool useUp1 = c.up1 > 1e-5f, useUp2 = c.up2 > 1e-5f, useNaz = c.naz > 1e-5f, useDn = c.dn1 > 1e-5f;
        const v4 vx = splat(*x);
        const v4 gf = splat(c.fund), g1 = splat(c.up1), g2 = splat(c.up2), gn = splat(c.naz), gd = splat(c.dn1);
        const v4 atk = splat(r.atk), rel = splat(r.rel), turn = splat(r.turn);
        const v4 stThr = splat(c.starve * c.starve * 0.022f);
        v4 main = splat(0.0f), side = splat(0.0f), sub = splat(0.0f);
        v4 yr[kMaxGroups], yi[kMaxGroups], rs[kMaxGroups], m[kMaxGroups];

        for (int G = from; G < to; ++G)
        {
            const int* d = t.half + 4 * G;
            const v4 x1 = { x[-d[0]], x[-d[1]], x[-d[2]], x[-d[3]] };
            const v4 x2 = { x[-2 * d[0]], x[-2 * d[1]], x[-2 * d[2]], x[-2 * d[3]] };
            const v4 ar = t.co.ar[G], ai = t.co.ai[G], pr = z1r[G], pi = z1i[G], qr0 = z2r[G], qi0 = z2i[G];
            const v4 ar1 = (ar * pr - ai * pi) + (t.co.k0[G] * vx + (t.co.k1r[G] * x1 + t.co.k2r[G] * x2));
            const v4 ai1 = (ar * pi + ai * pr) + (t.co.k1i[G] * x1 + t.co.k2i[G] * x2);
            z1r[G] = ar1; z1i[G] = ai1;
            yr[G] = z2r[G] = (ar * qr0 - ai * qi0) + ar1;
            yi[G] = z2i[G] = (ar * qi0 + ai * qr0) + ai1;
        }
        for (int G = from; G < to; ++G)
        {
            const v4 m2 = yr[G] * yr[G] + yi[G] * yi[G] + 1.0e-24f;
            rs[G] = rsqrt(m2);
            mm[G] = m[G] = m2 * rs[G];
        }
        for (int G = from; G < to; ++G)
        {
            const v4 ur = yr[G] * rs[G], ui = yi[G] * rs[G];
            yr[G] = ur; yi[G] = ui;
            v4 env = m[G];
            if (c.starve > 0.0f) env = vmax(splat(0.0f), env - stThr);
            // Smooth per-band bow attack swell
            ms[G] = vmin(env, ms[G] + atk * (env + splat(1.0e-4f)));
            env = ms[G];
            v4 a = gf * (ur * t.wr[vFund][G] - ui * t.wi[vFund][G]);
            if (useUp1 || useUp2 || useNaz)
            {
                const v4 u2r = ur * ur - ui * ui, u2i = 2.0f * ur * ui;
                if (useUp1) a += g1 * (u2r * t.wr[vUp1][G] - u2i * t.wi[vUp1][G]);
                if (useNaz)
                {
                    const v4 p3r = u2r * ur - u2i * ui, p3i = u2r * ui + u2i * ur;
                    a += gn * (p3r * t.wr[vNazard][G] - p3i * t.wi[vNazard][G]);
                }
                if (useUp2)
                {
                    const v4 p4r = u2r * u2r - u2i * u2i, p4i = 2.0f * u2r * u2i;
                    a += g2 * (p4r * t.wr[vUp2][G] - p4i * t.wi[vUp2][G]);
                }
            }
            a *= env;
            main += a;
            side += a * t.pan[G];
            m[G] = env;
        }
        if (useDn) for (int G = from; G < to; ++G)
        {
            const v4 ur = yr[G], ui = yi[G], pr = hr[G], pi = hi[G];
            const v4 cr = pr + (ur * pr + ui * pi) + 1.0e-7f, ci = pi + (ui * pr - ur * pi), k = rsqrt14(cr * cr + ci * ci);
            hr[G] = cr * k; hi[G] = ci * k;
            me[G] = vmax(m[G], me[G] * rel);
            w3r[G] += turn * (t3r[G] - w3r[G]); w3i[G] += turn * (t3i[G] - w3i[G]);
            const v4 wm = c.lowSubOnly ? t.lowSubMask[G] : splat(1.0f);
            sub += me[G] * gd * wm * (hr[G] * w3r[G] - hi[G] * w3i[G]);
        }
        return (v4){ hsum(main), hsum(side), hsum(sub), 0.0f };
    }

    void align(const Tables& t)
    {
        const int n = t.groups * 4;
        const float ka = 1.0f - std::exp(-32.0f / ((float)t.fs * 0.015f));
        std::complex<float> p1;
        float amp[kMaxBands];
        for (int b = 0; b < n; ++b)
        {
            const int G = b >> 2, L = b & 3;
            amp[b] = mm[G][L];
            std::complex<float> a(hr[G][L] * u3r[b] - hi[G][L] * u3i[b], hr[G][L] * u3i[b] + hi[G][L] * u3r[b]);
            if (b == t.nLow) p1 = { p1.real() * t.seam1.real() - p1.imag() * t.seam1.imag(), p1.real() * t.seam1.imag() + p1.imag() * t.seam1.real() };
            if (b > 0) c1[b] += ka * (std::complex<float>(a.real() * p1.real() + a.imag() * p1.imag(), a.imag() * p1.real() - a.real() * p1.imag()) - c1[b]);
            p1 = a;
        }
        for (int b = 1; b < n; ++b) if (amp[b] < amp[b - 1] && c1[b].real() * sg[b] * sg[b - 1] < -0.6f) sg[b] = -sg[b];
        for (int b = n - 2; b >= 0; --b) if (amp[b] < amp[b + 1] && c1[b + 1].real() * sg[b] * sg[b + 1] < -0.6f) sg[b] = -sg[b];
        retarget(t, false);
    }

    void retarget(const Tables& t, bool now)
    {
        for (int b = 0; b < t.groups * 4; ++b)
        {
            const int G = b >> 2, L = b & 3;
            if (now) { u3r[b] = (float)std::cos(0.5 * t.acc[1][b]); u3i[b] = (float)std::sin(0.5 * t.acc[1][b]); }
            t3r[G][L] = sg[b] * t.wr[vDn1][G][L]; t3i[G][L] = sg[b] * t.wi[vDn1][G][L];
            if (now) { w3r[G] = t3r[G]; w3i[G] = t3i[G]; }
        }
    }

    v4 z1r[kMaxGroups], z1i[kMaxGroups], z2r[kMaxGroups], z2i[kMaxGroups];
    v4 ms[kMaxGroups], me[kMaxGroups], mm[kMaxGroups];
    v4 hr[kMaxGroups], hi[kMaxGroups], w3r[kMaxGroups], w3i[kMaxGroups], t3r[kMaxGroups], t3i[kMaxGroups];
    v4 hist[2 * kIntTaps];
    float din[2 * kDecTaps], xl[kHist], xh[kHist];
    int pl = kKeep, ph = kKeep;
    float sg[kMaxBands], u3r[kMaxBands], u3i[kMaxBands];
    std::complex<float> c1[kMaxBands];
    int decPos = 0, phase = 0, histPos = 0, tick = 0;
    bool first = true;
};

}  // namespace stg
