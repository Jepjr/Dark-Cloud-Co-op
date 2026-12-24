// coop-detmath: the game's own sine, cosine and the like. Two copies in lockstep must get the same bits from every call, and
// the C runtime's do not promise that: Windows picks its code by processor (cosf and logf differ between one with FMA3 and one
// without) and Wine's (a Steam Deck under Proton) is another library. These definitions take the runtime's names, so every
// call in the exe, Chronicle's included, links to them (as runtime.cpp's rand does). They use only + - * / and the square
// root, which IEEE 754 fixes to the last bit. The float forms are worked out in double and rounded once, which is nearest to
// what Windows gave (at most 6 results in 1,000 differ, by the last bit).
//
// The numbers the game reads from its text (atof: models, cloth, items, scripts) are here too, for the same reason: libc++'s
// from_chars, which ships with the game, gives the nearest number to what is written, as Windows' does.
//
// Not here: sqrt, fmod, remainder, floor, ceil, round, trunc, ldexp, nextafter. Their answers are exact by definition.
// The exe may take no other function from the runtime's math library: build\MathImports.ps1 checks it after every link.
//
// The polynomials and the reduction constants are fdlibm's:
// Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved. Developed at SunPro, a Sun Microsystems, Inc. business.
// Permission to use, copy, modify, and distribute this software is freely granted, provided that this notice is preserved.
#include "coop/detmath.hpp"

#include "coop/coop_core.hpp"  // Mutated
#include "coop/coop_state.hpp" // COOP_LOCAL

#include <bit>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32 // (windows.h's RECT and the like clash with the game's)
extern "C" __declspec(dllimport) void *__stdcall GetModuleHandleA(const char *name);
extern "C" __declspec(dllimport) void *__stdcall GetProcAddress(void *module, const char *name);
#endif

// Whatever the build's flags say: no a*b+c in one rounding, no reordering.
#if defined(__FAST_MATH__) || (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__)
#error "detmath.cpp must not be built with -ffast-math: its answers would no longer be the same on every PC"
#endif
#pragma float_control(precise, on)
#pragma clang fp contract(off)

namespace {

constexpr double kPi      = 3.14159265358979311600e+00;
constexpr double kPiLow   = 1.22464679914735317723e-16;
constexpr double kHalfPi  = 1.57079632679489655800e+00;
constexpr double kInvPio2 = 6.36619772367581382433e-01;
constexpr double kPio2Hi  = 1.57079631090164184570e+00; // its first 25 bits, so times a count below 2^28 is exact
constexpr double kPio2Lo  = 1.58932547735281966916e-08;
constexpr double kLn2Hi   = 6.93147180369123816490e-01;
constexpr double kLn2Lo   = 1.90821492927058770002e-10;

std::uint32_t High(double x) { return (std::uint32_t) (std::bit_cast<std::uint64_t>(x) >> 32); }
double        WithHigh(double x, std::uint32_t high) {
    return std::bit_cast<double>(((std::uint64_t) high << 32) | (std::bit_cast<std::uint64_t>(x) & 0xFFFFFFFFu));
}
double NoLow(double x) { return std::bit_cast<double>(std::bit_cast<std::uint64_t>(x) & ~0xFFFFFFFFull); }

// Sine and cosine on [-pi/4, pi/4]
double SinNear(double x) {
    const double z = x * x;
    const double w = z * z;
    const double r = 8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 + z * 2.75573137070700676789e-06) +
                     z * w * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10);
    return __builtin_copysign(x + z * x * (-1.66666666666666324348e-01 + z * r), x); // (-0's is -0)
}

double CosNear(double x) {
    const double z = x * x;
    const double w = z * z;
    const double r = z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * 2.48015872894767294178e-05)) +
                     w * w * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11));
    const double hz = 0.5 * z;
    const double h  = 1.0 - hz;
    return h + (((1.0 - h) - hz) + z * r);
}

