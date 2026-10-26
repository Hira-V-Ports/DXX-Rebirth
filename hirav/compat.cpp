// compat.cpp -- the C and C++ library DXX-Rebirth and PhysicsFS call, for
// Hira-V (Hira-V; not part of DXX-Rebirth).
//
// The game is hosted C++23, compiled against newlib's and libstdc++'s HEADERS,
// with neither library linked: their code addresses its data absolutely,
// which a program the loader moves cannot have (QuickNES and FrodoC64 found
// the same). libu has the heap, mem*, operator new/delete and
// __cxa_pure_virtual; user/div64.cpp the 64-bit division. What is left is
// here:
//
//   - stdio: the console (printf, puts: hirav/sys.cpp's hv_log). The game's
//     files are PhysicsFS's, which has its own platform (physfs/).
//   - vsnprintf with what the game's formats use (%s %d %i %u %x %c %p %f,
//     flags, width and precision, '*'), and sscanf for its settings files.
//   - <string.h>, <ctype.h>, <stdlib.h> (strtol, strtod: correctly rounded
//     for the short decimals bitmaps.tbl and the console have, so a value
//     read here is the value the host reads), <time.h>. (<math.h> is
//     umath's: umath/, linked into every program.)
//   - libstdc++'s out-of-line parts the headers name: the red-black tree's
//     rebalancing (std::map), the hash table's growth policy
//     (std::unordered_map), basic_string<char> (instantiated here),
//     make_shared's tag, steady_clock, and the std::__throw_* (there are no
//     exceptions: a report and an exit).
//   - stdio's file calls, which open nothing (libADLMIDI's adl_openFile;
//     the game hands it songs in memory), and std::list's node links.
//   - plain __sync_*_and_fetch_4 (PhysicsFS counts references with them):
//     only the game's thread uses PhysicsFS -- the audio thread plays from
//     memory, and songs are read on the game's thread (music.cpp).
//   - libgcc's conversions between double/float and 64-bit integers (its own
//     read their constants absolutely).
//
// Built with -fno-builtin, so these loops stay loops rather than becoming
// calls to themselves.
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <sys/time.h>
#include <chrono>
#include <memory>
#include <string>
#include <list>
#include <bits/stl_tree.h>
#include <bits/hashtable_policy.h>
#include "hv_sys.h"

[[noreturn]] static void fatal(const char *what)
{
	hv_log(what);
	hv_exit(1);
}

