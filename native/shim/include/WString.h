// WString.h — 精简 String 类（Arduboy 游戏里只用到少量操作）
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

class String
{
  public:
    String(const char *cstr = "");
    String(const String &str);
    String(char c);
    String(unsigned char, unsigned char base = 10);
    String(int, unsigned char base = 10);
    String(unsigned int, unsigned char base = 10);
    String(long, unsigned char base = 10);
    String(unsigned long, unsigned char base = 10);
    String(float, unsigned char decimalPlaces = 2);
    String(double, unsigned char decimalPlaces = 2);
    ~String();

    unsigned int length() const { return len; }
    const char *c_str() const { return buf; }
    char *begin() { return buf; }
    char *end() { return buf + len; }
    void reserve(unsigned int size);
    bool reserve_if_needed() { return true; }

    String &operator=(const String &rhs);
    String &operator=(const char *cstr);
    String &operator=(char c);

    bool concat(const String &s) { return concat(s.buf); }
    bool concat(const char *cstr);
    bool concat(char c);
    String &operator+=(const String &rhs) { concat(rhs); return *this; }
    String &operator+=(const char *cstr) { concat(cstr); return *this; }
    String &operator+=(char c) { concat(c); return *this; }

    int compareTo(const String &s) const { return strcmp(buf, s.buf); }
    bool equals(const String &s) const { return strcmp(buf, s.buf) == 0; }
    bool equals(const char *cstr) const { return strcmp(buf, cstr ? cstr : "") == 0; }
    bool operator==(const String &rhs) const { return equals(rhs); }
    bool operator==(const char *cstr) const { return equals(cstr); }
    bool operator!=(const String &rhs) const { return !equals(rhs); }
    bool operator!=(const char *cstr) const { return !equals(cstr); }

    char operator[](unsigned int index) const;
    char &operator[](unsigned int index);
    char charAt(unsigned int index) const { return (*this)[index]; }
    void setCharAt(unsigned int index, char c);

    String &append(const String &s) { concat(s); return *this; }
    String &append(char c) { concat(c); return *this; }

    int indexOf(char ch) const { const char *p = strchr(buf, ch); return p ? (int)(p - buf) : -1; }
    int indexOf(const char *s) const { const char *p = strstr(buf, s); return p ? (int)(p - buf) : -1; }
    int indexOf(const String &s) const { return indexOf(s.buf); }
    int indexOf(char ch, unsigned int from) const;
    int lastIndexOf(char ch) const { const char *p = strrchr(buf, ch); return p ? (int)(p - buf) : -1; }

    String substring(unsigned int begin) const { return substring(begin, len); }
    String substring(unsigned int begin, unsigned int end) const;
    void replace(char find, char replace);
    void replace(const String &find, const String &replace);
    void remove(unsigned int index);
    void remove(unsigned int index, unsigned int count);
    void toLowerCase();
    void toUpperCase();
    void trim();

    long toInt() const { return atol(buf); }
    float toFloat() const { return (float)atof(buf); }
    double toDouble() const { return atof(buf); }

    operator const char *() const { return buf; }

  private:
    char *buf;
    unsigned int len;
    unsigned int cap;
    void ensure(unsigned int need);
    void setFrom(const char *cstr, unsigned int n);
};

String operator+(const String &lhs, const String &rhs);
String operator+(const String &lhs, const char *rhs);
String operator+(const char *lhs, const String &rhs);
String operator+(const String &lhs, char rhs);
String operator+(const String &lhs, int rhs);
String operator+(const String &lhs, unsigned int rhs);
String operator+(const String &lhs, long rhs);
String operator+(const String &lhs, unsigned long rhs);
String operator+(const String &lhs, float rhs);
String operator+(const String &lhs, double rhs);