// x less its nearest multiple of pi/2, and which quarter turn that was
double Reduce(double x, int &quarter) {
    if (!(__builtin_fabs(x) < 268435456.0)) { // 2^28: no angle (a float there is 32 apart), the infinities and NaN
        x = std::fmod(x, 2.0 * kPi);          // (exact; NaN for the last two)
        if (x != x) {
            quarter = 0;
            return x;
        }
    }
    const long long n = (long long) (x * kInvPio2 + __builtin_copysign(0.5, x));
    quarter           = (int) (n & 3);
    return (x - (double) n * kPio2Hi) - (double) n * kPio2Lo;
}

// The sine `turns` quarter turns on (one: the cosine)
double Sin(double x, int turns) {
    int          quarter = 0;
    const double r       = __builtin_fabs(x) < 0.785398 ? x : Reduce(x, quarter);
    quarter += turns;
    const double s = (quarter & 1) != 0 ? CosNear(r) : SinNear(r);
    return (quarter & 2) != 0 ? -s : s;
}

double Tan(double x) {
    int          quarter = 0;
    const double r       = __builtin_fabs(x) < 0.785398 ? x : Reduce(x, quarter);
    return (quarter & 1) != 0 ? -CosNear(r) / SinNear(r) : SinNear(r) / CosNear(r);
}

// The arc tangent of x >= 0 (or NaN)
double AtanPositive(double x) {
    double hi = 0.0, lo = 0.0;
    if (x >= 2.4375) {
        hi = kHalfPi, lo = 6.12323399573676603587e-17;
        x = -1.0 / x;
    } else if (x >= 1.1875) {
        hi = 9.82793723247329054082e-01, lo = 1.39033110312309984516e-17;
        x = (x - 1.5) / (1.0 + 1.5 * x);
    } else if (x >= 0.6875) {
        hi = 7.85398163397448278999e-01, lo = 3.06161699786838301793e-17;
        x = (x - 1.0) / (x + 1.0);
    } else if (x >= 0.4375) {
        hi = 4.63647609000806093515e-01, lo = 2.26987774529616870924e-17;
        x = (2.0 * x - 1.0) / (2.0 + x);
    }
    const double z  = x * x;
    const double w  = z * z;
    const double s1 = z * (3.33333333333329318027e-01 + w * (1.42857142725034663711e-01 + w * (9.09088713343650656196e-02 +
                      w * (6.66107313738753120669e-02 + w * (4.97687799461593236017e-02 + w * 1.62858201153657823623e-02)))));
    const double s2 = w * (-1.99999999998764832476e-01 + w * (-1.11111104054623557880e-01 + w * (-7.69187620504482999495e-02 +
                      w * (-5.83357013379057348645e-02 + w * -3.65315727442169155270e-02))));
    return hi - ((x * (s1 + s2) - lo) - x);
}

double Atan2(double y, double x) {
    if (x != x || y != y) {
        return x + y;
    }
    const double ay = __builtin_fabs(y), ax = __builtin_fabs(x);
    double       a;
    if (ay == 0.0) {
        a = 0.0;
    } else if (ax == 0.0) {
        a = kHalfPi;
    } else if (std::isinf(ax) && std::isinf(ay)) {
        a = 0.25 * kPi;
    } else {
        a = AtanPositive(ay / ax);
    }
    if (std::signbit(x)) {
        a = kPi - (a - kPiLow);
    }
    return __builtin_copysign(a, y);
}

double Exp(double x) {
    if (x != x) {
        return x;
    }
    if (x > 709.782712893384) {
        return HUGE_VAL;
    }
    if (x < -745.2) {
        return 0.0;
    }
    const int    k  = (int) (x * 1.44269504088896338700e+00 + __builtin_copysign(0.5, x));
    const double hi = x - k * kLn2Hi;
    const double lo = k * kLn2Lo;
    const double r  = hi - lo;
    const double t  = r * r;
    const double c  = r - t * (1.66666666666666019037e-01 + t * (-2.77777777770155933842e-03 + t * (6.61375632143793436117e-05 +
                     t * (-1.65339022054652515390e-06 + t * 4.13813679705723846039e-08))));
    return __builtin_ldexp(1.0 - ((lo - (r * c) / (2.0 - c)) - hi), k);
}