extern "C" {

/*
 *  errno, assert, exit, the reentrancy structure stdout lives in
 */

static int s_errno;
int *__errno(void) { return &s_errno; }

void __assert_func(const char *file, int line, const char *func, const char *expr)
{
	char buf[192];
	snprintf(buf, sizeof buf, "descent: assertion failed: %s (%s:%d, %s)", expr, file, line, func ? func : "");
	fatal(buf);
}

void abort(void) { fatal("descent: abort()"); }
void exit(int code) { hv_exit(code); }

// stdout is _impure_ptr->_stdout: there must be one, though nothing here
// reads it (printf goes to the console whatever FILE it names).
static struct _reent s_reent;
struct _reent *_impure_ptr = &s_reent;

/*
 *  stdio: the console
 */

// The game's formats: %d %i %u %x %X %c %s %p %f %%, the '-' '+' ' ' '#' '0'
// flags, a width and a precision (either may be '*'), and the hh/h/l/ll/z
// length modifiers.
int vsnprintf(char *out, size_t cap, const char *fmt, va_list ap)
{
	size_t n = 0;
	auto put = [&](char c) { if (n + 1 < cap) out[n] = c; ++n; };
	for (; *fmt; ++fmt)
	{
		if (*fmt != '%') { put(*fmt); continue; }
		++fmt;
		bool left = false, zero = false, plus = false, space = false, alt = false;
		for (;; ++fmt)
		{
			if (*fmt == '-') left = true;
			else if (*fmt == '0') zero = true;
			else if (*fmt == '+') plus = true;
			else if (*fmt == ' ') space = true;
			else if (*fmt == '#') alt = true;
			else break;
		}
		int width = 0, prec = -1;
		if (*fmt == '*') { width = va_arg(ap, int); if (width < 0) { left = true; width = -width; } ++fmt; }
		else while (isdigit((unsigned char)*fmt)) width = width * 10 + (*fmt++ - '0');
		if (*fmt == '.')
		{
			prec = 0;
			++fmt;
			if (*fmt == '*') { prec = va_arg(ap, int); ++fmt; }
			else while (isdigit((unsigned char)*fmt)) prec = prec * 10 + (*fmt++ - '0');
		}
		int lng = 0;
		while (*fmt == 'l' || *fmt == 'z' || *fmt == 'h' || *fmt == 'j' || *fmt == 't') { if (*fmt == 'l' || *fmt == 'j') ++lng; ++fmt; }
		char tmp[48];
		const char *s = tmp;
		size_t len = 0;
		const char conv = *fmt;
		if (conv == '%') { put('%'); continue; }
		if (conv == 'c') { tmp[0] = char(va_arg(ap, int)); len = 1; }
		else if (conv == 's')
		{
			s = va_arg(ap, const char *);
			if (!s) s = "(null)";
			len = strlen(s);
			if (prec >= 0 && size_t(prec) < len) len = size_t(prec);
		}
		else if (conv == 'd' || conv == 'i' || conv == 'u' || conv == 'x' || conv == 'X' || conv == 'p')
		{
			unsigned long long v;
			bool neg = false;
			if (conv == 'p') { v = uintptr_t(va_arg(ap, void *)); alt = true; }
			else if (conv == 'd' || conv == 'i')
			{
				const long long x = lng >= 2 ? va_arg(ap, long long) : lng ? va_arg(ap, long) : va_arg(ap, int);
				neg = x < 0;
				v = neg ? 0ull - (unsigned long long)x : (unsigned long long)x;
			}
			else
				v = lng >= 2 ? va_arg(ap, unsigned long long) : lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned);
			const unsigned base = (conv == 'x' || conv == 'X' || conv == 'p') ? 16 : 10;
			const char *digits = conv == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
			char rev[24];
			size_t k = 0;
			if (v || prec != 0)
				do { rev[k++] = digits[v % base]; v /= base; } while (v);
			if (neg) tmp[len++] = '-';
			else if (plus && (conv == 'd' || conv == 'i')) tmp[len++] = '+';
			else if (space && (conv == 'd' || conv == 'i')) tmp[len++] = ' ';
			if (alt && base == 16 && k) { tmp[len++] = '0'; tmp[len++] = conv == 'X' ? 'X' : 'x'; }
			for (int z = int(k); z < prec; ++z) tmp[len++] = '0';
			if (zero && !left && prec < 0) while (len + k < size_t(width)) tmp[len++] = '0';
			while (k) tmp[len++] = rev[--k];
		}
		else if (conv == 'f' || conv == 'F' || conv == 'g' || conv == 'e')
		{
			// fixed point, rounded half away from zero at the precision
			double v = va_arg(ap, double);
			if (prec < 0) prec = 6;
			if (prec > 9) prec = 9;
			if (v < 0) { tmp[len++] = '-'; v = -v; }
			else if (plus) tmp[len++] = '+';
			double scale = 1;
			for (int i = 0; i < prec; ++i) scale *= 10;
			unsigned long long fixed = (unsigned long long)(v * scale + 0.5);
			const unsigned long long ip = fixed / (unsigned long long)scale, fp = fixed % (unsigned long long)scale;
			char rev[24];
			size_t k = 0;
			unsigned long long w = ip;
			do { rev[k++] = char('0' + w % 10); w /= 10; } while (w);
			if (zero && !left) while (len + k + (prec ? prec + 1 : 0) < size_t(width)) tmp[len++] = '0';
			while (k) tmp[len++] = rev[--k];
			if (prec)
			{
				tmp[len++] = '.';
				unsigned long long d = (unsigned long long)scale / 10;
				for (int i = 0; i < prec; ++i, d /= 10) tmp[len++] = char('0' + (fp / (d ? d : 1)) % 10);
			}
		}
		else { put('%'); if (conv) put(conv); else break; continue; }
		if (!left) for (size_t i = len; i < size_t(width); ++i) put(' ');
		for (size_t i = 0; i < len; ++i) put(s[i]);
		if (left) for (size_t i = len; i < size_t(width); ++i) put(' ');
	}
	if (cap) out[n < cap ? n : cap - 1] = 0;
	return int(n);
}

int snprintf(char *out, size_t cap, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	const int n = vsnprintf(out, cap, fmt, ap);
	va_end(ap);
	return n;
}

int sprintf(char *out, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	const int n = vsnprintf(out, size_t(-1) / 2, fmt, ap);
	va_end(ap);
	return n;
}

// A line at a time to the console: what is printed is kept until its newline.
static char s_line[256];
static size_t s_line_len;

static void console_put(const char *s, size_t n)
{
	for (size_t i = 0; i < n; ++i)
	{
		if (s[i] == '\n' || s_line_len + 1 >= sizeof s_line)
		{
			s_line[s_line_len] = 0;
			if (s_line_len)
				hv_log(s_line);
			s_line_len = 0;
			if (s[i] == '\n')
				continue;
		}
		s_line[s_line_len++] = s[i];
	}
}

int vprintf(const char *fmt, va_list ap)
{
	char buf[512];
	const int n = vsnprintf(buf, sizeof buf, fmt, ap);
	console_put(buf, strlen(buf));
	return n;
}

int printf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	const int n = vprintf(fmt, ap);
	va_end(ap);
	return n;
}

int fprintf(FILE *, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	const int n = vprintf(fmt, ap);
	va_end(ap);
	return n;
}

