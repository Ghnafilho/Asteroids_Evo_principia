#include "persistence.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <format>

namespace fs = std::filesystem;
using namespace std;

static const char* MAGIC = "SPARKROBOTS_SAVE";
static const int VERSION = 1;
// limites contra arquivos estragados: evitam pedir memória absurda em assign/resize
static const size_t MAX_POP = 100000, MAX_LIST = 10000000;

string save_path(FitnessMode m) {
    return (fs::path("saves") / format("population_{}.txt", fitness_key(m))).string();
}

template<class T>
static void write_list(ostream& o, const char* name, const vector<T>& v) {
    o << name << " " << v.size();
    for (auto& x : v) o << " " << x;
    o << "\n";
}

bool save_population(const string& path, const SaveData& d) {
    error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        ofstream o(tmp);
        if (!o) return false;
        o << MAGIC << " " << VERSION << "\n"
          << "mode " << fitness_key(d.mode) << "\n"
          << "generation " << d.generation << "\n"
          << "hidden " << d.layout.hidden << "\n"
          << "inputs " << d.layout.inputs << "\n"
          << "bot_count " << d.bot_count << "\n"
          << "asteroid_count " << d.asteroid_count << "\n"
          << "world_count " << d.world_count << "\n"
          << "gen_duration " << d.gen_duration << "\n"
          << "genocide_interval " << d.genocide_interval << "\n"
          << "stagnation_patience " << d.stagnation_patience << "\n";
        const size_t G = d.pop.empty() ? 0 : d.pop[0].genes.size();
        o << "population " << d.pop.size() << " " << G << "\n";
        // por indivíduo: papel, 1ª avaliação descartada, histórico, genes
        for (auto& ind : d.pop) {
            o << ind.role << " " << (ind.first_dropped ? 1 : 0) << " " << ind.history.size();
            for (float h : ind.history) o << " " << format("{:.9g}", h);
            for (double g : ind.genes)  o << " " << format("{:.17g}", g);
            o << "\n";
        }
        write_list(o, "hist_avg", d.hist_avg);
        write_list(o, "hist_best", d.hist_best);
        write_list(o, "hist_champ", d.hist_champ);
        write_list(o, "cataclysm_gens", d.cataclysm_gens);
        write_list(o, "genocide_gens", d.genocide_gens);
        o << "end\n";
        if (!o) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        // Windows antigo: rename não sobrescreve
        fs::remove(p, ec);
        fs::rename(tmp, p, ec);
    }
    return !ec;
}

template<class T>
static bool read_list(istream& in, const char* name, vector<T>& v) {
    string key; size_t n;
    if (!(in >> key >> n) || key != name || n > MAX_LIST) return false;
    v.resize(n);
    for (auto& x : v) if (!(in >> x)) return false;
    return true;
}

template<class T>
static bool read_field(istream& in, const char* name, T& v) {
    string key;
    return (in >> key >> v) && key == name;
}

// lê o cabeçalho até a linha "population"; deixa o stream no início dos indivíduos
static bool read_header(istream& in, SaveData& d, size_t& P, string& error) {
    string magic, mode;
    int version = 0;
    if (!(in >> magic >> version) || magic != MAGIC || version != VERSION) { error = "unknown save format"; return false; }
    if (!read_field(in, "mode", mode)) { error = "corrupted save"; return false; }
    bool found = false;
    for (int m = 0; m < (int)FitnessMode::COUNT; m++)
        if (mode == fitness_key((FitnessMode)m)) { d.mode = (FitnessMode)m; found = true; }
    if (!found) { error = "unknown mode in save"; return false; }

    bool ok = read_field(in, "generation", d.generation)
           && read_field(in, "hidden", d.layout.hidden)
           && read_field(in, "inputs", d.layout.inputs)
           && read_field(in, "bot_count", d.bot_count)
           && read_field(in, "asteroid_count", d.asteroid_count)
           && read_field(in, "world_count", d.world_count)
           && read_field(in, "gen_duration", d.gen_duration)
           && read_field(in, "genocide_interval", d.genocide_interval)
           && read_field(in, "stagnation_patience", d.stagnation_patience);
    if (!ok) { error = "corrupted save"; return false; }
    d.layout.rot_threshold = mode_rot_threshold(d.mode);
    if (d.layout.inputs != mode_inputs(d.mode) || d.layout.hidden < 0 || d.layout.hidden > NET_MAX_HIDDEN) {
        error = "save topology does not match its mode"; return false;
    }

    string key; size_t G = 0;
    if (!(in >> key >> P >> G) || key != "population" || (int)G != d.layout.genome_size()) {
        error = "save genome size does not match the network"; return false;
    }
    if (P > MAX_POP) { error = "corrupted save"; return false; }
    return true;
}

