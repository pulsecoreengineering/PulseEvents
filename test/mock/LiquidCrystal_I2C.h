// Stand-in for the "LiquidCrystal I2C" library, for running the display
// examples on the host. It keeps what is on the screen and counts the lines
// drawn (setCursor calls); the example runner prints both at the end.
#pragma once
#include <Arduino.h>
#include <string>

class LiquidCrystal_I2C : public Print {
    uint8_t cols_, rows_, col_ = 0, row_ = 0;
    std::string screen_[4];
    void put_() {
        for (char ch : buf) {
            if (row_ < rows_ && col_ < cols_) screen_[row_][col_] = ch;
            col_++;
        }
        buf.clear();
    }
    static LiquidCrystal_I2C*& instance_() { static LiquidCrystal_I2C* p = nullptr; return p; }
    static void dump_() {
        LiquidCrystal_I2C& l = *instance_();
        Serial.print("LCD: [");
        for (uint8_t r = 0; r < l.rows_; r++) { if (r) Serial.print("|"); Serial.print(l.screen_[r].c_str()); }
        Serial.print("]  lines drawn: ");
        Serial.println(l.linesDrawn);
    }
public:
    unsigned linesDrawn = 0;
    LiquidCrystal_I2C(uint8_t, uint8_t cols, uint8_t rows) : cols_(cols), rows_(rows > 4 ? 4 : rows) {
        clear();
        instance_() = this;
        mockEndHook() = dump_;
    }
    void init() {}
    void begin() {}
    void backlight() {}
    void clear() { for (uint8_t r = 0; r < rows_; r++) screen_[r] = std::string(cols_, ' '); col_ = row_ = 0; }
    void setCursor(uint8_t col, uint8_t row) { col_ = col; row_ = row; linesDrawn++; }
    template <class... A> size_t print(A... a) { Print::print(a...); put_(); return 0; }
};