// Files by stdio: libADLMIDI's adl_openFile, which the game does not use (a
// song reaches it in memory, hirav/music.cpp). No file opens.
FILE *fopen(const char *, const char *) { s_errno = ENOENT; return nullptr; }
int fclose(FILE *) { return 0; }
size_t fread(void *, size_t, size_t, FILE *) { return 0; }
int fseek(FILE *, long, int) { return -1; }
long ftell(FILE *) { return -1; }
int feof(FILE *) { return 1; }

int puts(const char *s) { console_put(s, strlen(s)); console_put("\n", 1); return 0; }
int fputs(const char *s, FILE *) { console_put(s, strlen(s)); return 0; }
int putchar(int c) { const char ch = char(c); console_put(&ch, 1); return c; }
int fflush(FILE *) { return 0; }
void setbuf(FILE *, char *) { }

/*
 *  <string.h>
 */

size_t strlen(const char *s) { const char *p = s; while (*p) ++p; return size_t(p - s); }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) { } return r; }
char *stpcpy(char *d, const char *s) { while ((*d = *s++)) ++d; return d; }
char *strncpy(char *d, const char *s, size_t n)
{
	size_t i = 0;
	for (; i < n && s[i]; ++i) d[i] = s[i];
	for (; i < n; ++i) d[i] = 0;
	return d;
}
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
char *strncat(char *d, const char *s, size_t n)
{
	char *p = d + strlen(d);
	while (n-- && *s) *p++ = *s++;
	*p = 0;
	return d;
}
int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b) { ++a; ++b; }
	return (unsigned char)*a - (unsigned char)*b;
}
int strncmp(const char *a, const char *b, size_t n)
{
	for (; n; --n, ++a, ++b)
	{
		if (*a != *b || !*a) return (unsigned char)*a - (unsigned char)*b;
	}
	return 0;
}
int tolower(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }
int toupper(int c) { return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c; }
int strcasecmp(const char *a, const char *b)
{
	while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { ++a; ++b; }
	return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}
int strncasecmp(const char *a, const char *b, size_t n)
{
	for (; n; --n, ++a, ++b)
	{
		const int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
		if (ca != cb || !ca) return ca - cb;
	}
	return 0;
}
char *strchr(const char *s, int c)
{
	for (;; ++s)
	{
		if (*s == char(c)) return const_cast<char *>(s);
		if (!*s) return nullptr;
	}
}
char *strrchr(const char *s, int c)
{
	const char *r = nullptr;
	for (;; ++s)
	{
		if (*s == char(c)) r = s;
		if (!*s) return const_cast<char *>(r);
	}
}
char *strstr(const char *h, const char *n)
{
	const size_t k = strlen(n);
	for (; *h; ++h)
		if (!strncmp(h, n, k)) return const_cast<char *>(h);
	return k ? nullptr : const_cast<char *>(h);
}
char *strtok(char *s, const char *delim)
{
	static char *next;
	if (!s) s = next;
	if (!s) return nullptr;
	while (*s && strchr(delim, *s)) ++s;
	if (!*s) { next = nullptr; return nullptr; }
	char *e = s;
	while (*e && !strchr(delim, *e)) ++e;
	if (*e) { *e = 0; next = e + 1; }
	else next = nullptr;
	return s;
}
char *strerror(int) { return const_cast<char *>("error"); }

/*
 *  <ctype.h>
 */

int isspace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isprint(int c) { return c >= 0x20 && c < 0x7f; }
int ispunct(int c) { return isprint(c) && !isalnum(c) && c != ' '; }

/*
 *  <stdlib.h>
 */

unsigned long strtoul(const char *s, char **end, int base)
{
	const char *p = s;
	while (isspace((unsigned char)*p)) ++p;
	bool neg = false;
	if (*p == '-' || *p == '+') neg = *p++ == '-';
	if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && isxdigit((unsigned char)p[2])) { p += 2; base = 16; }
	else if (base == 0) base = p[0] == '0' ? 8 : 10;
	unsigned long v = 0;
	const char *start = p;
	for (;; ++p)
	{
		const int c = (unsigned char)*p;
		const int d = isdigit(c) ? c - '0' : (c >= 'a' && c <= 'z') ? c - 'a' + 10 : (c >= 'A' && c <= 'Z') ? c - 'A' + 10 : 99;
		if (d >= base) break;
		v = v * unsigned(base) + unsigned(d);
	}
	if (end) *end = const_cast<char *>(p == start ? s : p);
	return neg ? 0ul - v : v;
}

long strtol(const char *s, char **end, int base) { return long(strtoul(s, end, base)); }
int atoi(const char *s) { return int(strtol(s, nullptr, 10)); }
long atol(const char *s) { return strtol(s, nullptr, 10); }

