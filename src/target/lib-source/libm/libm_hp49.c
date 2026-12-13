/*
 * Portable math library routines for HP49G / HP49G+ / HP50g.
 *
 * Uses only supported HP49G ML floating-point primitives (via libgcc's
 * ADDF/MULTF/DIVF/TST15 and libm's SQRTF/fabs), avoiding HP48-only
 * unsupported bank-0 jump-table addresses so the same binary runs on all
 * HP49G / HP50g ROM versions.
 */

#include <math.h>

static const double HP_PI      = 3.141592653589793;
static const double HP_TWO_PI  = 6.283185307179586;
static const double HP_PI_2    = 1.570796326794897;
static const double HP_PI_4    = 0.7853981633974483;
static const double HP_PI_6    = 0.5235987755982989;
static const double HP_LN2     = 0.6931471805599453;
static const double HP_LN10    = 2.302585092994046;
static const double HP_SQRT2   = 1.414213562373095;
static const double HP_SQRT1_2 = 0.7071067811865475;
static const double HP_SQRT3   = 1.732050807568877;
static const double HP_TAN15   = 0.2679491924311227; /* tan(pi/12) = 2 - sqrt(3) */

/* Convert signed int to double without requiring ___floatdidf. */
static double
i2d (int n)
{
  double res = 0.0;
  double bit = 1.0;
  int neg = 0;
  unsigned int u;

  if (n < 0)
    {
      neg = 1;
      u = (unsigned int)(-(n + 1)) + 1U;
    }
  else
    u = (unsigned int)n;

  while (u != 0U)
    {
      if (u & 1U)
	res += bit;
      bit += bit;
      u >>= 1;
    }
  return neg ? -res : res;
}

double
floor (double x)
{
  double t;
  if (x >= 1.0e12 || x <= -1.0e12)
    return x;
  if (x >= 0.0)
    {
      if (x < 2147483647.0)
	t = i2d ((int)x);
      else
	{
	  double scale = 1000000000.0;
	  double hi = i2d ((int)(x / scale)) * scale;
	  t = hi + i2d ((int)(x - hi));
	}
    }
  else
    {
      double ax = -x;
      if (ax < 2147483647.0)
	t = -i2d ((int)ax);
      else
	{
	  double scale = 1000000000.0;
	  double hi = i2d ((int)(ax / scale)) * scale;
	  t = -(hi + i2d ((int)(ax - hi)));
	}
    }
  while (t > x)
    t -= 1.0;
  while (t + 1.0 <= x)
    t += 1.0;
  return t;
}

double
ceil (double x)
{
  double f = floor (x);
  if (f < x)
    return f + 1.0;
  return f;
}

double
expm1 (double x)
{
  double ax = fabs (x);
  if (ax < 0.35)
    {
      /* Direct Taylor series for exp(x) - 1: avoids cancellation near 0 */
      double term = x;
      double sum = x;
      double dn = 1.0;
      int i;
      for (i = 2; i <= 16; i++)
	{
	  dn += 1.0;
	  term = term * x / dn;
	  sum += term;
	  if (fabs (term) < 1.0e-13 * fabs (sum))
	    break;
	}
      return sum;
    }
  return exp (x) - 1.0;
}

double
exp (double x)
{
  double kf, r, sum, term, dn, p2;
  int k, neg, i;

  if (x == 0.0)
    return 1.0;
  if (x > 1148.0)
    return HUGE_VAL;
  if (x < -1148.0)
    return 0.0;

  kf = floor (x / HP_LN2 + 0.5);
  k = (int)kf;
  r = x - kf * HP_LN2;

  /* Taylor series for exp(r), |r| <= ln(2)/2 ~= 0.3466 */
  sum = 1.0;
  term = 1.0;
  dn = 0.0;
  for (i = 1; i <= 18; i++)
    {
      dn += 1.0;
      term = term * r / dn;
      sum += term;
      if (fabs (term) < 1.0e-13)
	break;
    }

  /* Multiply by 2^k using binary exponentiation */
  neg = 0;
  if (k < 0)
    {
      neg = 1;
      k = -k;
    }
  p2 = 2.0;
  while (k > 0)
    {
      if (k & 1)
	sum = neg ? (sum / p2) : (sum * p2);
      k >>= 1;
      if (k > 0)
	p2 *= p2;
    }
  return sum;
}

double
log (double x)
{
  int k = 0;
  double u, u2, term, sum, dn;
  int i;

  if (x <= 0.0)
    return -HUGE_VAL;
  if (x == 1.0)
    return 0.0;

  /* Coarse scaling by powers of 1024 / 2 so x enters [sqrt(0.5), sqrt(2)] */
  while (x >= 1024.0)
    {
      x *= 0.0009765625; /* 1 / 1024 */
      k += 10;
    }
  while (x < 0.0009765625)
    {
      x *= 1024.0;
      k -= 10;
    }
  while (x > HP_SQRT2)
    {
      x *= 0.5;
      k++;
    }
  while (x < HP_SQRT1_2)
    {
      x += x;
      k--;
    }

  /* ln(x) = 2 * (u + u^3/3 + u^5/5 + ...), u = (x-1)/(x+1), |u| <= 0.1716 */
  u = (x - 1.0) / (x + 1.0);
  u2 = u * u;
  term = u;
  sum = u;
  dn = 1.0;
  for (i = 1; i <= 16; i++)
    {
      term *= u2;
      dn += 2.0;
      sum += term / dn;
      if (fabs (term) < 1.0e-13)
	break;
    }
  return (sum + sum) + i2d (k) * HP_LN2;
}

