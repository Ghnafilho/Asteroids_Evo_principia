#include "operators.hpp"
#include "rng.hpp"
#include <cmath>
#include <algorithm>
#include <numbers>

using namespace std;

const char* crossover_name(CrossoverType t) {
    switch (t) {
        case CrossoverType::Arithmetic:     return "Arithmetic";
        case CrossoverType::WeightedRandom: return "Weighted random";
        case CrossoverType::BLX:            return "BLX-alpha";
        case CrossoverType::SBX:            return "SBX";
        case CrossoverType::Uniform:        return "Uniform";
        default:                            return "?";
    }
}
const char* crossover_desc(CrossoverType t) {
    switch (t) {
        case CrossoverType::Arithmetic:     return "Child is the mean of both parents";
        case CrossoverType::WeightedRandom: return "u*p1 + (1-u)*p2, one random u per child";
        case CrossoverType::BLX:            return "Uniform in the parents' range, widened by alpha";
        case CrossoverType::SBX:            return "Simulated binary, spread controlled by eta";
        case CrossoverType::Uniform:        return "Each gene copied from a random parent";
        default:                            return "";
    }
}
const char* mutation_name(MutationType t) {
    switch (t) {
        case MutationType::Original:   return "Original";
        case MutationType::Polynomial: return "Polynomial";
        case MutationType::Gaussian:   return "Gaussian";
        case MutationType::Cauchy:     return "Cauchy";
        default:                       return "?";
    }
}
const char* mutation_desc(MutationType t) {
    switch (t) {
        case MutationType::Original:   return "+/-(U(0,m)*gene + U(0,m)), proportional to the gene";
        case MutationType::Polynomial: return "Bounded step, concentrated near zero by eta";
        case MutationType::Gaussian:   return "Normal step with deviation sigma";
        case MutationType::Cauchy:     return "Heavy tails: mostly small, sometimes huge";
        default:                       return "";
    }
}

double crossover_gene_sample(double a, double b, const OperatorParams& p) {
    switch (p.crossover) {
        case CrossoverType::Arithmetic:
            return 0.5 * (a + b);
        case CrossoverType::WeightedRandom: {
            double u = rand_double(0, 1);
            return u * a + (1 - u) * b;
        }
        case CrossoverType::BLX: {
            double lo = min(a, b), hi = max(a, b), d = hi - lo;
            return rand_double(lo - p.blx_alpha * d, hi + p.blx_alpha * d);
        }
        case CrossoverType::SBX: {
            double u = rand_double(0, 1);
            double beta = u <= 0.5 ? pow(2 * u, 1.0 / (p.sbx_eta + 1))
                                   : pow(1.0 / (2 * (1 - u) + 1e-12), 1.0 / (p.sbx_eta + 1));
            // dos dois filhos possíveis, escolhe um ao acaso
            return rand_int(0, 1) ? 0.5 * ((1 + beta) * a + (1 - beta) * b)
                                  : 0.5 * ((1 - beta) * a + (1 + beta) * b);
        }
        case CrossoverType::Uniform:
            return rand_int(0, 1) ? a : b;
        default:
            return a;
    }
}

vector<double> crossover(const vector<double>& a, const vector<double>& b, const OperatorParams& p) {
    vector<double> c(a.size());
    if (p.crossover == CrossoverType::WeightedRandom) {
        double u = rand_double(0, 1);   // um único u para o filho inteiro
        for (size_t i = 0; i < a.size(); i++) c[i] = u * a[i] + (1 - u) * b[i];
        return c;
    }
    for (size_t i = 0; i < a.size(); i++) c[i] = crossover_gene_sample(a[i], b[i], p);
    return c;
}

double mutation_step_sample(double gene, const OperatorParams& p) {
    switch (p.mutation) {
        case MutationType::Original: {
            double m = p.original_strength;
            double step = rand_double(0, m) * gene + rand_double(0, m);
            return rand_int(0, 1) ? -step : step;
        }
        case MutationType::Polynomial: {
            // versão sem limites do operador de Deb: delta em [-1, 1], escalado
            double u = rand_double(0, 1);
            double d = u < 0.5 ? pow(2 * u, 1.0 / (p.poly_eta + 1)) - 1
                               : 1 - pow(2 * (1 - u), 1.0 / (p.poly_eta + 1));
            return d * p.poly_scale;
        }
        case MutationType::Gaussian:
            return rand_normal(0, p.gauss_sigma);
        case MutationType::Cauchy: {
            double u = rand_double(0.0005, 0.9995);   // evita tan(±pi/2)
            return p.cauchy_gamma * tan(std::numbers::pi * (u - 0.5));
        }
        default:
            return 0;
    }
}

int mutate(vector<double>& g, const OperatorParams& p) {
    if (g.empty()) return 0;
    double prob = clamp(p.expected_mut_genes / g.size(), 0.0, 1.0);
    int n = 0;
    for (double& x : g) {
        if (rand_double(0, 1) < prob) { x += mutation_step_sample(x, p); n++; }
    }
    return n;
}
