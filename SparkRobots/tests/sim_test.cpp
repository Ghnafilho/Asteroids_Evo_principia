// Teste sem janela da lógica dos modos (pontuação, sensores, genocídio, save, sandbox).
// Compilar a partir de SparkRobots/tests (ver README).
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <climits>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "config.hpp"
#include "world.hpp"
#include "evolution.hpp"
#include "persistence.hpp"
#include "rng.hpp"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static std::vector<Texture2D> tex(3);

static NetLayout layout_for(FitnessMode m, int hidden) { return { hidden, mode_inputs(m), mode_rot_threshold(m) }; }

static Config cfg_for(FitnessMode m, int bots = 4, int asteroids = 0) {
    Config c;
    apply_mode_defaults(c, m);
    c.bot_count = bots;
    c.asteroid_count = asteroids;
    return c;
}

static void test_layouts() {
    CHECK(layout_for(FitnessMode::Exploration, 0).genome_size() == 32, "explore perceptron must stay 32 genes");
    CHECK(layout_for(FitnessMode::Speed, 4).genome_size() == 8 * 4 + 5 * 4, "speed MLP size");
    CHECK(layout_for(FitnessMode::Corners, 0).genome_size() == 40, "corners perceptron 9x4+4");
    CHECK(layout_for(FitnessMode::OwnGoal, 6).genome_size() == 10 * 6 + 7 * 4, "owngoal MLP 9-6-4");
}

static void test_rotation_threshold() {
    // perceptron: saída o = sum(in_i * g[i + o*I]) - g[limiar]; só a entrada 0 vale 1
    for (FitnessMode m : { FitnessMode::Corners, FitnessMode::OwnGoal }) {
        NetLayout L = layout_for(m, 0);
        std::vector<double> g(L.genome_size(), 0.0);
        for (int o = 0; o < 4; o++) g[0 + o * L.inputs] = 0.2;   // todas as saídas = 0.2
        SensorArray in{}; in[0] = 1;
        NetState st; InputArray press;
        net_forward(L, g, in, st, press);
        bool own = m == FitnessMode::OwnGoal;
        CHECK(press[0] && press[1], "thrust outputs fire at 0.2");
        CHECK(press[2] == !own && press[3] == !own, "rotation at 0.2 must fire only outside OwnGoal (mode %d)", (int)m);
    }
}

static void test_corners_scoring() {
    Config c = cfg_for(FitnessMode::Corners, 1);
    World w(c, layout_for(c.fitness, 0), tex, {}, {}, false);
    Ship* s = w.getBots()[0].get_ship();
    s->position = { c.world_width * 0.05f, c.world_height * 0.95f };   // em cima do 1º canto
    s->speeds = { 0, 0 };
    s->update();
    CHECK(s->desired_movement_accumulator2 == Ship::CORNER_REWARD, "corner reward %.0f", s->desired_movement_accumulator2);
    CHECK(s->score >= Ship::CORNER_REWARD - 1, "score includes corner reward (%.0f)", s->score);

    // sensores: objetivo seguinte (canto inferior direito) bem à frente
    s->position = { c.world_width * 0.5f, c.world_height * 0.95f };
    s->facing_angle = 0;
    SensorArray in{};
    s->getSensors(in);
    CHECK(std::fabs(in[7]) < 0.01f && std::fabs(in[8] - 1) < 0.01f, "goal ahead: dir %.3f align %.3f", in[7], in[8]);
    s->facing_angle = PI;   // de costas
    s->getSensors(in);
    CHECK(std::fabs(in[8] + 1) < 0.01f, "goal behind: align %.3f", in[8]);
}

static void test_owngoal_scoring() {
    Config c = cfg_for(FitnessMode::OwnGoal, 1);
    World w(c, layout_for(c.fitness, 6), tex, {}, {}, false);
    Ship* s = w.getBots()[0].get_ship();
    s->position = { 800, 500 };
    s->generate_goal();
    SensorArray in{};
    s->getSensors(in);
    CHECK(std::fabs(in[7] - 1.0f) < 0.01f, "fresh goal is GOAL_GEN_RADIUS away: dist sensor %.3f", in[7]);

    // anda até o objetivo olhando para ele: ganha 5000 x alinhamento e recebe um novo
    s->speeds = { 0, 0 };
    s->update();   // atualiza o alinhamento (velocidade zero)
    float before = s->desired_movement_accumulator2;
    s->getSensors(in);
    float ang = s->facing_angle + in[8] * PI;
    s->facing_angle = ang;
    s->speeds = { 5 * cosf(ang), 5 * sinf(ang) };
    s->position = { s->position.x + 0, s->position.y + 0 };
    // coloca a nave a 10 px do objetivo, na direção dele
    float d = 300 * in[7] - 10;
    s->position = { s->position.x + d * cosf(ang), s->position.y + d * sinf(ang) };
    s->update();
    float gain = s->desired_movement_accumulator2 - before;
    CHECK(gain > 4000 && gain <= Ship::OWN_GOAL_REWARD + 1, "own goal reward x alignment: %.1f", gain);
    s->getSensors(in);
    CHECK(in[7] > 0.5f, "a new goal was drawn (dist sensor %.3f)", in[7]);
}