double
log10 (double x)
{
  return log (x) / HP_LN10;
}

double
log1p (double x)
{
  if (fabs (x) < 0.2)
    {
      double u = x / (2.0 + x);
      double u2 = u * u;
      double term = u;
      double sum = u;
      double dn = 1.0;
      int i;
      for (i = 1; i <= 16; i++)
	{
	  term *= u2;
	  dn += 2.0;
	  sum += term / dn;
	  if (fabs (term) < 1.0e-13 * fabs (sum))
	    break;
	}
      return sum + sum;
    }
  return log (1.0 + x);
}

static double
sin_kernel (double r)
{
  double r2 = r * r;
  double term = r;
  double sum = r;
  double d = 1.0;
  int i;
  for (i = 1; i <= 10; i++)
    {
      double d1 = d + 1.0;
      double d2 = d + 2.0;
      term = -term * r2 / (d1 * d2);
      sum += term;
      d = d2;
      if (fabs (term) < 1.0e-13)
	break;
    }
  return sum;
}

static double
cos_kernel (double r)
{
  double r2 = r * r;
  double term = 1.0;
  double sum = 1.0;
  double d = 0.0;
  int i;
  for (i = 1; i <= 10; i++)
    {
      double d1 = d + 1.0;
      double d2 = d + 2.0;
      term = -term * r2 / (d1 * d2);
      sum += term;
      d = d2;
      if (fabs (term) < 1.0e-13)
	break;
    }
  return sum;
}

double
sin (double x)
{
  double qf, r;
  int q;

  qf = floor (x / HP_PI_2 + 0.5);
  r = x - qf * HP_PI_2;
  q = ((int)qf) & 3;
  if (q == 0)
    return sin_kernel (r);
  if (q == 1)
    return cos_kernel (r);
  if (q == 2)
    return -sin_kernel (r);
  return -cos_kernel (r);
}

double
cos (double x)
{
  double qf, r;
  int q;

  qf = floor (x / HP_PI_2 + 0.5);
  r = x - qf * HP_PI_2;
  q = ((int)qf) & 3;
  if (q == 0)
    return cos_kernel (r);
  if (q == 1)
    return -sin_kernel (r);
  if (q == 2)
    return -cos_kernel (r);
  return sin_kernel (r);
}

double
tan (double x)
{
  return sin (x) / cos (x);
}

double
atan (double x)
{
  int neg = 0, inv = 0, red = 0;
  double u2, term, sum, dn, res;
  int i;

  if (x < 0.0)
    {
      neg = 1;
      x = -x;
    }
  if (x > 1.0)
    {
      inv = 1;
      x = 1.0 / x;
    }
  if (x > HP_TAN15)
    {
      red = 1;
      x = (x * HP_SQRT3 - 1.0) / (x + HP_SQRT3);
    }

  /* |x| <= tan(pi/12) ~= 0.26795 */
  u2 = x * x;
  term = x;
  sum = x;
  dn = 1.0;
  for (i = 1; i <= 16; i++)
    {
      term = -term * u2;
      dn += 2.0;
      sum += term / dn;
      if (fabs (term) < 1.0e-13)
	break;
    }

  res = red ? (HP_PI_6 + sum) : sum;
  if (inv)
    res = HP_PI_2 - res;
  return neg ? -res : res;
}

double
atan2 (double y, double x)
{
  if (x > 0.0)
    return atan (y / x);
  if (x < 0.0)
    return (y >= 0.0) ? (atan (y / x) + HP_PI) : (atan (y / x) - HP_PI);
  if (y > 0.0)
    return HP_PI_2;
  if (y < 0.0)
    return -HP_PI_2;
  return 0.0;
}

double
asin (double x)
{
  double t;
  if (x >= 1.0)
    return HP_PI_2;
  if (x <= -1.0)
    return -HP_PI_2;
  t = sqrt (1.0 - x * x);
  return atan2 (x, t);
}

double
acos (double x)
{
  return HP_PI_2 - asin (x);
}

double
sinh (double x)
{
  double ax = fabs (x);
  if (ax < 0.5)
    {
      double e = expm1 (ax);
      double r = 0.5 * (e + e / (1.0 + e));
      return (x < 0.0) ? -r : r;
    }
  else
    {
      double ep = exp (ax);
      double r = 0.5 * (ep - 1.0 / ep);
      return (x < 0.0) ? -r : r;
    }
}

double
cosh (double x)
{
  double ep = exp (fabs (x));
  return 0.5 * (ep + 1.0 / ep);
}

double
tanh (double x)
{
  double ax = fabs (x);
  double r;
  if (ax > 20.0)
    r = 1.0;
  else
    {
      double e2 = expm1 (ax + ax);
      r = e2 / (e2 + 2.0);
    }
  return (x < 0.0) ? -r : r;
}

double
asinh (double x)
{
  double ax = fabs (x);
  double r = log1p (ax + ax * ax / (1.0 + sqrt (1.0 + ax * ax)));
  return (x < 0.0) ? -r : r;
}

double
acosh (double x)
{
  if (x < 1.0)
    return 0.0;
  return log (x + sqrt ((x - 1.0) * (x + 1.0)));
}

double
atanh (double x)
{
  double ax = fabs (x);
  double r = 0.5 * log1p ((ax + ax) / (1.0 - ax));
  return (x < 0.0) ? -r : r;
}