// Decimal, with a fraction and an exponent. Exact -- correctly rounded --
// whenever the digits fit 2^53 and the power of ten is within 10^+-22 (both
// then exact doubles, and one multiply or divide of exact values rounds
// once), which every number the game reads is.
double strtod(const char *s, char **end)
{
	const char *p = s;
	while (isspace((unsigned char)*p)) ++p;
	bool neg = false;
	if (*p == '-' || *p == '+') neg = *p++ == '-';
	uint64_t m = 0;
	int exp10 = 0, digits = 0;
	bool any = false;
	for (; isdigit((unsigned char)*p); ++p, any = true)
	{
		if (m < (1ull << 53) / 10) m = m * 10 + uint64_t(*p - '0');
		else ++exp10;
		++digits;
	}
	if (*p == '.')
	{
		++p;
		for (; isdigit((unsigned char)*p); ++p, any = true)
			if (m < (1ull << 53) / 10) { m = m * 10 + uint64_t(*p - '0'); --exp10; }
	}
	if (!any) { if (end) *end = const_cast<char *>(s); return 0; }
	if (*p == 'e' || *p == 'E')
	{
		const char *q = p + 1;
		bool eneg = false;
		if (*q == '-' || *q == '+') eneg = *q++ == '-';
		if (isdigit((unsigned char)*q))
		{
			int e = 0;
			for (; isdigit((unsigned char)*q); ++q) if (e < 1000) e = e * 10 + (*q - '0');
			exp10 += eneg ? -e : e;
			p = q;
		}
	}
	if (end) *end = const_cast<char *>(p);
	double v = double(m);
	double ten = 1;
	int e = exp10 < 0 ? -exp10 : exp10;
	if (e <= 22)
	{
		for (int i = 0; i < e; ++i) ten *= 10;
		v = exp10 < 0 ? v / ten : v * ten;
	}
	else
	{
		for (; e > 0; --e) v = exp10 < 0 ? v / 10 : v * 10;
	}
	return neg ? -v : v;
}

double atof(const char *s) { return strtod(s, nullptr); }

div_t div(int n, int d) { return div_t{n / d, n % d}; }

/*
 *  sscanf: %d %i %u %x %s %c and literal characters; whitespace in the format
 *  skips any whitespace
 */
int vsscanf(const char *str, const char *fmt, va_list ap)
{
	int got = 0;
	const char *s = str;
	for (; *fmt; ++fmt)
	{
		if (isspace((unsigned char)*fmt)) { while (isspace((unsigned char)*s)) ++s; continue; }
		if (*fmt != '%') { if (*s != *fmt) break; ++s; continue; }
		++fmt;
		int width = 0;
		while (isdigit((unsigned char)*fmt)) width = width * 10 + (*fmt++ - '0');
		while (*fmt == 'h' || *fmt == 'l') ++fmt;
		const char conv = *fmt;
		if (conv == '%') { if (*s != '%') break; ++s; continue; }
		if (conv == 'c') { if (!*s) break; *va_arg(ap, char *) = *s++; ++got; continue; }
		while (isspace((unsigned char)*s)) ++s;
		if (!*s) break;
		if (conv == 's')
		{
			char *d = va_arg(ap, char *);
			int n = 0;
			while (*s && !isspace((unsigned char)*s) && (!width || n < width)) d[n++] = *s++;
			d[n] = 0;
			++got;
			continue;
		}
		char *e;
		const int base = conv == 'x' ? 16 : conv == 'i' ? 0 : 10;
		const unsigned long v = strtoul(s, &e, base);
		if (e == s) break;
		s = e;
		if (conv == 'u' || conv == 'x') *va_arg(ap, unsigned *) = unsigned(v);
		else *va_arg(ap, int *) = int(v);
		++got;
	}
	return got;
}

int sscanf(const char *str, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	const int n = vsscanf(str, fmt, ap);
	va_end(ap);
	return n;
}

/*
 *  files the game names by path rather than through PhysicsFS
 */
int close(int fd) { return hv_close(fd); }
int remove(const char *path) { return hv_unlink(path); }
int rename(const char *from, const char *to) { return hv_rename(from, to); }

/*
 *  <math.h> is umath's (umath/: musl's, in every program).
 */

/*
 *  <time.h>: the wall clock (hirav/sys.cpp's, local time; 0 if it is not set)
 */
time_t time(time_t *t)
{
	const time_t v = time_t(hv_time_local());
	if (t) *t = v;
	return v;
}

int gettimeofday(struct timeval *tv, void *)
{
	const uint64_t us = hv_time_us();
	tv->tv_sec = time_t(us / 1000000u);
	tv->tv_usec = suseconds_t(us % 1000000u);
	return 0;
}

static struct tm s_tm;

struct tm *gmtime_r(const time_t *t, struct tm *r)
{
	// days to civil (Howard Hinnant's algorithm)
	long long secs = (long long)*t;
	long long days = secs / 86400, rem = secs % 86400;
	if (rem < 0) { rem += 86400; --days; }
	r->tm_hour = int(rem / 3600);
	r->tm_min = int(rem / 60 % 60);
	r->tm_sec = int(rem % 60);
	r->tm_wday = int((days % 7 + 11) % 7);	// 1970-01-01 was a Thursday
	const long long z = days + 719468;
	const long long era = (z >= 0 ? z : z - 146096) / 146097;
	const unsigned doe = unsigned(z - era * 146097);
	const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const unsigned mp = (5 * doy + 2) / 153;
	const unsigned d = doy - (153 * mp + 2) / 5 + 1;
	const unsigned m = mp < 10 ? mp + 3 : mp - 9;
	const long long y = (long long)yoe + era * 400 + (m <= 2);
	r->tm_mday = int(d);
	r->tm_mon = int(m - 1);
	r->tm_year = int(y - 1900);
	static const int before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
	r->tm_yday = before[m - 1] + int(d) - 1 + (leap && m > 2);
	r->tm_isdst = 0;
	return r;
}

