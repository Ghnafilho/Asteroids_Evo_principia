#ifndef RNG_H
#define RNG_H

#include <cstdint>

// Gerador aleatório central (std::mt19937, um por thread).
void   rng_seed(uint64_t seed);                 // semeia o gerador da thread atual
int    rand_int(int min, int max);              // inteiro em [min, max] (inclusivo)
double rand_double(double min, double max);     // real em [min, max)
double rand_normal(double mean = 0.0, double stddev = 1.0);

// compatibilidade com o código antigo
double get_random_double(double min, double max);
float  get_random_float(float min, float max);

#endif
