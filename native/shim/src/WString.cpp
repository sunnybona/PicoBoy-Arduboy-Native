// WString.cpp — 精简 String 实现
#include <Arduino.h>
#include <WString.h>
#include <stdio.h>

String::String(const char *cstr) : buf(NULL), len(0), cap(0)
{
    setFrom(cstr ? cstr : "", (unsigned)strlen(cstr ? cstr : ""));
}

String::String(const String &str) : buf(NULL), len(0), cap(0)
{
    setFrom(str.buf, str.len);
}

String::String(char c) : buf(NULL), len(0), cap(0)
{
    char t[2] = { c, 0 };
    setFrom(t, 1);
}

String::String(unsigned char v, unsigned char base)
{
    char t[16];
    snprintf(t, sizeof(t), base == 10 ? "%u" : "%x", (unsigned)v);
    buf = NULL; len = 0; cap = 0;
    setFrom(t, (unsigned)strlen(t));
}

String::String(int v, unsigned char base)
{
    char t[24];
    snprintf(t, sizeof(t), base == 10 ? "%d" : "%x", v);
    buf = NULL; len = 0; cap = 0;
    setFrom(t, (unsigned)strlen(t));
}

String::String(unsigned int v, unsigned char base)
{
    char t[24];
    snprintf(t, sizeof(t), base == 10 ? "%u" : "%x", v);
    buf = NULL; len = 0; cap = 0;
    setFrom(t, (unsigned)strlen(t));
}

String::String(long v, unsigned char base)
{
    char t[32];
    snprintf(t, sizeof(t), base == 10 ? "%ld" : "%lx", v);
    buf = NULL; len = 0; cap = 0;
    setFrom(t, (unsigned)strlen(t));
}

String::String(unsigned long v, unsigned char base)
{
    char t[32];
    snprintf(t, sizeof(t), base == 10 ? "%lu" : "%lx", v);
    buf = NULL; len = 0; cap = 0;
    setFrom(t, (unsigned)strlen(t));
}

String::String(float v, unsigned char decimals)
{
    char t[32];
    snprintf(t, sizeof(t), "%.*f", (int)decimals, (double)v);
    buf = NULL; len = 0; cap = 0;
    setFrom(t, (unsigned)strlen(t));
}

String::String(double v, unsigned char decimals)
{
    char t[32];
    snprintf(t, sizeof(t), "%.*f", (int)decimals, v);
    buf = NULL; len = 0; cap = 0;
    setFrom(t, (unsigned)strlen(t));
}

String::~String() { if (buf) free(buf); }

void String::ensure(unsigned int need)
{
    if (need + 1 <= cap) return;
    unsigned int nc = cap ? cap : 8;
    while (nc < need + 1) nc <<= 1;
    char *nb = (char *)realloc(buf, nc);
    if (!nb) return;
    buf = nb;
    cap = nc;
}

void String::setFrom(const char *cstr, unsigned int n)
{
    ensure(n);
    if (!buf) return;
    if (n) memmove(buf, cstr, n);
    buf[n] = 0;
    len = n;
}

void String::reserve(unsigned int size) { ensure(size); }

String &String::operator=(const String &rhs)
{
    if (this != &rhs) setFrom(rhs.buf, rhs.len);
    return *this;
}

String &String::operator=(const char *cstr)
{
    setFrom(cstr ? cstr : "", (unsigned)strlen(cstr ? cstr : ""));
    return *this;
}

String &String::operator=(char c)
{
    char t[2] = { c, 0 };
    setFrom(t, 1);
    return *this;
}

bool String::concat(const char *cstr)
{
    if (!cstr) return false;
    unsigned int n = (unsigned)strlen(cstr);
    ensure(len + n);
    if (!buf) return false;
    memmove(buf + len, cstr, n);
    len += n;
    buf[len] = 0;
    return true;
}

bool String::concat(char c)
{
    ensure(len + 1);
    if (!buf) return false;
    buf[len++] = c;
    buf[len] = 0;
    return true;
}

char String::operator[](unsigned int index) const
{
    if (index >= len) return 0;
    return buf[index];
}

char &String::operator[](unsigned int index)
{
    static char dummy = 0;
    if (index >= len) return dummy;
    return buf[index];
}

void String::setCharAt(unsigned int index, char c)
{
    if (index < len) buf[index] = c;
}

int String::indexOf(char ch, unsigned int from) const
{
    if (from >= len) return -1;
    const char *p = strchr(buf + from, ch);
    return p ? (int)(p - buf) : -1;
}

String String::substring(unsigned int begin, unsigned int end) const
{
    if (begin > len) begin = len;
    if (end > len) end = len;
    if (begin >= end) return String();
    String s;
    s.setFrom(buf + begin, end - begin);
    return s;
}

void String::replace(char find, char rep)
{
    for (unsigned i = 0; i < len; i++) if (buf[i] == find) buf[i] = rep;
}

void String::replace(const String &find, const String &rep)
{
    if (!find.len) return;
    String out;
    unsigned i = 0;
    while (i < len) {
        if (i + find.len <= len && memcmp(buf + i, find.buf, find.len) == 0) {
            out.concat(rep);
            i += find.len;
        } else {
            out.concat(buf[i]);
            i++;
        }
    }
    *this = out;
}

void String::remove(unsigned int index) { if (index < len) { len = index; buf[len] = 0; } }

void String::remove(unsigned int index, unsigned int count)
{
    if (index >= len) return;
    if (index + count > len) count = len - index;
    memmove(buf + index, buf + index + count, len - index - count);
    len -= count;
    buf[len] = 0;
}

void String::toLowerCase()
{
    for (unsigned i = 0; i < len; i++) if (buf[i] >= 'A' && buf[i] <= 'Z') buf[i] += 32;
}

void String::toUpperCase()
{
    for (unsigned i = 0; i < len; i++) if (buf[i] >= 'a' && buf[i] <= 'z') buf[i] -= 32;
}

void String::trim()
{
    unsigned b = 0, e = len;
    while (b < e && (buf[b] == ' ' || buf[b] == '\t' || buf[b] == '\r' || buf[b] == '\n')) b++;
    while (e > b && (buf[e - 1] == ' ' || buf[e - 1] == '\t' || buf[e - 1] == '\r' || buf[e - 1] == '\n')) e--;
    if (b == 0 && e == len) return;
    memmove(buf, buf + b, e - b);
    len = e - b;
    buf[len] = 0;
}

String operator+(const String &lhs, const String &rhs) { String s(lhs); s.concat(rhs); return s; }
String operator+(const String &lhs, const char *rhs) { String s(lhs); s.concat(rhs); return s; }
String operator+(const char *lhs, const String &rhs) { String s(lhs); s.concat(rhs); return s; }
String operator+(const String &lhs, char rhs) { String s(lhs); s.concat(rhs); return s; }
String operator+(const String &lhs, int rhs) { String s(lhs); s.concat(String(rhs)); return s; }
String operator+(const String &lhs, unsigned int rhs) { String s(lhs); s.concat(String(rhs)); return s; }
String operator+(const String &lhs, long rhs) { String s(lhs); s.concat(String(rhs)); return s; }
String operator+(const String &lhs, unsigned long rhs) { String s(lhs); s.concat(String(rhs)); return s; }
String operator+(const String &lhs, float rhs) { String s(lhs); s.concat(String(rhs)); return s; }
String operator+(const String &lhs, double rhs) { String s(lhs); s.concat(String(rhs)); return s; }
