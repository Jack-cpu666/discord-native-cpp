#include "../src/discord_app/qr_code.hpp"
#include <cstdio>
#include <iostream>
#include <string>

int main() {
    std::string url = "https://discord.com/ra/dQw4w9WgXcQ1234567890abcdefghijklmnopqrstuv";
    auto qr = discord::EncodeQrCode(url);
    if (qr.size <= 0) {
        std::cerr << "EncodeQrCode failed!\n";
        return 1;
    }
    std::cout << "SIZE=" << qr.size << "\n";
    for (int r = 0; r < qr.size; ++r) {
        for (int c = 0; c < qr.size; ++c) {
            std::cout << (qr.Get(r, c) ? '#' : '.');
        }
        std::cout << "\n";
    }
    return 0;
}
