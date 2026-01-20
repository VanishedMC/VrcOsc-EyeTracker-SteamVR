#pragma once
#include <cstdint>

struct SharedState {
    volatile uint32_t seq;
    float x, y, z;
};