struct tm *gmtime(const time_t *t) { return gmtime_r(t, &s_tm); }
// the clock is local time already
struct tm *localtime(const time_t *t) { return gmtime_r(t, &s_tm); }
struct tm *localtime_r(const time_t *t, struct tm *r) { return gmtime_r(t, r); }

static const char *const s_days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *const s_months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

char *asctime(const struct tm *t)
{
	static char buf[32];
	snprintf(buf, sizeof buf, "%s %s %2d %02d:%02d:%02d %d\n", s_days[t->tm_wday % 7], s_months[t->tm_mon % 12],
	         t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec, t->tm_year + 1900);
	return buf;
}

// %Y %m %d %H %M %S %y %b %a %j %%; anything else as itself
size_t strftime(char *out, size_t cap, const char *fmt, const struct tm *t)
{
	size_t n = 0;
	auto put = [&](const char *s) { for (; *s; ++s) { if (n + 1 >= cap) return; out[n++] = *s; } };
	for (; *fmt; ++fmt)
	{
		char buf[16];
		if (*fmt != '%' || !fmt[1]) { buf[0] = *fmt; buf[1] = 0; put(buf); continue; }
		switch (*++fmt)
		{
			case 'Y': snprintf(buf, sizeof buf, "%d", t->tm_year + 1900); break;
			case 'y': snprintf(buf, sizeof buf, "%02d", t->tm_year % 100); break;
			case 'm': snprintf(buf, sizeof buf, "%02d", t->tm_mon + 1); break;
			case 'd': snprintf(buf, sizeof buf, "%02d", t->tm_mday); break;
			case 'H': snprintf(buf, sizeof buf, "%02d", t->tm_hour); break;
			case 'M': snprintf(buf, sizeof buf, "%02d", t->tm_min); break;
			case 'S': snprintf(buf, sizeof buf, "%02d", t->tm_sec); break;
			case 'j': snprintf(buf, sizeof buf, "%03d", t->tm_yday + 1); break;
			case 'b': snprintf(buf, sizeof buf, "%s", s_months[t->tm_mon % 12]); break;
			case 'a': snprintf(buf, sizeof buf, "%s", s_days[t->tm_wday % 7]); break;
			case '%': snprintf(buf, sizeof buf, "%%"); break;
			default: snprintf(buf, sizeof buf, "%%%c", *fmt); break;
		}
		put(buf);
	}
	if (cap) out[n] = 0;
	return n;
}

/*
 *  double/float <-> 64-bit integer, libgcc's names: libgcc's own read their
 *  constants by absolute address, which hvlink refuses. Bit for bit what the
 *  hardware's rules give: truncation toward zero one way, round to nearest
 *  (ties to even) the other.
 */