double Log(double x) {
    if (x != x || (std::isinf(x) && x > 0.0)) {
        return x;
    }
    if (x <= 0.0) {
        return x == 0.0 ? -HUGE_VAL : __builtin_nan("");
    }
    int k = 0;
    if (High(x) < 0x00100000u) { // below the normal range
        k = -54;
        x *= 18014398509481984.0;
    }
    std::uint32_t       high = High(x);
    const std::uint32_t i    = ((high & 0x000FFFFFu) + 0x95F64u) & 0x100000u; // above the square root of 2: its half
    k += (int) (high >> 20) - 1023 + (int) (i >> 20);
    x = WithHigh(x, (high & 0x000FFFFFu) | (i ^ 0x3FF00000u));
    const double f    = x - 1.0;
    const double hfsq = 0.5 * f * f;
    const double s    = f / (2.0 + f);
    const double z    = s * s;
    const double w    = z * z;
    const double t1   = w * (3.999999999940941908e-01 + w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01));
    const double t2   = z * (6.666666666666735130e-01 + w * (2.857142874366239149e-01 + w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)));
    return k * kLn2Hi - ((hfsq - (s * (hfsq + (t1 + t2)) + k * kLn2Lo)) - f);
}

// x to the power y: log2 x in two parts (about 70 bits), times y, then 2 to that
double Pow(double x, double y) {
    if (y == 0.0 || x == 1.0) {
        return 1.0;
    }
    if (x != x || y != y) {
        return x + y;
    }
    double ax = __builtin_fabs(x);
    if (std::isinf(y)) {
        return ax == 1.0 ? 1.0 : (ax > 1.0) == (y > 0.0) ? HUGE_VAL : 0.0;
    }
    const bool whole = std::trunc(y) == y;
    const bool odd   = whole && std::fmod(y, 2.0) != 0.0;
    if (ax == 0.0 || std::isinf(ax)) {
        const double z = (ax == 0.0) == (y > 0.0) ? 0.0 : HUGE_VAL;
        return std::signbit(x) && odd ? -z : z;
    }
    if (x < 0.0 && !whole) {
        return __builtin_nan("");
    }
    const double sign = x < 0.0 && odd ? -1.0 : 1.0;
    if (y == 1.0) {
        return x;
    }
    if (y == 2.0) {
        return x * x;
    }
    int n = 0;
    if (High(ax) < 0x00100000u) { // below the normal range
        ax *= 9007199254740992.0;
        n = -53;
    }
    std::uint32_t ix = High(ax);
    n += (int) (ix >> 20) - 0x3FF;
    const std::uint32_t j = ix & 0x000FFFFFu;
    ix                    = j | 0x3FF00000u;
    int k                 = 0;
    if (j > 0x3988Eu) {
        if (j < 0xBB67Au) {
            k = 1;
        } else {
            n += 1;
            ix -= 0x00100000u;
        }
    }
    ax                = WithHigh(ax, ix);
    const double base = k != 0 ? 1.5 : 1.0;
    const double dp_h = k != 0 ? 5.84962487220764160156e-01 : 0.0;
    const double dp_l = k != 0 ? 1.35003920212974897128e-08 : 0.0;
    double       u    = ax - base;
    double       v    = 1.0 / (ax + base);
    const double ss   = u * v;
    const double s_h  = NoLow(ss);
    double       t_h  = WithHigh(0.0, ((ix >> 1) | 0x20000000u) + 0x00080000u + ((std::uint32_t) k << 18));
    double       t_l  = ax - (t_h - base);
    const double s_l  = v * ((u - s_h * t_h) - s_h * t_l);
    double       s2   = ss * ss;
    double       r    = s2 * s2 * (5.99999999999994648725e-01 + s2 * (4.28571428578550184252e-01 + s2 * (3.33333329818377432918e-01 +
                   s2 * (2.72728123808534006489e-01 + s2 * (2.30660745775561754067e-01 + s2 * 2.06975017800338417784e-01)))));
    r += s_l * (s_h + ss);
    s2                = s_h * s_h;
    t_h               = NoLow(3.0 + s2 + r);
    t_l               = r - ((t_h - 3.0) - s2);
    u                 = s_h * t_h;
    v                 = s_l * t_h + t_l * ss;
    double       p_h  = NoLow(u + v);
    double       p_l  = v - (p_h - u);
    const double z_h  = 9.61796700954437255859e-01 * p_h;
    const double z_l  = -7.02846165095275826516e-09 * p_h + p_l * 9.61796693925975554329e-01 + dp_l;
    const double t1   = NoLow(((z_h + z_l) + dp_h) + n);
    const double t2   = z_l - (((t1 - n) - dp_h) - z_h);
    const double y1   = NoLow(y);
    p_l               = (y - y1) * t1 + y * t2;
    p_h               = y1 * t1;
    const double z    = p_l + p_h;
    if (z >= 1024.0) {
        return sign * HUGE_VAL;
    }
    if (z < -1075.0) {
        return sign * 0.0;
    }
    const int m = (int) (z + __builtin_copysign(0.5, z));
    p_h -= m;
    const double t  = NoLow(p_l + p_h);
    const double a  = t * 6.93147182464599609375e-01;
    const double b  = (p_l - (t - p_h)) * 6.93147180559945286227e-01 + t * -1.90465429995776804525e-09;
    const double e  = a + b;
    const double w  = b - (e - a);
    const double ee = e * e;
    const double c  = e - ee * (1.66666666666666019037e-01 + ee * (-2.77777777770155933842e-03 + ee * (6.61375632143793436117e-05 +
                     ee * (-1.65339022054652515390e-06 + ee * 4.13813679705723846039e-08))));
    return sign * __builtin_ldexp(1.0 - (((e * c) / (c - 2.0) - (w + e * w)) - e), m);
}

