#include "logger.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <numeric>
#include <format>

namespace fs = std::filesystem;
using namespace std;

GenStats compute_stats(int gen, const vector<float>& scores, double alive_end_avg) {
    GenStats s;
    s.gen = gen;
    s.alive_end_avg = alive_end_avg;
    if (scores.empty()) return s;
    vector<float> v = scores;
    sort(v.begin(), v.end());
    s.worst  = v.front();
    s.best   = v.back();
    s.avg    = accumulate(v.begin(), v.end(), 0.0) / v.size();
    s.median = v.size() % 2 ? v[v.size()/2] : 0.5 * (v[v.size()/2 - 1] + v[v.size()/2]);
    double var = 0;
    for (float x : v) var += (x - s.avg) * (x - s.avg);
    s.stddev = sqrt(var / v.size());
    return s;
}

static void write_config(ostream& o, const Config& c) {
    const OperatorParams& p = c.ops;
    o << "bot_count="          << c.bot_count       << "\n"
      << "asteroid_count="     << c.asteroid_count  << "\n"
      << "world_count="        << c.world_count     << "\n"
      << "gen_duration="       << c.gen_duration    << "\n"
      << "world_size="         << c.world_width << "x" << c.world_height << "\n"
      << "mode="               << fitness_name(c.fitness) << "\n"
      << "genocide_interval="  << c.genocide_interval << "\n"
      << "crossover="          << crossover_name(p.crossover) << "\n"
      << "mutation="           << mutation_name(p.mutation)   << "\n"
      << "expected_mut_genes=" << p.expected_mut_genes << "\n"
      << "blx_alpha="          << p.blx_alpha    << "\n"
      << "sbx_eta="            << p.sbx_eta      << "\n"
      << "poly_eta="           << p.poly_eta     << "\n"
      << "poly_scale="         << p.poly_scale   << "\n"
      << "gauss_sigma="        << p.gauss_sigma  << "\n"
      << "cauchy_gamma="       << p.cauchy_gamma << "\n"
      << "original_strength="  << p.original_strength << "\n"
      << "tournament_k="       << c.tournament_k    << "\n"
      << "extra_elites="       << c.extra_elites    << "\n"
      << "ma_window="          << c.ma_window       << "\n"
      << "stagnation_patience=" << c.stagnation_patience << "\n"
      << "hidden_neurons="     << c.hidden_neurons  << "\n";
}

void EvoLogger::open(const Config& cfg, const NetLayout& layout) {
    close();
    time_t now = time(nullptr);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "run_%Y%m%d_%H%M%S", localtime(&now));
    dir = fs::path("logs") / stamp;
    // evita sobrescrever duas execuções no mesmo segundo
    for (int i = 2; fs::exists(dir); i++) dir = fs::path("logs") / format("{}_{}", stamp, i);
    error_code ec;
    fs::create_directories(dir, ec);

    cfg_file.open(dir / "config.txt");
    cfg_file << "# SparkRobots - parametros iniciais\n";
    mode = cfg.fitness;
    write_config(cfg_file, cfg);
    cfg_file << "inputs=" << layout.inputs << "\ngenome_size=" << layout.genome_size() << "\n\n# mudancas durante a execucao\n";
    cfg_file.flush();

    csv.open(dir / "generations.csv");
    csv << "gen,avg,median,best,worst,std,champion_est,champion_reeval,champion_evals,diversity,cataclysm,genocide,alive_end_avg,"
           "mode,crossover,mutation,mut_genes,k,hidden,bots,asteroids,worlds,secs\n";
    csv.flush();

    if (cfg.log_bots) {
        bots.open(dir / "bots.csv");
        bots << "gen,bot,score\n";
    }

    last_cfg  = cfg;
    best_ever = -1e300;
    gens_logged = 0;
    t0 = chrono::steady_clock::now();
}

void EvoLogger::close() {
    if (csv.is_open()) csv.close();
    if (cfg_file.is_open()) cfg_file.close();
    if (bots.is_open()) bots.close();
    // execução sem nenhuma geração completa (ex.: reiniciada logo em seguida): não deixa pasta vazia
    if (!dir.empty() && gens_logged == 0) {
        error_code ec;
        fs::remove_all(dir, ec);
    }
    dir.clear();
}

