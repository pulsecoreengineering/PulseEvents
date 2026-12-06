// Stand-in for the Adafruit SSD1306 library, for running the display examples
// on the host. Drawing calls do nothing; the text printed since the last
// clearDisplay() is the frame's content. It counts the frames sent with
// display(), and the example runner prints the last one at the end.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <string>
#define SSD1306_SWITCHCAPVCC 2
#define SSD1306_BLACK 0
#define SSD1306_WHITE 1

class Adafruit_SSD1306 : public Print {
    std::string shown_;
    static Adafruit_SSD1306*& instance_() { static Adafruit_SSD1306* p = nullptr; return p; }
    static void dump_() {
        Adafruit_SSD1306& d = *instance_();
        std::string t = d.shown_;
        for (char& ch : t) if (ch == '\n') ch = '|';
        Serial.print("OLED: [");
        Serial.print(t.c_str());
        Serial.print("]  frames: ");
        Serial.println(d.frames);
    }
public:
    unsigned frames = 0;
    Adafruit_SSD1306(uint8_t, uint8_t, TwoWire*, int8_t) { instance_() = this; mockEndHook() = dump_; }
    bool begin(uint8_t, uint8_t) { return true; }
    void clearDisplay() { buf.clear(); }
    void setTextSize(uint8_t) {}
    void setTextColor(uint16_t) {}
    void setCursor(int16_t, int16_t) { if (!buf.empty()) buf += "\n"; }   // separates the texts
    void drawRect(int16_t, int16_t, int16_t, int16_t, uint16_t) {}
    void fillRect(int16_t, int16_t, int16_t, int16_t, uint16_t) {}
    void drawFastHLine(int16_t, int16_t, int16_t, uint16_t) {}
    void display() { frames++; shown_ = buf; }
};
