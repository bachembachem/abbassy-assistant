#pragma once
// Kleine, abhängigkeitsfreie FFT (Radix-2). Nur für die Analyse, nicht für den Audio-Thread.
#include <cmath>
#include <complex>
#include <vector>

namespace afg
{
class Fft
{
public:
    explicit Fft (int sizeLog2)
        : n (1 << sizeLog2), bitrev ((size_t) n), twiddle ((size_t) n / 2)
    {
        const double pi = 3.14159265358979323846;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < sizeLog2; ++b)
                if (i & (1 << b))
                    r |= 1 << (sizeLog2 - 1 - b);
            bitrev[(size_t) i] = r;
        }
        for (int k = 0; k < n / 2; ++k)
            twiddle[(size_t) k] = std::polar (1.0, -2.0 * pi * k / n);
    }

    int size() const noexcept { return n; }

    // In-place Vorwärts-FFT.
    void transform (std::vector<std::complex<double>>& a) const
    {
        for (int i = 0; i < n; ++i)
        {
            const int j = bitrev[(size_t) i];
            if (j > i)
                std::swap (a[(size_t) i], a[(size_t) j]);
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1;
            const int step = n / len;
            for (int i = 0; i < n; i += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    const auto w = twiddle[(size_t) (k * step)];
                    const auto u = a[(size_t) (i + k)];
                    const auto v = a[(size_t) (i + k + half)] * w;
                    a[(size_t) (i + k)]        = u + v;
                    a[(size_t) (i + k + half)] = u - v;
                }
            }
        }
    }

private:
    int n;
    std::vector<int> bitrev;
    std::vector<std::complex<double>> twiddle;
};
} // namespace afg