static void test_genocide() {
    NetLayout L = layout_for(FitnessMode::Corners, 0);
    std::vector<Individual> pop(10);
    for (int i = 0; i < 10; i++) {
        pop[i].genes = net_random_genome(L);
        pop[i].record((float)i, 5);
    }
    for (GenocideType t : { GenocideType::RandomPop, GenocideType::RandomParents }) {
        EvoParams p; p.layout = L; p.genocide = t;
        Evo evo(pop, p);
        auto next = evo.repopulation(10);
        CHECK(next.size() == 10, "genocide keeps population size");
        CHECK(next[0].role == ROLE_CHAMPION && next[0].genes == pop[9].genes, "champion survives the genocide");
        int kept = 0;
        for (auto& ind : next) if (ind.role != ROLE_CHILD) kept++;
        CHECK(kept == 1, "only the champion is kept (%d)", kept);
        if (t == GenocideType::RandomPop) {
            bool inRange = true, neg = false;
            for (size_t i = 1; i < next.size(); i++) for (double x : next[i].genes) { inRange &= (x >= -1 && x <= 1); neg |= x < 0; }
            CHECK(inRange && neg, "genocidio(): genes in the same [-1,1] range as the initial population");
        }
    }
}

static void test_persistence() {
    SaveData d;
    d.mode = FitnessMode::OwnGoal;
    d.generation = 42;
    d.layout = layout_for(d.mode, 6);
    d.bot_count = 3;
    d.genocide_interval = 100;
    for (int i = 0; i < 3; i++) {
        Individual ind;
        ind.genes = net_random_genome(d.layout);
        ind.record(10.5f * i, 5);
        ind.role = i == 0 ? ROLE_CHAMPION : ROLE_CHILD;
        d.pop.push_back(ind);
    }
    d.hist_avg = { 1, 2, 3 }; d.hist_best = { 2, 3, 4 }; d.hist_champ = { 1.5f, 2.5f, 3.5f };
    d.genocide_gens = { 1 };
    std::string path = "test_saves/population_owngoal.txt";
    CHECK(save_population(path, d), "save");
    CHECK(save_population(path, d), "save over an existing file");
    SaveData r; std::string err;
    CHECK(load_population(path, r, err), "load: %s", err.c_str());
    CHECK(r.generation == 42 && r.mode == FitnessMode::OwnGoal && r.layout.hidden == 6 && r.layout.inputs == 9, "header round-trip");
    CHECK(r.layout.rot_threshold == 0.3f, "rot threshold restored from mode");
    CHECK(r.pop.size() == 3 && r.pop[1].genes == d.pop[1].genes, "genes round-trip exactly");
    CHECK(r.pop[2].history == d.pop[2].history, "history round-trip");
    CHECK(saved_champion(r) == d.pop[0].genes, "champion found");
    CHECK(r.hist_champ == d.hist_champ && r.genocide_gens == d.genocide_gens, "graph round-trip");
    CHECK(read_save_info(path).generation == 42, "save info");
    CHECK(!std::filesystem::exists(path + ".tmp"), "no temp file left");

    // arquivos estragados não podem derrubar nem alocar memória absurda
    auto write = [](const std::string& p, const std::string& s) { std::ofstream(p) << s; };
    write("test_saves/huge.txt", "SPARKROBOTS_SAVE 1\nmode owngoal\ngeneration 1\nhidden 6\ninputs 9\nbot_count 1\nasteroid_count 1\nworld_count 1\ngen_duration 1\ngenocide_interval 0\nstagnation_patience 1\npopulation 99999999999 70\n");
    CHECK(!load_population("test_saves/huge.txt", r, err), "huge population count rejected");
    CHECK(!read_save_info("test_saves/huge.txt").exists, "huge save info rejected");
    write("test_saves/bad_header.txt", "SPARKROBOTS_SAVE 1\nmode owngoal\ngeneration x\n");
    CHECK(!load_population("test_saves/bad_header.txt", r, err), "bad header rejected");

    // best_genome.txt: um válido, um com 'hidden=' vazio (stoi lançava exceção) e um de outro tamanho
    NetLayout L = layout_for(FitnessMode::Corners, 0), out;
    std::vector<double> g(L.genome_size(), 0.5), got;
    std::ostringstream ok;
    ok << "# generation=1 score=1 hidden=0 genome_size=" << g.size() << " inputs=9 mode=corners\n";
    for (double x : g) ok << x << " ";
    write("test_saves/best_ok.txt", ok.str());
    CHECK(load_best_genome("test_saves/best_ok.txt", FitnessMode::Corners, out, got, err) && got == g, "valid best_genome: %s", err.c_str());
    write("test_saves/best_bad.txt", "# generation=1 hidden= inputs=9\n1 2 3\n");
    CHECK(!load_best_genome("test_saves/best_bad.txt", FitnessMode::Corners, out, got, err), "empty hidden= rejected without throwing");
    write("test_saves/best_short.txt", "# hidden=0 inputs=9\n1 2 3\n");
    CHECK(!load_best_genome("test_saves/best_short.txt", FitnessMode::Corners, out, got, err), "wrong genome size rejected");
    std::filesystem::remove_all("test_saves");
}

