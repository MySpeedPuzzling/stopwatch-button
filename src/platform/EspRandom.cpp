#include "EspRandom.h"

#include <bootloader_random.h>
#include <esp_random.h>

void EspRandom::begin() {
    bootloader_random_enable();
    esp_fill_random(state_.data(), sizeof(state_));
    bootloader_random_disable();
    state_[0] |= 1;  // the generator below must not start with all zeros
}

uint32_t EspRandom::next() {
    // xoshiro128++ (public domain, Blackman and Vigna)
    const auto rotl = [](uint32_t x, int k) { return (x << k) | (x >> (32 - k)); };
    const uint32_t result = rotl(state_[0] + state_[3], 7) + state_[0];
    const uint32_t t = state_[1] << 9;
    state_[2] ^= state_[0];
    state_[3] ^= state_[1];
    state_[1] ^= state_[2];
    state_[0] ^= state_[3];
    state_[2] ^= t;
    state_[3] = rotl(state_[3], 11);
    return result ^ esp_random();
}