double Hypot(double x, double y) {
    if (std::isinf(x) || std::isinf(y)) {
        return HUGE_VAL;
    }
    return __builtin_sqrt(x * x + y * y);
}

bool g_text_naive = false; // a joiner's numbers from text are worked out digit by digit (a test's twin, set by MathStart)
COOP_LOCAL(g_text_naive, "a test's switch");

// The number text starts with, rounded once to F, and where it ends (strtod's rules).
template <class F> F FromText(const char *text, char **end) {
    const char *at = text;
    while (*at == ' ' || (*at >= '\t' && *at <= '\r')) {
        at++;
    }
    const bool minus = *at == '-';
    if (minus || *at == '+') {
        at++;
    }
    const bool  hex  = at[0] == '0' && (at[1] == 'x' || at[1] == 'X');
    const char *from = hex ? at + 2 : at;
    const char *stop = from; // (the text may run on for a whole file: from_chars is given only what can be a number)
    while ((*stop >= '0' && *stop <= '9') || (*stop >= 'a' && *stop <= 'z') || (*stop >= 'A' && *stop <= 'Z') || *stop == '.' || *stop == '+' ||
           *stop == '-') {
        stop++;
    }
    F          value = 0;
    const auto got   = *from == '-' ? std::from_chars_result{from, std::errc::invalid_argument} // (a second sign)
                                    : std::from_chars(from, stop, value, hex ? std::chars_format::hex : std::chars_format::general);
    const char *past = got.ptr;
    if (got.ec == std::errc::invalid_argument) { // no number ("0x" alone: its 0)
        past  = hex ? at + 1 : text;
        value = 0;
    } else if (got.ec == std::errc::result_out_of_range) { // (value: libc++ gives the infinity or the 0)
        errno = ERANGE;
    }
    if (g_text_naive && !hex && got.ec == std::errc()) { // the twin: each digit's step rounded
        F scale = 1;
        value   = 0;
        for (const char *c = from; c != past && ((*c >= '0' && *c <= '9') || *c == '.'); c++) {
            if (*c == '.') {
                scale = (F) 0.1;
            } else if (scale == 1) {
                value = value * 10 + (F) (*c - '0');
            } else {
                value += (F) (*c - '0') * scale;
                scale *= (F) 0.1;
            }
        }
    }
    if (end != nullptr) {
        *end = const_cast<char *>(past);
    }
    return minus && past != text ? -value : value;
}

