#ifndef OPERATORS_H
#define OPERATORS_H

#include <vector>

// Operadores genéticos selecionáveis na interface.
enum class CrossoverType { Arithmetic, WeightedRandom, BLX, SBX, Uniform, COUNT };
enum class MutationType  { Original, Polynomial, Gaussian, Cauchy, COUNT };

// Parâmetros de todos os operadores (cada um usa só os seus).
struct OperatorParams {
    CrossoverType crossover = CrossoverType::Arithmetic;
    MutationType  mutation  = MutationType::Original;
    double expected_mut_genes = 16.5;  // genes mutados por filho, em média (p = valor / N)
    double blx_alpha   = 0.5;
    double sbx_eta     = 15.0;
    double poly_eta    = 20.0;
    double poly_scale  = 1.0;          // amplitude máxima do passo polinomial
    double gauss_sigma = 0.2;
    double cauchy_gamma = 0.1;
    double original_strength = 0.25;   // mutação original: ±(U(0,m)·gene + U(0,m))
};

const char* crossover_name(CrossoverType t);
const char* crossover_desc(CrossoverType t);
const char* mutation_name(MutationType t);
const char* mutation_desc(MutationType t);

// filho a partir de dois pais
std::vector<double> crossover(const std::vector<double>& a, const std::vector<double>& b, const OperatorParams& p);
// muta cada gene com probabilidade expected_mut_genes / N; retorna quantos mudaram
int mutate(std::vector<double>& g, const OperatorParams& p);

// amostras isoladas (usadas nas prévias da interface)
double crossover_gene_sample(double a, double b, const OperatorParams& p);
double mutation_step_sample(double gene, const OperatorParams& p);

#endif