static void test_sandbox() {
    for (FitnessMode m : { FitnessMode::Corners, FitnessMode::OwnGoal, FitnessMode::Exploration }) {
        Config c = cfg_for(m, 1, 6);
        c.gen_duration = INT_MAX;
        NetLayout L = layout_for(m, mode_has_goals(m) ? 6 : 0);
        World w(c, L, tex, { net_random_genome(L) }, { ROLE_CHAMPION }, false);
        w.start_food_mode();
        if (mode_has_goals(m)) {
            w.add_food({ 200, 200 });
            w.add_food({ 1400, 800 });
            CHECK(w.pending_food() == 2, "food queued");
        } else {
            w.add_static_asteroid({ 100, 100 });
        }
        w.set_asteroid_count(10);
        w.set_player(true);
        w.update_n(3000);
        w.set_asteroid_count(0);
        w.set_player(false);
        w.update_n(100);
        CHECK(!w.isFinished() && w.getAlive() == 1, "sandbox ship never dies (mode %d)", (int)m);
    }
}

// algumas gerações completas em cada modo (mundo -> agregação -> repopulação)
static void test_generations() {
    for (int mi = 0; mi < (int)FitnessMode::COUNT; mi++) {
        FitnessMode m = (FitnessMode)mi;
        Config c = cfg_for(m, 10, 10);
        c.gen_duration = 400;
        c.genocide_interval = 2;
        NetLayout L = layout_for(m, c.hidden_neurons);
        std::vector<Individual> pop;
        for (int gen = 1; gen <= 4; gen++) {
            std::vector<Genome> genomes; std::vector<int> roles;
            for (auto& i : pop) { genomes.push_back(i.genes); roles.push_back(i.role); }
            std::vector<std::vector<float>> per_world;
            for (int wi = 0; wi < 3; wi++) {
                World w(c, L, tex, genomes, roles, false);
                if (pop.empty() && wi == 0) for (auto& b : w.getBots()) { Individual i; i.genes = b.get_genome(); pop.push_back(i); genomes.push_back(i.genes); }
                w.update_n(c.gen_duration + 1);
                CHECK(w.isFinished(), "world finished");
                per_world.push_back(w.getScores());
            }
            auto scores = aggregate_scores(per_world);
            float best = 0;
            for (size_t i = 0; i < pop.size(); i++) { pop[i].record(scores[i], 5); best = std::max(best, scores[i]); }
            if (gen == 1) std::printf("  %-11s gen1 best %.0f\n", fitness_name(m), best);
            EvoParams p; p.layout = L;
            p.genocide = gen % c.genocide_interval == 0 ? mode_genocide(m) : GenocideType::None;
            Evo evo(pop, p);
            pop = evo.repopulation(c.bot_count);
            CHECK((int)pop.size() == c.bot_count && (int)pop[0].genes.size() == L.genome_size(), "repopulation size");
        }
    }
}

int main() {
    rng_seed(1234);
    test_layouts();
    test_rotation_threshold();
    test_corners_scoring();
    test_owngoal_scoring();
    test_genocide();
    test_persistence();
    test_sandbox();
    test_generations();
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails ? 1 : 0;
}