static uint64_t dbits(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static double dfrom(uint64_t u) { double d; memcpy(&d, &u, 8); return d; }
static float ffrom(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

unsigned long long __fixunsdfdi(double x)
{
	const uint64_t u = dbits(x);
	if (u >> 63) return 0;				// negative (or -0)
	const int e = int(u >> 52 & 0x7ff) - 1075;	// value = m * 2^e
	const uint64_t m = (u & 0xfffffffffffffull) | 1ull << 52;
	if (int(u >> 52 & 0x7ff) == 0) return 0;	// zero, subnormal
	if (e >= 12) return ~0ull;			// at least 2^64 (and inf, NaN)
	return e >= 0 ? m << e : e > -64 ? m >> -e : 0;
}

long long __fixdfdi(double x)
{
	const uint64_t u = dbits(x);
	const unsigned long long a = __fixunsdfdi(dfrom(u & ~(1ull << 63)));
	if (u >> 63)
		return a > (1ull << 63) ? (long long)(1ull << 63) : (long long)(0ull - a);
	return a > (1ull << 63) - 1 ? (long long)((1ull << 63) - 1) : (long long)a;
}

// v (not 0) to `bits` significant bits, rounded to nearest, ties to even:
// the significand (with its leading 1) and the exponent of its lowest bit
static uint64_t round_to(uint64_t v, int bits, int *exp)
{
	const int top = 63 - __builtin_clzll(v);	// v's highest set bit
	int shift = top - (bits - 1);
	if (shift <= 0) { *exp = 0; return v; }
	const uint64_t half = 1ull << (shift - 1), rest = v & ((1ull << shift) - 1);
	uint64_t m = v >> shift;
	if (rest > half || (rest == half && (m & 1)))
	{
		++m;
		if (m >> bits) { m >>= 1; ++shift; }	// carried into a new bit
	}
	*exp = shift;
	return m;
}

double __floatundidf(unsigned long long v)
{
	if (!v) return 0;
	int e;
	const uint64_t m = round_to(v, 53, &e);
	const int top = 63 - __builtin_clzll(m) + e;	// the value's exponent
	return dfrom(uint64_t(top + 1023) << 52 | ((m << (52 - (63 - __builtin_clzll(m)))) & 0xfffffffffffffull));
}

double __floatdidf(long long v)
{
	if (v >= 0) return __floatundidf((unsigned long long)v);
	return -__floatundidf(0ull - (unsigned long long)v);
}

float __floatdisf(long long v)
{
	if (!v) return 0;
	const bool neg = v < 0;
	const uint64_t a = neg ? 0ull - (uint64_t)v : (uint64_t)v;
	int e;
	const uint64_t m = round_to(a, 24, &e);
	const int mtop = 63 - __builtin_clzll(m);
	const int top = mtop + e;
	const uint32_t bits = uint32_t(top + 127) << 23 | (uint32_t(m << (23 - mtop)) & 0x7fffffu);
	return ffrom(bits | (neg ? 0x80000000u : 0u));
}

/*
 *  the reference counts PhysicsFS keeps with __sync: the game's thread only
 */
unsigned __sync_add_and_fetch_4(volatile void *p, unsigned v)
{
	volatile unsigned *const q = static_cast<volatile unsigned *>(p);
	const unsigned r = *q + v;
	*q = r;
	return r;
}
unsigned __sync_sub_and_fetch_4(volatile void *p, unsigned v) { return __sync_add_and_fetch_4(p, 0u - v); }

}  // extern "C"

/*
 *  libstdc++'s out-of-line parts
 */
namespace std {

[[noreturn]] void __throw_bad_alloc() { fatal("descent: out of memory"); }
[[noreturn]] void __throw_bad_array_new_length() { fatal("descent: out of memory (array length)"); }
[[noreturn]] void __throw_bad_cast() { fatal("descent: bad cast"); }
[[noreturn]] void __throw_length_error(const char *s) { fatal(s); }
[[noreturn]] void __throw_logic_error(const char *s) { fatal(s); }
[[noreturn]] void __throw_out_of_range(const char *s) { fatal(s); }
[[noreturn]] void __throw_out_of_range_fmt(const char *s, ...) { fatal(s); }
[[noreturn]] void __throw_invalid_argument(const char *s) { fatal(s); }
[[noreturn]] void __throw_bad_function_call() { fatal("descent: bad function call"); }

// std::list's node links (libADLMIDI's lists), out of line in libstdc++
namespace __detail {
void _List_node_base::_M_hook(_List_node_base *const position) noexcept
{
	_M_next = position;
	_M_prev = position->_M_prev;
	position->_M_prev->_M_next = this;
	position->_M_prev = this;
}
void _List_node_base::_M_unhook() noexcept
{
	_List_node_base *const next = _M_next, *const prev = _M_prev;
	prev->_M_next = next;
	next->_M_prev = prev;
}
}

// basic_string<char>'s members, which libstdc++ keeps out of line
template class basic_string<char>;

// make_shared's deleter check, without RTTI: the tag is the one object
bool _Sp_make_shared_tag::_S_eq(const type_info &ti) noexcept { return &ti == &_S_ti(); }

namespace chrono {
inline namespace _V2 {
steady_clock::time_point steady_clock::now() noexcept
{
	return time_point(duration(static_cast<rep>(hv_time_us()) * 1000));
}
}
}

/*
 *  The red-black tree under std::map: rebalancing after an insert or before
 *  an erase, and the in-order steps, as libstdc++'s tree.cc does them (the
 *  textbook algorithm on its node layout: the header's parent is the root,
 *  its left the leftmost node, its right the rightmost).
 */
static _Rb_tree_node_base *local_increment(_Rb_tree_node_base *x) noexcept
{
	if (x->_M_right)
	{
		x = x->_M_right;
		while (x->_M_left) x = x->_M_left;
	}
	else
	{
		_Rb_tree_node_base *y = x->_M_parent;
		while (x == y->_M_right) { x = y; y = y->_M_parent; }
		if (x->_M_right != y) x = y;
	}
	return x;
}

static _Rb_tree_node_base *local_decrement(_Rb_tree_node_base *x) noexcept
{
	if (x->_M_color == _S_red && x->_M_parent->_M_parent == x)
		x = x->_M_right;
	else if (x->_M_left)
	{
		_Rb_tree_node_base *y = x->_M_left;
		while (y->_M_right) y = y->_M_right;
		x = y;
	}
	else
	{
		_Rb_tree_node_base *y = x->_M_parent;
		while (x == y->_M_left) { x = y; y = y->_M_parent; }
		x = y;
	}
	return x;
}

_Rb_tree_node_base *_Rb_tree_increment(_Rb_tree_node_base *x) noexcept { return local_increment(x); }
const _Rb_tree_node_base *_Rb_tree_increment(const _Rb_tree_node_base *x) noexcept { return local_increment(const_cast<_Rb_tree_node_base *>(x)); }
_Rb_tree_node_base *_Rb_tree_decrement(_Rb_tree_node_base *x) noexcept { return local_decrement(x); }
const _Rb_tree_node_base *_Rb_tree_decrement(const _Rb_tree_node_base *x) noexcept { return local_decrement(const_cast<_Rb_tree_node_base *>(x)); }

static void rotate_left(_Rb_tree_node_base *x, _Rb_tree_node_base *&root)
{
	_Rb_tree_node_base *const y = x->_M_right;
	x->_M_right = y->_M_left;
	if (y->_M_left) y->_M_left->_M_parent = x;
	y->_M_parent = x->_M_parent;
	if (x == root) root = y;
	else if (x == x->_M_parent->_M_left) x->_M_parent->_M_left = y;
	else x->_M_parent->_M_right = y;
	y->_M_left = x;
	x->_M_parent = y;
}

static void rotate_right(_Rb_tree_node_base *x, _Rb_tree_node_base *&root)
{
	_Rb_tree_node_base *const y = x->_M_left;
	x->_M_left = y->_M_right;
	if (y->_M_right) y->_M_right->_M_parent = x;
	y->_M_parent = x->_M_parent;
	if (x == root) root = y;
	else if (x == x->_M_parent->_M_right) x->_M_parent->_M_right = y;
	else x->_M_parent->_M_left = y;
	y->_M_right = x;
	x->_M_parent = y;
}

void _Rb_tree_insert_and_rebalance(const bool insert_left, _Rb_tree_node_base *x, _Rb_tree_node_base *p,
                                   _Rb_tree_node_base &header) noexcept
{
	_Rb_tree_node_base *&root = header._M_parent;
	x->_M_parent = p;
	x->_M_left = nullptr;
	x->_M_right = nullptr;
	x->_M_color = _S_red;
	if (insert_left)
	{
		p->_M_left = x;			// also the leftmost when p is the header
		if (p == &header)
		{
			header._M_parent = x;
			header._M_right = x;
		}
		else if (p == header._M_left)
			header._M_left = x;
	}
	else
	{
		p->_M_right = x;
		if (p == header._M_right)
			header._M_right = x;
	}
	while (x != root && x->_M_parent->_M_color == _S_red)
	{
		_Rb_tree_node_base *const xpp = x->_M_parent->_M_parent;
		if (x->_M_parent == xpp->_M_left)
		{
			_Rb_tree_node_base *const y = xpp->_M_right;
			if (y && y->_M_color == _S_red)
			{
				x->_M_parent->_M_color = _S_black;
				y->_M_color = _S_black;
				xpp->_M_color = _S_red;
				x = xpp;
			}
			else
			{
				if (x == x->_M_parent->_M_right)
				{
					x = x->_M_parent;
					rotate_left(x, root);
				}
				x->_M_parent->_M_color = _S_black;
				xpp->_M_color = _S_red;
				rotate_right(xpp, root);
			}
		}
		else
		{
			_Rb_tree_node_base *const y = xpp->_M_left;
			if (y && y->_M_color == _S_red)
			{
				x->_M_parent->_M_color = _S_black;
				y->_M_color = _S_black;
				xpp->_M_color = _S_red;
				x = xpp;
			}
			else
			{
				if (x == x->_M_parent->_M_left)
				{
					x = x->_M_parent;
					rotate_right(x, root);
				}
				x->_M_parent->_M_color = _S_black;
				xpp->_M_color = _S_red;
				rotate_left(xpp, root);
			}
		}
	}
	root->_M_color = _S_black;
}

_Rb_tree_node_base *_Rb_tree_rebalance_for_erase(_Rb_tree_node_base *const z, _Rb_tree_node_base &header) noexcept
{
	_Rb_tree_node_base *&root = header._M_parent;
	_Rb_tree_node_base *&leftmost = header._M_left;
	_Rb_tree_node_base *&rightmost = header._M_right;
	_Rb_tree_node_base *y = z;
	_Rb_tree_node_base *x = nullptr;
	_Rb_tree_node_base *x_parent = nullptr;

	if (!y->_M_left)
		x = y->_M_right;		// z has at most one child: x may be null
	else if (!y->_M_right)
		x = y->_M_left;			// z has exactly one child: x is it
	else
	{
		y = y->_M_right;		// z has two children: y its successor
		while (y->_M_left) y = y->_M_left;
		x = y->_M_right;
	}
	if (y != z)
	{
		// relink y in place of z; y is z's successor
		z->_M_left->_M_parent = y;
		y->_M_left = z->_M_left;
		if (y != z->_M_right)
		{
			x_parent = y->_M_parent;
			if (x) x->_M_parent = y->_M_parent;
			y->_M_parent->_M_left = x;
			y->_M_right = z->_M_right;
			z->_M_right->_M_parent = y;
		}
		else
			x_parent = y;
		if (root == z) root = y;
		else if (z->_M_parent->_M_left == z) z->_M_parent->_M_left = y;
		else z->_M_parent->_M_right = y;
		y->_M_parent = z->_M_parent;
		std::swap(y->_M_color, z->_M_color);
		y = z;				// y now points to the node actually removed
	}
	else
	{
		x_parent = y->_M_parent;
		if (x) x->_M_parent = y->_M_parent;
		if (root == z) root = x;
		else if (z->_M_parent->_M_left == z) z->_M_parent->_M_left = x;
		else z->_M_parent->_M_right = x;
		if (leftmost == z)
		{
			if (!z->_M_right)		// z->_M_left must be null too
				leftmost = z->_M_parent;
			else
				leftmost = _Rb_tree_node_base::_S_minimum(x);
		}
		if (rightmost == z)
		{
			if (!z->_M_left)		// z->_M_right must be null too
				rightmost = z->_M_parent;
			else
				rightmost = _Rb_tree_node_base::_S_maximum(x);
		}
	}
	if (y->_M_color != _S_red)
	{
		while (x != root && (!x || x->_M_color == _S_black))
		{
			if (x == x_parent->_M_left)
			{
				_Rb_tree_node_base *w = x_parent->_M_right;
				if (w->_M_color == _S_red)
				{
					w->_M_color = _S_black;
					x_parent->_M_color = _S_red;
					rotate_left(x_parent, root);
					w = x_parent->_M_right;
				}
				if ((!w->_M_left || w->_M_left->_M_color == _S_black) &&
				    (!w->_M_right || w->_M_right->_M_color == _S_black))
				{
					w->_M_color = _S_red;
					x = x_parent;
					x_parent = x_parent->_M_parent;
				}
				else
				{
					if (!w->_M_right || w->_M_right->_M_color == _S_black)
					{
						w->_M_left->_M_color = _S_black;
						w->_M_color = _S_red;
						rotate_right(w, root);
						w = x_parent->_M_right;
					}
					w->_M_color = x_parent->_M_color;
					x_parent->_M_color = _S_black;
					if (w->_M_right) w->_M_right->_M_color = _S_black;
					rotate_left(x_parent, root);
					break;
				}
			}
			else
			{
				_Rb_tree_node_base *w = x_parent->_M_left;
				if (w->_M_color == _S_red)
				{
					w->_M_color = _S_black;
					x_parent->_M_color = _S_red;
					rotate_right(x_parent, root);
					w = x_parent->_M_left;
				}
				if ((!w->_M_right || w->_M_right->_M_color == _S_black) &&
				    (!w->_M_left || w->_M_left->_M_color == _S_black))
				{
					w->_M_color = _S_red;
					x = x_parent;
					x_parent = x_parent->_M_parent;
				}
				else
				{
					if (!w->_M_left || w->_M_left->_M_color == _S_black)
					{
						w->_M_right->_M_color = _S_black;
						w->_M_color = _S_red;
						rotate_left(w, root);
						w = x_parent->_M_left;
					}
					w->_M_color = x_parent->_M_color;
					x_parent->_M_color = _S_black;
					if (w->_M_left) w->_M_left->_M_color = _S_black;
					rotate_right(x_parent, root);
					break;
				}
			}
		}
		if (x) x->_M_color = _S_black;
	}
	return y;
}

/*
 *  The hash table under std::unordered_map: its bucket counts grow through
 *  primes, keeping the load factor at most max_load_factor.
 */
namespace __detail {

static size_t next_prime(size_t n)
{
	if (n < 2) return 2;
	for (;; ++n)
	{
		bool prime = true;
		for (size_t d = 2; d * d <= n; ++d)
			if (n % d == 0) { prime = false; break; }
		if (prime) return n;
	}
}

size_t _Prime_rehash_policy::_M_next_bkt(size_t n) const
{
	const size_t r = next_prime(n);
	_M_next_resize = size_t(double(r) * double(_M_max_load_factor));
	return r;
}

pair<bool, size_t> _Prime_rehash_policy::_M_need_rehash(size_t n_bkt, size_t n_elt, size_t n_ins) const
{
	if (n_elt + n_ins > _M_next_resize)
	{
		double min_bkts = double(n_elt + n_ins > (_M_next_resize ? 0 : 11) ? n_elt + n_ins : 11) / double(_M_max_load_factor);
		if (min_bkts >= double(n_bkt))
		{
			const size_t grow = n_bkt * _S_growth_factor;
			const size_t want = size_t(min_bkts) + 1;
			return {true, _M_next_bkt(want > grow ? want : grow)};
		}
		_M_next_resize = size_t(double(n_bkt) * double(_M_max_load_factor));
		return {false, 0};
	}
	return {false, 0};
}

}  // namespace __detail

}  // namespace std
