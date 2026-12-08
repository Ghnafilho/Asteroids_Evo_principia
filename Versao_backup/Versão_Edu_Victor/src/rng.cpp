#include "rng.hpp"
#include <random>
#include <thread>
#include <utility>

namespace {
    std::mt19937& engine() {
        thread_local std::mt19937 eng(
            std::random_device{}() ^ (unsigned)std::hash<std::thread::id>{}(std::this_thread::get_id()));
        return eng;
    }
}

void rng_seed(uint64_t seed) {
    engine().seed((std::mt19937::result_type)(seed ^ (seed >> 32)));
}

int rand_int(int min, int max) {
    if (max < min) std::swap(min, max);
    return std::uniform_int_distribution<int>(min, max)(engine());
}

double rand_double(double min, double max) {
    if (max < min) std::swap(min, max);
    if (max == min) return min;
    return std::uniform_real_distribution<double>(min, max)(engine());
}

double rand_normal(double mean, double stddev) {
    return std::normal_distribution<double>(mean, stddev)(engine());
}

double get_random_double(double min, double max) { return rand_double(min, max); }
float  get_random_float(float min, float max)   { return (float)rand_double(min, max); }