static bool load_population_impl(const string& path, SaveData& d, string& error) {
    ifstream in(path);
    if (!in) { error = "no save"; return false; }
    size_t P = 0;
    if (!read_header(in, d, P, error)) return false;
    const size_t G = d.layout.genome_size();
    string key;
    d.pop.assign(P, Individual{});
    for (auto& ind : d.pop) {
        int fd; size_t nh;
        if (!(in >> ind.role >> fd >> nh) || nh > MAX_LIST) { error = "corrupted save"; return false; }
        ind.first_dropped = fd != 0;
        ind.history.resize(nh);
        for (auto& h : ind.history) if (!(in >> h)) { error = "corrupted save"; return false; }
        ind.genes.resize(G);
        for (auto& g : ind.genes) if (!(in >> g)) { error = "corrupted save"; return false; }
    }
    bool ok = read_list(in, "hist_avg", d.hist_avg) && read_list(in, "hist_best", d.hist_best)
      && read_list(in, "hist_champ", d.hist_champ) && read_list(in, "cataclysm_gens", d.cataclysm_gens)
      && read_list(in, "genocide_gens", d.genocide_gens);
    if (!ok || !(in >> key) || key != "end") { error = "corrupted save"; return false; }
    return true;
}

bool load_population(const string& path, SaveData& d, string& error) {
    try { return load_population_impl(path, d, error); }
    catch (...) { error = "corrupted save"; return false; }
}

SaveInfo read_save_info(const string& path) {
    SaveInfo info;
    SaveData d;
    string err;
    size_t P = 0;
    ifstream in(path);
    // só o cabeçalho: não precisa ler genes nem históricos
    if (!in) return info;
    try { if (!read_header(in, d, P, err)) return info; }
    catch (...) { return info; }
    info.exists = true;
    info.generation = d.generation;
    info.bot_count = (int)P;
    info.genome_size = d.layout.genome_size();
    return info;
}

static bool load_best_genome_impl(const string& path, FitnessMode mode, NetLayout& layout, vector<double>& genome, string& err) {
    ifstream f(path);
    string header;
    if (!f || !getline(f, header) || header.rfind("#", 0) != 0) { err = "not a best_genome.txt"; return false; }
    int hidden = -1, size = -1, inputs = 7;   // arquivos antigos (sem inputs=) são de 7 entradas
    istringstream hs(header);
    string tok;
    while (hs >> tok) {
        auto eq = tok.find('=');
        if (eq == string::npos) continue;
        string k = tok.substr(0, eq), v = tok.substr(eq + 1);
        if (k == "hidden") hidden = stoi(v);
        else if (k == "genome_size") size = stoi(v);
        else if (k == "inputs") inputs = stoi(v);
    }
    if (inputs != mode_inputs(mode)) {
        err = format("genome has {} inputs, this mode needs {}", inputs, mode_inputs(mode));
        return false;
    }
    if (hidden < 0 || hidden > NET_MAX_HIDDEN) { err = "invalid hidden size"; return false; }
    NetLayout L{ hidden, mode_inputs(mode), mode_rot_threshold(mode) };
    vector<double> g;
    double x;
    while (f >> x && g.size() <= (size_t)L.genome_size()) g.push_back(x);
    if ((int)g.size() != L.genome_size() || (size >= 0 && size != (int)g.size())) { err = "genome size mismatch"; return false; }
    layout = L;
    genome = std::move(g);
    return true;
}

bool load_best_genome(const string& path, FitnessMode mode, NetLayout& layout, vector<double>& genome, string& err) {
    try { return load_best_genome_impl(path, mode, layout, genome, err); }
    catch (...) { err = "invalid file"; return false; }
}

vector<double> saved_champion(const SaveData& d) {
    for (auto& ind : d.pop) if (ind.role == ROLE_CHAMPION) return ind.genes;
    return {};
}
