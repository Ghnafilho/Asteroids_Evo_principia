#ifndef NEURALNET_H
#define NEURALNET_H

#include <array>
#include <vector>

// entradas: velocidade, alinhamento, 5 raios (+ 2 sensores de objetivo nos modos com objetivo)
constexpr int NET_BASE_INPUTS = 7;
constexpr int NET_MAX_INPUTS  = 9;
constexpr int NET_OUTPUTS     = 4;   // trás, frente, direita, esquerda
constexpr int NET_MAX_HIDDEN  = 16;

using SensorArray = std::array<float, NET_MAX_INPUTS>;
using InputArray  = std::array<bool, NET_OUTPUTS>;

// Topologia da rede.
//  hidden == 0 -> perceptron original: inputs x 4 pesos + 4 limiares
//  hidden  > 0 -> MLP inputs -> H (tanh, com bias) -> 4 (aperta se saída > limiar)
struct NetLayout {
    int   hidden = 0;
    int   inputs = NET_BASE_INPUTS;   // 7 ou 9 (modos com objetivo)
    float rot_threshold = 0.0f;       // saídas de girar (2 e 3) só ativam acima disto (0.3 no modo meta própria)
    int genome_size() const {
        if (hidden <= 0) return inputs * NET_OUTPUTS + NET_OUTPUTS;
        return (inputs + 1) * hidden + (hidden + 1) * NET_OUTPUTS;
    }
};

// Ativações do último tick (usadas pelo visualizador da rede).
struct NetState {
    SensorArray in{};
    std::array<float, NET_MAX_HIDDEN> hid{};
    std::array<float, NET_OUTPUTS> out{};
};

// Executa a rede sem alocar memória.
void net_forward(const NetLayout& layout, const std::vector<double>& genome,
                 const SensorArray& in, NetState& state, InputArray& press);

// Genoma aleatório. Pesos em U(-1, 1); na MLP, os pesos da camada de saída são
// divididos por sqrt(H + 1) para a soma não saturar o tanh conforme H cresce.
std::vector<double> net_random_genome(const NetLayout& layout);

// Peso da ligação para o visualizador.
//  perceptron: layer 0 = entrada i -> saída j
//  MLP:        layer 0 = entrada i -> oculto j ; layer 1 = oculto i -> saída j
double net_weight(const NetLayout& layout, const std::vector<double>& genome, int layer, int i, int j);

#endif
