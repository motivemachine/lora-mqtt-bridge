#pragma once
#include <stdint.h>
#include <stddef.h>
#include <algorithm>
using std::max;
#define F(x) x
constexpr int LOW=0,HIGH=1,OUTPUT=1,INPUT_PULLUP=2,A0=18,A2=20,A3=21;
static uint32_t clock_ms=0;
static int pins[64]={};
inline uint32_t millis() { return clock_ms; }
inline void pinMode(int,int) {}
inline int digitalRead(int) { return HIGH; }
inline void digitalWrite(int pin,int value) { pins[pin]=value; }
struct SerialMock {
 void begin(int) {}
 template<class T> void print(T) {}
 template<class T> void println(T) {}
};
static SerialMock Serial;
