#pragma once
#include <stdint.h>
#include <sstream>
#include <string>
#define LOW 0
#define HIGH 1
#define INPUT 0
#define OUTPUT 1
#define HEX 16
#define F(x) x
void digitalWrite(uint8_t,uint8_t);
void pinMode(uint8_t,uint8_t);
int digitalRead(uint8_t);
void delayMicroseconds(unsigned);
void delay(unsigned long);
struct SerialStub {
 std::ostringstream log;
 void begin(unsigned long) {} int available(){return 0;} int read(){return -1;}
 template<class V> void print(V v) {log << v;}
 void print(uint8_t v,int base){if(base==HEX) log << std::hex << (int)v << std::dec; else log << (int)v;}
 template<class V> void println(V v) {print(v);log << '\n';}
 void println(){log << '\n';}
};
extern SerialStub Serial;
