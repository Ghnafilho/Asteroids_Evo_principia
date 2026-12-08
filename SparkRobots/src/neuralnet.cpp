#include "neuralnet.hpp"
#include <cmath>
#include "rng.hpp"

// limiar de ativação de cada saída (girar pode exigir ativação mais forte)
static inline float out_threshold(const NetLayout& L, int o) {
    return (o == 2 || o == 3) ? L.rot_threshold : 0.0f;
}

void net_forward(const NetLayout& L, const std::vector<double>& g,
                 const SensorArray& in, NetState& st, InputArray& press)
{
    st.in = in;
    const int I = L.inputs;

    if (L.hidden <= 0) {
        // perceptron: soma ponderada comparada a um limiar (últimos 4 genes)
        const int gs = (int)g.size();
        for (int o = 0; o < NET_OUTPUTS; o++) {
            float sum = 0;
            for (int i = 0; i < I; i++) sum += in[i] * (float)g[i + o * I];
            st.out[o] = sum - (float)g[gs - NET_OUTPUTS + o];
            press[o]  = st.out[o] > out_threshold(L, o);
        }
        return;
    }

    const int H = L.hidden < NET_MAX_HIDDEN ? L.hidden : NET_MAX_HIDDEN;
    // camada oculta: cada neurônio tem I pesos + 1 bias
    for (int h = 0; h < H; h++) {
        const double* w = &g[h * (I + 1)];
        float sum = (float)w[I];
        for (int i = 0; i < I; i++) sum += in[i] * (float)w[i];
        st.hid[h] = std::tanh(sum);
    }
    // saída: cada neurônio tem H pesos + 1 bias
    const int base = H * (I + 1);
    for (int o = 0; o < NET_OUTPUTS; o++) {
        const double* w = &g[base + o * (H + 1)];
        float sum = (float)w[H];
        for (int h = 0; h < H; h++) sum += st.hid[h] * (float)w[h];
        st.out[o] = std::tanh(sum);
        press[o]  = st.out[o] > out_threshold(L, o);
    }
}

double net_weight(const NetLayout& L, const std::vector<double>& g, int layer, int i, int j)
{
    const int I = L.inputs;
    if (L.hidden <= 0) return g[i + j * I];
    if (layer == 0)    return g[j * (I + 1) + i];
    const int base = L.hidden * (I + 1);
    return g[base + j * (L.hidden + 1) + i];
}

std::vector<double> net_random_genome(const NetLayout& L)
{
    std::vector<double> g(L.genome_size());
    for (auto& x : g) x = rand_double(-1, 1);
    if (L.hidden > 0) {
        const double k = 1.0 / std::sqrt((double)L.hidden + 1);
        for (size_t i = (size_t)L.hidden * (L.inputs + 1); i < g.size(); i++) g[i] *= k;
    }
    return g;
}
