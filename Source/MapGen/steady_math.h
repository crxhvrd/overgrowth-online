// Sine, powers and the rest, the same to the last bit on every PC. Windows' own pick another way by the processor (with or
// without FMA) and change with its versions: a map built from a seed on two machines would differ by a hair, and a hair
// decides where a tree stands. These use only + - * / and whole numbers, which IEEE 754 fixes (/fp:strict, no contraction).
// After fdlibm (Sun Microsystems, freely usable); good to about 1e-15.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace steady {
inline double sin_near(double x) {  // |x| <= pi / 4
    const double z = x * x;
    return x + x * z * (-1.66666666666666324348e-01 + z * (8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 + z * (2.75573137070700676789e-06 + z * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10)))));
}
inline double cos_near(double x) {
    const double z = x * x;
    return 1 - 0.5 * z + z * z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * (2.48015872894767294178e-05 + z * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11)))));
}
inline double quarter(double x, int* q) {  // x less its whole quarter turns
    const double k = std::floor(x * 6.36619772367581382433e-01 + 0.5);
    *q = int(int64_t(k) & 3);
    return ((x - k * 1.57079632673412561417e+00) - k * 6.07710050630396597660e-11) - k * 2.02226624879595063154e-21;
}
inline double sin(double x) {
    int q;
    const double r = quarter(x, &q);
    return q == 0 ? sin_near(r) : q == 1 ? cos_near(r) : q == 2 ? -sin_near(r) : -cos_near(r);
}
inline double cos(double x) {
    int q;
    const double r = quarter(x, &q);
    return q == 0 ? cos_near(r) : q == 1 ? -sin_near(r) : q == 2 ? -cos_near(r) : sin_near(r);
}
inline double tan(double x) { return steady::sin(x) / steady::cos(x); }
inline double atan(double x) {
    static const double hi[4] = {4.63647609000806093515e-01, 7.85398163397448278999e-01, 9.82793723247329054082e-01, 1.57079632679489655800e+00};
    static const double a[11] = {3.33333333333329318027e-01, -1.99999999998764832476e-01, 1.42857142725034663711e-01, -1.11111104054623557880e-01, 9.09088713343650656196e-02, -7.69187620504482999495e-02,
                                 6.66107313738753120669e-02, -5.83357013379057348645e-02, 4.97687799461593236017e-02, -3.65315727442169155270e-02, 1.62858201153657823623e-02};
    const bool below = x < 0;
    if (below) x = -x;
    int part = -1;
    if (x >= 2.4375) x = -1 / x, part = 3;
    else if (x >= 1.1875) x = (x - 1.5) / (1 + 1.5 * x), part = 2;
    else if (x >= 0.6875) x = (x - 1) / (x + 1), part = 1;
    else if (x >= 0.4375) x = (2 * x - 1) / (2 + x), part = 0;
    const double z = x * x;
    double s = 0;
    for (int i = 10; i >= 0; --i) s = a[i] + z * s;
    const double r = (part < 0 ? 0 : hi[part]) + (x - x * z * s);
    return below ? -r : r;
}
inline double atan2(double y, double x) {
    const double pi = 3.14159265358979311600e+00;
    if (x == 0) return y == 0 ? 0 : y > 0 ? pi / 2 : -pi / 2;
    const double r = steady::atan(y / x);
    return x > 0 ? r : y >= 0 ? r + pi : r - pi;
}
inline double log(double x) {  // x > 0
    int e;
    double m = std::frexp(x, &e);
    if (m < 7.07106781186547524401e-01) m *= 2, --e;
    const double f = m - 1, s = f / (2 + f), z = s * s;
    const double r = z * (6.666666666666735130e-01 + z * (3.999999999940941908e-01 + z * (2.857142874366239149e-01 + z * (2.222219843214978396e-01 + z * (1.818357216161805012e-01 + z * (1.531383769920937332e-01 + z * 1.479819860511658591e-01))))));
    const double half = 0.5 * f * f;
    return e * 6.93147180369123816490e-01 - ((half - (s * (half + r) + e * 1.90821492927058770002e-10)) - f);
}
inline double exp(double x) {
    if (x < -700) return 0;
    const double k = std::floor(x * 1.44269504088896338700e+00 + 0.5);
    const double hi = x - k * 6.93147180369123816490e-01, lo = k * 1.90821492927058770002e-10, r = hi - lo, z = r * r;
    const double c = r - z * (1.66666666666666019037e-01 + z * (-2.77777777770155933842e-03 + z * (6.61375632143793436117e-05 + z * (-1.65339022054652515390e-06 + z * 4.13813679705723846039e-08))));
    return std::ldexp(1 - ((lo - r * c / (2 - c)) - hi), int(k));
}
inline double pow(double x, double y) { return x <= 0 ? (y == 0 ? 1 : 0) : steady::exp(y * steady::log(x)); }  // (nothing here takes powers of what is below 0)
inline float sin(float x) { return float(steady::sin(double(x))); }
inline float cos(float x) { return float(steady::cos(double(x))); }
inline float tan(float x) { return float(steady::tan(double(x))); }
inline float atan2(float y, float x) { return float(steady::atan2(double(y), double(x))); }
inline float log(float x) { return float(steady::log(double(x))); }
inline float exp(float x) { return float(steady::exp(double(x))); }
inline float pow(float x, float y) { return float(steady::pow(double(x), double(y))); }
}  // namespace steady
