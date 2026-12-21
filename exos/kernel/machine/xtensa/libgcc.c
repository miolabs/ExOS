// Compiler support routines for the call0 ABI.
//
// Espressif's toolchain only has libgcc for the windowed ABI, which code
// compiled with -mabi=call0 cannot call. These are the routines that ExOS
// needs; add here what a link asks for (64 bit integers only: there is no
// software floating point, so no double arithmetic).

typedef unsigned long long u64;
typedef long long s64;

__attribute__((used)) u64 __udivmoddi4(u64 n, u64 d, u64 *rem)
{
	u64 q = 0;
	if (d == 0)
	{
		if (rem) *rem = 0;
		return ~0ULL;
	}
	if ((n >> 32) == 0 && (d >> 32) == 0)
	{
		// NOTE: the processor divides 32 bit numbers
		if (rem) *rem = (unsigned long)n % (unsigned long)d;
		return (unsigned long)n / (unsigned long)d;
	}
	u64 r = 0;
	for (int i = 63; i >= 0; i--)
	{
		r = (r << 1) | ((n >> i) & 1);
		if (r >= d)
		{
			r -= d;
			q |= 1ULL << i;
		}
	}
	if (rem) *rem = r;
	return q;
}

u64 __udivdi3(u64 n, u64 d)
{
	return __udivmoddi4(n, d, (u64 *)0);
}

u64 __umoddi3(u64 n, u64 d)
{
	u64 r;
	__udivmoddi4(n, d, &r);
	return r;
}

s64 __divdi3(s64 n, s64 d)
{
	int neg = (n < 0) != (d < 0);
	u64 q = __udivmoddi4(n < 0 ? -(u64)n : (u64)n, d < 0 ? -(u64)d : (u64)d, (u64 *)0);
	return neg ? -(s64)q : (s64)q;
}

s64 __moddi3(s64 n, s64 d)
{
	u64 r;
	__udivmoddi4(n < 0 ? -(u64)n : (u64)n, d < 0 ? -(u64)d : (u64)d, &r);
	return n < 0 ? -(s64)r : (s64)r;
}

unsigned long __bswapsi2(unsigned long v)
{
	return (v >> 24) | ((v >> 8) & 0xFF00) | ((v << 8) & 0xFF0000) | (v << 24);
}