// This copy's sinf and cosf are the C runtime's again (a test's twin, set by MathStart alone); null: ours.
struct SystemMath {
    float (*sinf)(float) = nullptr;
    float (*cosf)(float) = nullptr;
    bool said            = false; // MathStart's line
};
SystemMath g_system;
COOP_LOCAL(g_system, "a test's switch and this copy's log line");

} // namespace

extern "C" {
float  sinf(float x) { return g_system.sinf != nullptr ? g_system.sinf(x) : (float) Sin(x, 0); }
float  cosf(float x) { return g_system.cosf != nullptr ? g_system.cosf(x) : (float) Sin(x, 1); }
float  tanf(float x) { return (float) Tan(x); }
float  asinf(float x) { return (float) Atan2(x, __builtin_sqrt((1.0 - x) * (1.0 + x))); }
float  acosf(float x) { return (float) Atan2(__builtin_sqrt((1.0 - x) * (1.0 + x)), x); }
float  atan2f(float y, float x) { return (float) Atan2(y, x); }
float  expf(float x) { return (float) Exp(x); }
float  logf(float x) { return (float) Log(x); }
float  powf(float x, float y) { return (float) Pow(x, y); }
double sin(double x) { return Sin(x, 0); }
double cos(double x) { return Sin(x, 1); }
double pow(double x, double y) { return Pow(x, y); }
double exp2(double x) { return Pow(2.0, x); }
double hypot(double x, double y) { return Hypot(x, y); }
double _hypot(double x, double y) { return Hypot(x, y); }
double atof(const char *text) { return FromText<double>(text, nullptr); }
double strtod(const char *__restrict text, char **__restrict end) { return FromText<double>(text, end); }
float  strtof(const char *__restrict text, char **__restrict end) { return FromText<float>(text, end); }
}

namespace coop {

// A sum of what the functions the exe links to answer. Every copy on every PC says the same.
// DC_COOP_MUTATE=system_math (a test's): a joiner's sine and cosine are the C runtime's, as on a Deck without this file.
void MathStart(bool joiner) {
    if (g_system.said) {
        return;
    }
    g_system.said = true;
#ifdef _WIN32
    if (joiner && Mutated("system_math")) {
        void *crt     = GetModuleHandleA("ucrtbase.dll");
        g_system.sinf     = (float (*)(float)) GetProcAddress(crt, "sinf");
        g_system.cosf     = (float (*)(float)) GetProcAddress(crt, "cosf");
    }
#endif
    std::uint32_t sum = 2166136261u;
    const auto    add = [&sum](float v) { sum = (sum ^ std::bit_cast<std::uint32_t>(v)) * 16777619u; };
    for (int i = 1; i <= 20000; ++i) {
        const float x = (float) i * 0.00137f;
        add(::sinf(x)), add(::cosf(x));
        if (i % 16 == 0) {
            add(::tanf(x)), add(::atan2f(x, 3.7f)), add(::acosf(x * 0.03f)), add(::asinf(x * 0.03f)), add(::expf(x * 0.5f));
            add(::logf(x)), add(::powf(x, 1.7f)), add(::hypotf(x, 2.3f));
        }
    }
    std::fprintf(stderr, "coop-math: this copy's sine and the like sum to %08x\n", sum);
    // The same for numbers read from text (test_sync.py works this sum out itself).
    g_text_naive = joiner && Mutated("text_naive");
    sum          = 2166136261u;
    for (std::uint32_t i = 1; i <= 5000; ++i) {
        char text[32];
        std::snprintf(text, sizeof text, "%s%u.%09u", i % 3 == 0 ? "-" : "", i % 100u, i * 2654435761u % 1000000000u);
        add((float) ::atof(text)), add(::strtof(text, nullptr));
    }
    std::fprintf(stderr, "coop-math: this copy's numbers read from text sum to %08x\n", sum);
}

} // namespace coop