void EvoLogger::log_generation(const GenStats& s, const Config& c, const NetLayout& L) {
    if (!csv.is_open()) return;
    double secs = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    std::string reeval = std::isnan(s.champion_reeval) ? std::string("") : format("{:.3f}", s.champion_reeval);
    csv << format("{},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{},{},{:.5f},{},{},{:.2f},{},{},{},{:.3f},{},{},{},{},{},{:.2f}\n",
                  s.gen, s.avg, s.median, s.best, s.worst, s.stddev, s.champion_ma, reeval, s.champion_evals,
                  s.diversity, s.cataclysm ? 1 : 0, s.genocide ? 1 : 0,
                  s.alive_end_avg, fitness_name(c.fitness), crossover_name(c.ops.crossover), mutation_name(c.ops.mutation),
                  c.ops.expected_mut_genes, c.tournament_k, L.hidden, c.bot_count, c.asteroid_count,
                  c.world_count, secs);
    csv.flush();
    gens_logged++;
}

void EvoLogger::log_bots(int gen, const vector<float>& scores) {
    if (!bots.is_open()) return;
    for (size_t i = 0; i < scores.size(); i++) bots << gen << "," << i << "," << scores[i] << "\n";
    bots.flush();
}

static bool same(const char* a, const char* b) { return std::string(a) == b; }
template<class T> static bool same(T a, T b) { return a == b; }

void EvoLogger::log_config_changes(int gen, const Config& c) {
    if (!cfg_file.is_open()) return;
    auto chk = [&](const char* name, auto oldv, auto newv) {
        if (!same(oldv, newv)) cfg_file << "gen " << gen << ": " << name << " " << oldv << " -> " << newv << "\n";
    };
    chk("bot_count",         last_cfg.bot_count,         c.bot_count);
    chk("asteroid_count",    last_cfg.asteroid_count,    c.asteroid_count);
    chk("world_count",       last_cfg.world_count,       c.world_count);
    chk("gen_duration",      last_cfg.gen_duration,      c.gen_duration);
    chk("crossover",          crossover_name(last_cfg.ops.crossover), crossover_name(c.ops.crossover));
    chk("mutation",           mutation_name(last_cfg.ops.mutation),   mutation_name(c.ops.mutation));
    chk("expected_mut_genes", last_cfg.ops.expected_mut_genes, c.ops.expected_mut_genes);
    chk("blx_alpha",          last_cfg.ops.blx_alpha,          c.ops.blx_alpha);
    chk("sbx_eta",            last_cfg.ops.sbx_eta,            c.ops.sbx_eta);
    chk("poly_eta",           last_cfg.ops.poly_eta,           c.ops.poly_eta);
    chk("poly_scale",         last_cfg.ops.poly_scale,         c.ops.poly_scale);
    chk("gauss_sigma",        last_cfg.ops.gauss_sigma,        c.ops.gauss_sigma);
    chk("cauchy_gamma",       last_cfg.ops.cauchy_gamma,       c.ops.cauchy_gamma);
    chk("original_strength",  last_cfg.ops.original_strength,  c.ops.original_strength);
    chk("tournament_k",       last_cfg.tournament_k,           c.tournament_k);
    chk("extra_elites",       last_cfg.extra_elites,           c.extra_elites);
    chk("ma_window",          last_cfg.ma_window,              c.ma_window);
    chk("stagnation_patience", last_cfg.stagnation_patience,   c.stagnation_patience);
    chk("genocide_interval",  last_cfg.genocide_interval,      c.genocide_interval);
    cfg_file.flush();
    last_cfg = c;
}

bool EvoLogger::save_best(const vector<double>& g, const NetLayout& L, double score, int gen, bool force) {
    if (dir.empty()) return false;
    if (!force && score <= best_ever) return false;
    best_ever = max(best_ever, score);
    ofstream f(dir / "best_genome.txt");
    f << "# generation=" << gen << " score=" << score
      << " hidden=" << L.hidden << " genome_size=" << g.size()
      << " inputs=" << L.inputs << " mode=" << fitness_key(mode) << "\n";
    for (size_t i = 0; i < g.size(); i++) f << format("{:.9g}", g[i]) << (i + 1 < g.size() ? " " : "\n");
    return true;
}
