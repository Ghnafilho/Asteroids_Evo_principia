#include "ui.hpp"
#include "palette.hpp"
#include "rng.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <system_error>
#define RAYGUI_IMPLEMENTATION
#include "raygui.h"

using namespace pal;

// medidas base (multiplicadas por ui.k)
static const float TOPBAR = 38, SIDEBAR = 290, CARD_W = 300, GRAPH_H = 140, NET_H = 190, PAD = 18, ROW = 26;

static float S(const UiState& ui, float v) { return std::round(v * ui.k); }
static float tracking(const UiState& ui) { return std::max(1.0f, std::round(0.75f * ui.k)); }

// --- texto -----------------------------------------------------------------------------------
static void text(const UiState& ui, const char* s, float x, float y, Color c, bool small = false) {
    DrawTextEx(small ? ui.font_small : ui.font, s, { std::round(x), std::round(y) },
               small ? ui.small_size : ui.text_size, tracking(ui), c);
}
static float tw(const UiState& ui, const char* s, bool small = false) {
    return MeasureTextEx(small ? ui.font_small : ui.font, s, small ? ui.small_size : ui.text_size, tracking(ui)).x;
}
static void text_right(const UiState& ui, const char* s, float xr, float y, Color c, bool small = false) {
    text(ui, s, xr - tw(ui, s, small), y, c, small);
}

static void panel(Rectangle r) {
    DrawRectangleRec(r, Fade(surface, 0.94f));
    DrawRectangleLinesEx(r, 1, line);
}

// --- tema raygui -----------------------------------------------------------------------------
static void apply_theme(const UiState& ui) {
    auto I = [](Color c) { return ColorToInt(c); };
    GuiSetStyle(DEFAULT, BORDER_COLOR_NORMAL,   I(line));
    GuiSetStyle(DEFAULT, BASE_COLOR_NORMAL,     I(surface));
    GuiSetStyle(DEFAULT, TEXT_COLOR_NORMAL,     I(ink));
    GuiSetStyle(DEFAULT, BORDER_COLOR_FOCUSED,  I(faint));
    GuiSetStyle(DEFAULT, BASE_COLOR_FOCUSED,    I(raised));
    GuiSetStyle(DEFAULT, TEXT_COLOR_FOCUSED,    I(ink));
    GuiSetStyle(DEFAULT, BORDER_COLOR_PRESSED,  I(ink));
    GuiSetStyle(DEFAULT, BASE_COLOR_PRESSED,    I(ink));
    GuiSetStyle(DEFAULT, TEXT_COLOR_PRESSED,    I(bg));
    GuiSetStyle(DEFAULT, BORDER_COLOR_DISABLED, I(line));
    GuiSetStyle(DEFAULT, BASE_COLOR_DISABLED,   I(surface));
    GuiSetStyle(DEFAULT, TEXT_COLOR_DISABLED,   I(faint));
    GuiSetStyle(DEFAULT, BACKGROUND_COLOR,      I(surface));
    GuiSetStyle(DEFAULT, LINE_COLOR,            I(line));
    GuiSetStyle(DEFAULT, TEXT_SIZE,             (int)ui.text_size);
    GuiSetStyle(DEFAULT, TEXT_SPACING,          (int)tracking(ui));
    GuiSetStyle(DEFAULT, BORDER_WIDTH,          1);

    // slider: trilha fina, preenchimento discreto que acende no hover
    GuiSetStyle(SLIDER, BORDER_WIDTH,          0);
    GuiSetStyle(SLIDER, SLIDER_PADDING,        0);
    GuiSetStyle(SLIDER, BASE_COLOR_NORMAL,     I(raised));
    GuiSetStyle(SLIDER, BASE_COLOR_PRESSED,    I(muted));
    GuiSetStyle(SLIDER, BASE_COLOR_FOCUSED,    I(ink));

    // checkbox: quadrado vazado, marca clara
    GuiSetStyle(CHECKBOX, BORDER_COLOR_NORMAL, I(faint));
    GuiSetStyle(CHECKBOX, TEXT_COLOR_NORMAL,   I(ink));
    GuiSetStyle(CHECKBOX, TEXT_COLOR_FOCUSED,  I(ink));
    GuiSetStyle(CHECKBOX, TEXT_COLOR_PRESSED,  I(ink));
    GuiSetStyle(CHECKBOX, CHECK_PADDING,       std::max(2, (int)S(ui, 3)));
    GuiSetStyle(LABEL,    TEXT_COLOR_NORMAL,   I(muted));
    GuiSetStyle(LABEL,    TEXT_COLOR_FOCUSED,  I(ink));

    GuiSetFont(ui.font);
}

static std::string find_system_font() {
    namespace fs = std::filesystem;
    static const char* names[] = {
        "Inter-Regular.ttf", "DejaVuSans.ttf", "NotoSans-Regular.ttf",
        "LiberationSans-Regular.ttf", "FreeSans.ttf", "Arial.ttf",
    };
    static const char* dirs[] = { "/usr/share/fonts", "/usr/local/share/fonts" };
    const int count = sizeof(names) / sizeof(*names);
    std::string found;
    int best = count;
    std::error_code ec;
    for (const char* dir : dirs) {
        if (!fs::is_directory(dir, ec)) { ec.clear(); continue; }
        for (fs::recursive_directory_iterator it(dir, ec), end; it != end; it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file(ec)) continue;
            std::string name = it->path().filename().string();
            for (int i = 0; i < count; i++)
                if (name == names[i] && i < best) { best = i; found = it->path().string(); }
        }
        ec.clear();
    }
    return found;
}

static void load_fonts(UiState& ui) {
    int px = std::max(12, (int)std::round(16 * ui.k));
    int small = std::max(11, (int)std::round(13.5f * ui.k));
    if (px == ui.font_px) return;
    if (ui.custom_font && ui.font_px) { UnloadFont(ui.font); UnloadFont(ui.font_small); }
    ui.font_px = px;
    if (ui.custom_font) {
        ui.font       = LoadFontEx(ui.font_path.c_str(), px, nullptr, 0);
        ui.font_small = LoadFontEx(ui.font_path.c_str(), small, nullptr, 0);
        // em tamanhos pequenos o espaço pode vir com avanço ~0; garante um mínimo
        for (Font* f : { &ui.font, &ui.font_small }) {
            int gi = GetGlyphIndex(*f, ' ');
            f->glyphs[gi].advanceX = std::max(f->glyphs[gi].advanceX, (int)std::ceil(f->baseSize * 0.27f));
        }
        SetTextureFilter(ui.font.texture, TEXTURE_FILTER_BILINEAR);
        SetTextureFilter(ui.font_small.texture, TEXTURE_FILTER_BILINEAR);
    } else {
        ui.font = ui.font_small = GetFontDefault();
    }
    ui.text_size = (float)px;
    ui.small_size = (float)small;
    apply_theme(ui);
}

// --- init / layout ---------------------------------------------------------------------------
void ui_init(UiState& ui, const Config& cfg) {
    ui.world_w = cfg.world_width;
    ui.world_h = cfg.world_height;
    ui.pending_hidden = cfg.hidden_neurons;
    ui.pending_fitness = (int)cfg.fitness;

    const char* candidates[] = {
        "../assets/font.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/Library/Fonts/Arial.ttf",
    };
    for (const char* path : candidates) {
        if (FileExists(path)) { ui.font_path = path; ui.custom_font = true; break; }
    }
    if (!ui.custom_font) {
        std::string path = find_system_font();
        if (!path.empty()) { ui.font_path = path; ui.custom_font = true; }
    }

    // estrelas esparsas e apagadas, renderizadas uma vez no tamanho lógico do mundo
    ui.stars = LoadRenderTexture(ui.world_w, ui.world_h);
    SetTextureFilter(ui.stars.texture, TEXTURE_FILTER_BILINEAR);
    BeginTextureMode(ui.stars);
    ClearBackground(world);
    for (int i = 0; i < 170; i++) {
        float r = rand_int(0, 100) < 85 ? 1.0f : 1.6f;
        DrawCircleV({ (float)rand_int(0, ui.world_w), (float)rand_int(0, ui.world_h) }, r,
                    Fade(ink, rand_int(12, 45) / 100.0f));
    }
    EndTextureMode();

    ui_layout(ui);
}

void ui_layout(UiState& ui) {
    ui.sw = GetScreenWidth();
    ui.sh = GetScreenHeight();
    ui.k = std::clamp(ui.sh / 900.0f, 0.75f, 2.5f);
    load_fonts(ui);

    float left = ui.panel_open ? S(ui, SIDEBAR) : 0;
    float top  = S(ui, TOPBAR);
    float m    = S(ui, 14);
    Rectangle area = { left + m, top + m, ui.sw - left - 2 * m, ui.sh - top - 2 * m };
    float scale = std::max(0.05f, std::min(area.width / ui.world_w, area.height / ui.world_h));
    float vw = ui.world_w * scale, vh = ui.world_h * scale;
    ui.viewport = { std::round(area.x + (area.width - vw) / 2), std::round(area.y + (area.height - vh) / 2), vw, vh };

    ui.cam.offset   = { ui.viewport.x, ui.viewport.y };
    ui.cam.target   = { 0, 0 };
    ui.cam.rotation = 0;
    ui.cam.zoom     = scale;
}

void ui_unload(UiState& ui) {
    UnloadRenderTexture(ui.stars);
    if (ui.custom_font && ui.font_px) { UnloadFont(ui.font); UnloadFont(ui.font_small); }
}

void ui_toast(UiState& ui, const std::string& msg) {
    ui.toast = msg;
    ui.toast_until = GetTime() + 3.0;
}

// --- input -----------------------------------------------------------------------------------
static Rectangle graph_rect(const UiState& ui) {
    return { ui.sw - S(ui, CARD_W) - S(ui, 14), S(ui, TOPBAR) + S(ui, 14), S(ui, CARD_W), S(ui, GRAPH_H) };
}
static Rectangle net_rect(const UiState& ui) {
    Rectangle g = graph_rect(ui);
    return { g.x, g.y + g.height + S(ui, 10), g.width, S(ui, NET_H) };
}

static bool over_ui(const UiState& ui, const Config& cfg, Vector2 m) {
    if (ui.ops_open) return true;
    if (m.y < S(ui, TOPBAR)) return true;
    if (ui.panel_open && m.x < S(ui, SIDEBAR)) return true;
    if (ui.screen != Screen::Sandbox && CheckCollisionPointRec(m, graph_rect(ui))) return true;
    if (cfg.show_network && CheckCollisionPointRec(m, net_rect(ui))) return true;
    return false;
}

void ui_handle_input(UiState& ui, Config& cfg, const World* w0) {
    if (ui.ops_open && IsKeyPressed(KEY_ESCAPE)) ui.ops_open = false;
    if (IsKeyPressed(KEY_O))     ui.ops_open = !ui.ops_open;
    if (IsKeyPressed(KEY_TAB))   ui.panel_open = !ui.panel_open;
    if (IsKeyPressed(KEY_SPACE)) cfg.paused = !cfg.paused;
    if (IsKeyPressed(KEY_T))     cfg.turbo = !cfg.turbo;
    if (IsKeyPressed(KEY_G))     cfg.draw_graphics = !cfg.draw_graphics;
    if (IsKeyPressed(KEY_D))     cfg.draw_debug = !cfg.draw_debug;
    if (IsKeyPressed(KEY_N))     cfg.show_network = !cfg.show_network;

    if (ui.screen == Screen::Sandbox) {
        // ambiente interativo: clique no mundo vira comida / asteroide (main aplica)
        bool left = IsMouseButtonPressed(MOUSE_BUTTON_LEFT), right = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
        Vector2 m = GetMousePosition();
        if ((left || right) && cfg.draw_graphics && !over_ui(ui, cfg, m) && CheckCollisionPointRec(m, ui.viewport)) {
            ui.click_pending = true;
            ui.click_right = right;
            ui.click_world = GetScreenToWorld2D(m, ui.cam);   // o mundo é desenhado escalado
        }
        return;
    }

    if (w0 && !cfg.turbo && cfg.draw_graphics && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (over_ui(ui, cfg, m)) return;
        Vector2 p = GetScreenToWorld2D(m, ui.cam);
        int best = -1;
        float best_d = 45.0f * 45.0f;
        const auto& bots = w0->getBots();
        for (int i = 0; i < (int)bots.size(); i++) {
            Ship* s = bots[i].get_ship();
            if (!s->active) continue;
            float dx = s->position.x - p.x, dy = s->position.y - p.y;
            float d = dx * dx + dy * dy;
            if (d < best_d) { best_d = d; best = i; }
        }
        ui.selected_bot = best;
    }
}

// --- controles -------------------------------------------------------------------------------
struct Cursor { float x, y, w; };

static void section(const UiState& ui, Cursor& c, const char* title) {
    c.y += S(ui, 14);
    text(ui, title, c.x, c.y, faint, true);
    c.y += ui.small_size + S(ui, 10);
}

// linha: rótulo | trilha fina | valor alinhado à direita
static void row_slider(const UiState& ui, Cursor& c, const char* label, float* v, float lo, float hi, const char* value) {
    float ty = c.y + (S(ui, ROW) - ui.text_size) / 2 - 1;
    text(ui, label, c.x, ty, muted);
    float track_h = std::max(4.0f, S(ui, 5));
    Rectangle tr = { c.x + c.w * 0.47f, c.y + (S(ui, ROW) - track_h) / 2, c.w * 0.36f, track_h };
    GuiSliderBar(tr, nullptr, nullptr, v, lo, hi);
    text_right(ui, value, c.x + c.w, ty, ink);
    c.y += S(ui, ROW);
}
static void row_int(const UiState& ui, Cursor& c, const char* label, int* v, int lo, int hi, const char* suffix = "") {
    float f = (float)*v;
    row_slider(ui, c, label, &f, (float)lo, (float)hi, TextFormat("%d%s", *v, suffix));
    *v = (int)std::lround(f);
}

static void row_double(const UiState& ui, Cursor& c, const char* label, double* v, double lo, double hi, const char* fmt) {
    float f = (float)*v;
    row_slider(ui, c, label, &f, (float)lo, (float)hi, TextFormat(fmt, *v));
    *v = f;
}

static bool button(const UiState& ui, Rectangle r, const char* label, bool active = false) {
    if (active) {
        GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, ColorToInt(accent));
        GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, ColorToInt(bg));
        GuiSetStyle(BUTTON, BORDER_COLOR_NORMAL, ColorToInt(accent));
        GuiSetStyle(BUTTON, BASE_COLOR_FOCUSED, ColorToInt(Fade(accent, 0.78f)));
        GuiSetStyle(BUTTON, TEXT_COLOR_FOCUSED, ColorToInt(bg));
    }
    bool pressed = GuiButton(r, label);
    if (active) {
        GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, ColorToInt(surface));
        GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, ColorToInt(ink));
        GuiSetStyle(BUTTON, BORDER_COLOR_NORMAL, ColorToInt(line));
        GuiSetStyle(BUTTON, BASE_COLOR_FOCUSED, ColorToInt(raised));
        GuiSetStyle(BUTTON, TEXT_COLOR_FOCUSED, ColorToInt(ink));
    }
    return pressed;
}

static void checkbox(const UiState& ui, float x, float y, const char* label, bool* v) {
    float s = std::max(10.0f, S(ui, 12));
    GuiCheckBox({ x, y + (S(ui, ROW) - s) / 2, s, s }, label, v);
}

// --- partes da tela --------------------------------------------------------------------------
static const char* compact(float v) {
    if (std::fabs(v) >= 10000) return TextFormat("%.0fk", v / 1000);
    if (std::fabs(v) >= 1000)  return TextFormat("%.1fk", v / 1000);
    return TextFormat("%.0f", v);
}

static void draw_topbar(UiState& ui, Config& cfg, const World* w0) {
    float h = S(ui, TOPBAR);
    DrawRectangle(0, 0, ui.sw, (int)h, bg);
    DrawLine(0, (int)h, ui.sw, (int)h, line);

    float y = (h - ui.text_size) / 2 - 1;
    float x = S(ui, PAD);
    text(ui, "SparkRobots", x, y, accent);
    x += tw(ui, "SparkRobots") + S(ui, 28);

    auto stat = [&](const char* label, const char* value) {
        text(ui, label, x, y, faint);
        x += tw(ui, label) + S(ui, 6);
        text(ui, value, x, y, muted);
        x += tw(ui, value) + S(ui, 20);
    };

    float bh = S(ui, 24), by = (h - bh) / 2;
    float bx = ui.sw - S(ui, PAD) / 2;
    auto btn = [&](const char* label, bool active) {
        float w = tw(ui, label) + S(ui, 22);
        bx -= w;
        bool r = button(ui, { bx, by, w, bh }, label, active);
        bx -= S(ui, 6);
        return r;
    };

    if (ui.screen == Screen::Sandbox) {
        FitnessMode sm = (FitnessMode)ui.sandbox_mode;
        stat("sandbox", fitness_name(sm));
        if (w0) {
            stat("tick", TextFormat("%d", w0->getTime()));
            if (mode_has_goals(sm)) stat("food", TextFormat("%d", w0->pending_food()));
            if (!w0->getBots().empty()) stat("score", compact(w0->getBots()[0].get_ship()->score));
        }
        if (ui.sw > 1100) stat("fps", TextFormat("%d", GetFPS()));
        if (btn("Menu", false)) ui.request_menu = true;
        if (btn("Back", false)) ui.request_back = true;
        if (btn(cfg.paused ? "Resume" : "Pause", cfg.paused)) cfg.paused = !cfg.paused;
        if (btn("Settings", ui.panel_open)) ui.panel_open = !ui.panel_open;
        return;
    }

    stat("gen", TextFormat("%d", ui.generation));
    if (w0) {
        stat("tick", TextFormat("%d/%d", w0->getTime(), w0->getDuration()));
        stat("alive", TextFormat("%d", w0->getAlive()));
    }
    stat("worlds", TextFormat("%d", cfg.world_count));
    stat("ticks/s", compact(ui.ticks_per_sec));
    if (ui.sw > 1100) stat("fps", TextFormat("%d", GetFPS()));
    stat("mode", fitness_name((FitnessMode)ui.fitness_active));
    if (ui.sw > 1250) stat("net", ui.hidden_active > 0
        ? TextFormat("%d-%d-4", mode_inputs((FitnessMode)ui.fitness_active), ui.hidden_active) : "perceptron");

    // progresso da geração: linha de 1 px na base da barra
    if (w0 && w0->getDuration() > 0) {
        float p = std::min(1.0f, (float)w0->getTime() / w0->getDuration());
        DrawRectangle(0, (int)h, (int)(ui.sw * p), 1, Fade(ink, 0.35f));
    }

    if (btn("Menu", false)) ui.request_menu = true;
    if (ui.has_champion && btn("Sandbox", false)) ui.request_sandbox = true;
    if (btn("Turbo", cfg.turbo)) cfg.turbo = !cfg.turbo;
    if (btn(cfg.paused ? "Resume" : "Pause", cfg.paused)) cfg.paused = !cfg.paused;
    if (btn("Settings", ui.panel_open)) ui.panel_open = !ui.panel_open;
}

static void draw_sidebar(UiState& ui, Config& cfg) {
    if (!ui.panel_open) return;
    Rectangle r = { 0, S(ui, TOPBAR) + 1, S(ui, SIDEBAR), ui.sh - S(ui, TOPBAR) - 1 };
    DrawRectangleRec(r, surface);
    DrawLine((int)(r.x + r.width), (int)r.y, (int)(r.x + r.width), (int)(r.y + r.height), line);

    Cursor c = { r.x + S(ui, PAD), r.y + S(ui, 4), r.width - 2 * S(ui, PAD) };

    if (ui.screen == Screen::Sandbox) {
        FitnessMode sm = (FitnessMode)ui.sandbox_mode;
        section(ui, c, "Sandbox");
        auto hint = [&](const char* s) {
            text(ui, s, c.x, c.y, faint, true);
            c.y += ui.small_size + S(ui, 4);
        };
        if (mode_has_goals(sm)) {
            hint("Left click: drop food, chased in order");
        } else {
            hint("This network has no goal sensors:");
            hint("left click places a still asteroid,");
        }
        hint("right click removes an asteroid");
        hint("Drop a best_genome.txt to load it");
        c.y += S(ui, 6);
        row_int(ui, c, "Asteroids", &ui.sandbox_asteroids, 0, 40);

        section(ui, c, "View");
        float col2 = c.x + c.w * 0.5f;
        checkbox(ui, c.x, c.y, "Graphics", &cfg.draw_graphics);
        checkbox(ui, col2, c.y, "Debug", &cfg.draw_debug);      c.y += S(ui, ROW);
        checkbox(ui, c.x, c.y, "Trails", &cfg.draw_trails);
        checkbox(ui, col2, c.y, "Network", &cfg.show_network);  c.y += S(ui, ROW);
        bool cap = cfg.capped_fps;
        checkbox(ui, c.x, c.y, "FPS cap", &cfg.capped_fps);
        if (cap != cfg.capped_fps) SetTargetFPS(cfg.capped_fps ? 60 : 0);
        checkbox(ui, col2, c.y, "Player", &cfg.player_active);  c.y += S(ui, ROW);
        row_int(ui, c, "Ticks per frame", &cfg.ticks_per_frame, 1, 50);

        c.y += S(ui, 10);
        if (button(ui, { c.x, c.y, c.w, S(ui, 28) }, "Back")) ui.request_back = true;
        return;
    }

    {
        // botão para voltar aos valores padrão (simulação + evolução; visual fica como está)
        float by = c.y + S(ui, 10);
        section(ui, c, "Simulation");
        float bw = tw(ui, "Defaults", true) + S(ui, 16);
        GuiSetStyle(DEFAULT, TEXT_SIZE, (int)ui.small_size);
        GuiSetFont(ui.font_small);
        bool reset = button(ui, { c.x + c.w - bw, by, bw, ui.small_size + S(ui, 8) }, "Defaults");
        GuiSetFont(ui.font);
        GuiSetStyle(DEFAULT, TEXT_SIZE, (int)ui.text_size);
        if (reset) {
            // padrões do modo escolhido (o modo em si não muda)
            Config d;
            apply_mode_defaults(d, (FitnessMode)ui.pending_fitness);
            cfg.genocide_interval = d.genocide_interval;
            cfg.bot_count = d.bot_count;           cfg.asteroid_count = d.asteroid_count;
            cfg.world_count = d.world_count;       cfg.gen_duration = d.gen_duration;
            cfg.ticks_per_frame = d.ticks_per_frame;
            cfg.ops = d.ops;                       cfg.tournament_k = d.tournament_k;
            cfg.extra_elites = d.extra_elites;     cfg.ma_window = d.ma_window;
            cfg.stagnation_patience = d.stagnation_patience;
            ui.pending_hidden = d.hidden_neurons;
            ui_toast(ui, "Default settings restored (network applies on restart)");
        }
    }
    row_int(ui, c, "Bots per world", &cfg.bot_count, 2, 60);
    row_int(ui, c, "Asteroids", &cfg.asteroid_count, 0, 40);
    row_int(ui, c, "Worlds", &cfg.world_count, 1, 32);
    if (cfg.world_count < 3) {
        // poucos mundos: cada bot é avaliado em pouquíssimos cenários e a seleção premia sorte
        text(ui, "Few worlds: noisy scores, 8+ recommended", c.x, c.y - S(ui, 2), accent, true);
        c.y += ui.small_size + S(ui, 4);
    }
    row_int(ui, c, "Duration", &cfg.gen_duration, 250, 6000);
    if (cfg.turbo) GuiDisable();
    row_int(ui, c, "Ticks per frame", &cfg.ticks_per_frame, 1, 50);
    GuiEnable();

    section(ui, c, "Evolution");
    {
        // resumo clicável dos operadores: abre o painel
        Rectangle box = { c.x, c.y, c.w, 2 * S(ui, ROW) + S(ui, 4) };
        bool hover = !GuiIsLocked() && CheckCollisionPointRec(GetMousePosition(), box);
        DrawRectangleRec(box, hover ? raised : surface);
        DrawRectangleLinesEx(box, 1, hover ? faint : line);
        float ix = box.x + S(ui, 10), iw = box.width - S(ui, 20);
        float ty = box.y + S(ui, 2) + (S(ui, ROW) - ui.text_size) / 2 - 1;
        text(ui, "Crossover", ix, ty, muted);
        text_right(ui, crossover_name(cfg.ops.crossover), ix + iw, ty, ink);
        ty += S(ui, ROW);
        text(ui, "Mutation", ix, ty, muted);
        text_right(ui, mutation_name(cfg.ops.mutation), ix + iw, ty, ink);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui.ops_open = true; ui.ops_just_opened = true; }
        c.y += box.height + S(ui, 4);
        text(ui, "Click to configure operators (O)", c.x, c.y, faint, true);
        c.y += ui.small_size + S(ui, 6);
    }
    cfg.ops.expected_mut_genes = std::min(cfg.ops.expected_mut_genes, (double)ui.genome_size);
    row_double(ui, c, "Mutated genes", &cfg.ops.expected_mut_genes, 0, ui.genome_size,
               TextFormat("%%.1f / %d", ui.genome_size));
    cfg.ops.expected_mut_genes = std::round(cfg.ops.expected_mut_genes * 100) / 100;
    if (cfg.ops.expected_mut_genes < 0.15 * ui.genome_size) {
        // abaixo de ~15% dos genes por filho a população pequena tende a estagnar (medido)
        text(ui, TextFormat("Low mutation: stagnation risk, try ~%d", (int)std::lround(0.5 * ui.genome_size)),
             c.x, c.y - S(ui, 2), accent, true);
        c.y += ui.small_size + S(ui, 4);
    }
    row_int(ui, c, "Tournament k", &cfg.tournament_k, 1, 10);
    row_int(ui, c, "Extra elites", &cfg.extra_elites, 0, 5);
    row_int(ui, c, "Moving average", &cfg.ma_window, 1, 10, " gen");
    {
        // reconstrução por estagnação: 0 = desligado
        float f = (float)cfg.stagnation_patience;
        row_slider(ui, c, "Stagnation reset", &f, 0, 100,
                   cfg.stagnation_patience == 0 ? "off" : TextFormat("%d gen", cfg.stagnation_patience));
        cfg.stagnation_patience = (int)std::lround(f);
    }
    {
        // genocídio periódico das versões originais: 0 = desligado
        float f = (float)cfg.genocide_interval;
        row_slider(ui, c, "Genocide every", &f, 0, 200,
                   cfg.genocide_interval == 0 ? "off" : TextFormat("%d gen", cfg.genocide_interval));
        cfg.genocide_interval = (int)std::lround(f);
    }

    section(ui, c, "Restart required");
    {
        // modo de treino: 4 opções em 2 linhas
        float ty = c.y + (S(ui, ROW) - ui.text_size) / 2 - 1;
        text(ui, "Mode", c.x, ty, muted);
        float gx = c.x + c.w * 0.30f, gw = c.w * 0.70f, pad = S(ui, 4);
        float th = S(ui, ROW) - S(ui, 4);
        GuiSetStyle(TOGGLE, GROUP_PADDING, (int)pad);
        int before = ui.pending_fitness;
        GuiToggleGroup({ gx, c.y + S(ui, 2), (gw - pad) / 2, th }, "Explore;Speed\nCorners;Own goal", &ui.pending_fitness);
        if (ui.pending_fitness != before) {
            // a rede padrão acompanha o modo (os de objetivo usam a camada oculta das originais)
            Config d;
            apply_mode_defaults(d, (FitnessMode)ui.pending_fitness);
            ui.pending_hidden = d.hidden_neurons;
        }
        c.y += 2 * th + pad + S(ui, 6);
        static const char* mode_desc[] = {
            "Fresh cells x alignment x survival; collisions cost",
            "Speed x alignment (rewards spinning in place)",
            "Speed x alignment + 10000 per corner reached",
            "Speed x alignment + 5000 x alignment per goal",
        };
        text(ui, mode_desc[std::clamp(ui.pending_fitness, 0, 3)], c.x, c.y, faint, true);
        c.y += ui.small_size + S(ui, 10);
    }
    row_int(ui, c, "Hidden neurons", &ui.pending_hidden, 0, NET_MAX_HIDDEN);
    FitnessMode pm = (FitnessMode)ui.pending_fitness;
    NetLayout pl{ ui.pending_hidden, mode_inputs(pm) };
    text(ui, ui.pending_hidden == 0 ? TextFormat("Perceptron, %d inputs, %d genes", pl.inputs, pl.genome_size())
                                    : TextFormat("%d-%d-4 network, %d genes", pl.inputs, ui.pending_hidden, pl.genome_size()),
         c.x, c.y, faint, true);
    c.y += ui.small_size + S(ui, 10);

    bool dirty = ui.pending_hidden != ui.hidden_active || ui.pending_fitness != ui.fitness_active;
    if (button(ui, { c.x, c.y, c.w, S(ui, 28) }, "Restart evolution", dirty)) ui.request_restart = true;
    c.y += S(ui, 28) + S(ui, 6);
    if (dirty) {
        text(ui, "Restart to apply the changes above", c.x, c.y, accent, true);
        c.y += ui.small_size + S(ui, 2);
    }

    section(ui, c, "View");
    float col2 = c.x + c.w * 0.5f;
    checkbox(ui, c.x, c.y, "Graphics", &cfg.draw_graphics);
    checkbox(ui, col2, c.y, "Debug", &cfg.draw_debug);      c.y += S(ui, ROW);
    checkbox(ui, c.x, c.y, "Trails", &cfg.draw_trails);
    checkbox(ui, col2, c.y, "Network", &cfg.show_network);  c.y += S(ui, ROW);
    bool cap = cfg.capped_fps;
    checkbox(ui, c.x, c.y, "FPS cap", &cfg.capped_fps);
    if (cap != cfg.capped_fps) SetTargetFPS(cfg.capped_fps ? 60 : 0);
    checkbox(ui, col2, c.y, "Player", &cfg.player_active);  c.y += S(ui, ROW);

    section(ui, c, "Log");
    if (button(ui, { c.x, c.y, c.w, S(ui, 28) }, "Save best genome")) ui.request_save = true;
    c.y += S(ui, 28) + S(ui, 8);
    std::string dir = ui.log_dir;
    while (dir.size() > 4 && tw(ui, dir.c_str(), true) > c.w) dir.erase(0, 1);
    text(ui, dir.c_str(), c.x, c.y, faint, true);

    // atalhos no rodapé
    float fy = r.y + r.height - S(ui, PAD) - 2 * ui.small_size - S(ui, 4);
    if (fy > c.y + ui.small_size + S(ui, 16)) {
        text(ui, "Tab settings   Space pause   T turbo", c.x, fy, faint, true);
        text(ui, "G graphics   D debug   N network   F11 fullscreen", c.x, fy + ui.small_size + S(ui, 4), faint, true);
    }
}

static void draw_graph(UiState& ui) {
    Rectangle r = graph_rect(ui);
    panel(r);
    float pad = S(ui, 14);
    text(ui, "Fitness", r.x + pad, r.y + pad - 2, ink);

    const auto& A = ui.hist_avg;
    const auto& B = ui.hist_best;
    const auto& C = ui.hist_champ;

    // legenda: traço curto + rótulo + valor atual
    if (!A.empty()) {
        float xr = r.x + r.width - pad;
        auto legend = [&](const char* label, float v, Color c, float thick, Color tc = muted) {
            const char* s = TextFormat("%s %s", label, compact(v));
            text_right(ui, s, xr, r.y + pad, tc, true);
            xr -= tw(ui, s, true) + S(ui, 5);
            float ly = r.y + pad + ui.small_size / 2;
            DrawLineEx({ xr - S(ui, 10), ly }, { xr, ly }, thick, c);
            xr -= S(ui, 10) + S(ui, 12);
        };
        legend("champion", C.back(), accent, 2.0f, accent);
        legend("best", B.back(), Fade(accent, 0.4f), 1.2f);
        legend("avg", A.back(), Fade(ink, 0.7f), 1.4f);
    }

    Rectangle p = { r.x + pad, r.y + pad + ui.text_size + S(ui, 12), r.width - 2 * pad, 0 };
    p.height = r.y + r.height - pad - ui.small_size - S(ui, 6) - p.y;

    int n = (int)A.size();
    if (n < 2) {
        text(ui, "Waiting for the first generations", p.x, p.y + p.height / 2 - ui.small_size / 2, faint, true);
        return;
    }

    float lo = 0, hi = 10;
    for (const auto* v : { &A, &B, &C })
        for (float x : *v) { hi = std::max(hi, x); lo = std::min(lo, x); }
    float span = hi - lo;

    DrawLineV({ p.x, p.y + p.height }, { p.x + p.width, p.y + p.height }, line);
    DrawLineV({ p.x, p.y }, { p.x + p.width, p.y }, Fade(line, 0.5f));

    int m = std::min(n, (int)(p.width / 2));   // amostragem: custo constante
    auto sx = [&](int i) { return p.x + p.width * i / (float)(m - 1); };
    auto sy = [&](float v) { return p.y + p.height * (1 - (v - lo) / span); };
    auto at = [&](const std::vector<float>& v, int i) { return v[(size_t)((long long)i * (n - 1) / (m - 1))]; };
    auto plot = [&](const std::vector<float>& v, float thick, Color c) {
        for (int i = 0; i < m - 1; i++)
            DrawLineEx({ sx(i), sy(at(v, i)) }, { sx(i + 1), sy(at(v, i + 1)) }, thick, c);
    };
    // cataclismos: linha vertical pontilhada na geração em que a população foi reconstruída
    for (int g : ui.cataclysm_gens) {
        float x = std::round(p.x + p.width * g / (float)(n - 1));
        for (float yy = p.y; yy < p.y + p.height; yy += 4) DrawLineV({ x, yy }, { x, yy + 2 }, Fade(accent, 0.5f));
    }
    // genocídios: linha vertical contínua e discreta
    for (int g : ui.genocide_gens) {
        float x = std::round(p.x + p.width * g / (float)(n - 1));
        DrawLineV({ x, p.y }, { x, p.y + p.height }, Fade(ink, 0.25f));
    }
    plot(B, 1.0f, Fade(accent, 0.4f));
    plot(A, 1.4f, Fade(ink, 0.7f));
    plot(C, 2.0f, accent);

    float ly = p.y + p.height + S(ui, 5);
    // diversidade baixa = população de quase-clones: destaca no acento
    const char* gl = TextFormat("%d generations", n);
    text(ui, gl, p.x, ly, faint, true);
    const char* dv = TextFormat("diversity %.3f", ui.diversity);
    float dx = p.x + tw(ui, gl, true) + S(ui, 12);
    text(ui, dv, dx, ly, ui.diversity < 0.02f ? accent : faint, true);
    if (ui.patience > 0) {
        // progresso até a próxima reconstrução
        text(ui, TextFormat("stagnant %d/%d", ui.stagnant_for, ui.patience), dx + tw(ui, dv, true) + S(ui, 12), ly,
             ui.stagnant_for * 2 >= ui.patience ? accent : faint, true);
    }
    text_right(ui, ui.cataclysms ? TextFormat(ui.cataclysms == 1 ? "%d reset" : "%d resets", ui.cataclysms) : TextFormat("max %s", compact(hi)),
               p.x + p.width, ly, faint, true);
}

static void draw_network(UiState& ui, const World* w0) {
    Rectangle r = net_rect(ui);
    panel(r);
    const auto& bots = w0->getBots();
    if (bots.empty()) return;
    int idx = (ui.selected_bot >= 0 && ui.selected_bot < (int)bots.size()) ? ui.selected_bot : 0;
    const Bot& bot = bots[idx];
    const NetLayout& L = bot.get_layout();
    const NetState& st = bot.get_state();
    const auto& g = bot.get_genome();
    const Ship* ship = bot.get_ship();

    float pad = S(ui, 14);
    const char* role = ship->role == 1 ? "Champion" : ship->role == 2 ? "Generation best" : ship->role == 3 ? "Elite" : nullptr;
    const char* who = role ? (ui.selected_bot >= 0 ? TextFormat("Bot %d, %s", idx, role) : role) : TextFormat("Bot %d", idx);
    text(ui, who, r.x + pad, r.y + pad - 2, role ? accent : ink);
    text_right(ui, ship->active ? TextFormat("%.0f pts", ship->score) : "dead", r.x + r.width - pad, r.y + pad,
               ship->active ? muted : faint, true);

    // as duas últimas entradas são os sensores de objetivo (significado depende do modo)
    const bool own = ship->fitness_mode == (int)FitnessMode::OwnGoal;
    const char* in_names[NET_MAX_INPUTS] = { "speed", "align", "L90", "L45", "front", "R45", "R90",
                                             own ? "g.dist" : "g.dir", own ? "g.dir" : "g.align" };
    static const char* out_names[NET_OUTPUTS] = { "back", "thrust", "right", "left" };
    const int NI = L.inputs;

    const int H = std::min(L.hidden, NET_MAX_HIDDEN);
    const int cols = H > 0 ? 3 : 2;
    float lw = tw(ui, "speed", true) + S(ui, 10);
    float rw = tw(ui, "thrust", true) + S(ui, 10);
    Rectangle p = { r.x + pad + lw, r.y + pad + ui.text_size + S(ui, 14), r.width - 2 * pad - lw - rw, 0 };
    p.height = r.y + r.height - pad - p.y;
    auto colx = [&](int col) { return p.x + p.width * col / (float)(cols - 1); };
    auto rowy = [&](int i, int count) { return p.y + (count == 1 ? p.height / 2 : p.height * i / (float)(count - 1)); };

    double wmax = 1e-6;
    for (double v : g) wmax = std::max(wmax, std::fabs(v));
    auto edge = [&](Vector2 a, Vector2 b, double w) {
        float t = (float)std::min(1.0, std::fabs(w) / wmax);
        if (t < 0.1f) return;
        DrawLineEx(a, b, 0.5f + 1.3f * t, Fade(w >= 0 ? ink : accent, 0.06f + 0.4f * t));
    };
    float nr = std::max(3.0f, S(ui, 4));
    auto node = [&](Vector2 c, float act, bool on) {
        DrawCircleV(c, nr, surface);
        if (on) DrawCircleV(c, nr, accent);
        else    DrawCircleV(c, nr, Fade(ink, 0.08f + 0.6f * std::min(1.0f, std::fabs(act))));
        DrawCircleLinesV(c, nr, on ? accent : faint);
    };

    if (H > 0) {
        for (int i = 0; i < NI; i++)
            for (int h = 0; h < H; h++)
                edge({ colx(0), rowy(i, NI) }, { colx(1), rowy(h, H) }, net_weight(L, g, 0, i, h));
        for (int h = 0; h < H; h++)
            for (int o = 0; o < NET_OUTPUTS; o++)
                edge({ colx(1), rowy(h, H) }, { colx(2), rowy(o, NET_OUTPUTS) }, net_weight(L, g, 1, h, o));
    } else {
        for (int i = 0; i < NI; i++)
            for (int o = 0; o < NET_OUTPUTS; o++)
                edge({ colx(0), rowy(i, NI) }, { colx(1), rowy(o, NET_OUTPUTS) }, net_weight(L, g, 0, i, o));
    }

    float half = ui.small_size / 2;
    for (int i = 0; i < NI; i++) {
        Vector2 c = { colx(0), rowy(i, NI) };
        node(c, st.in[i], false);
        text_right(ui, in_names[i], c.x - S(ui, 9), c.y - half, faint, true);
    }
    for (int h = 0; h < H; h++) node({ colx(1), rowy(h, H) }, st.hid[h], false);
    for (int o = 0; o < NET_OUTPUTS; o++) {
        Vector2 c = { colx(cols - 1), rowy(o, NET_OUTPUTS) };
        bool on = ship->active && st.out[o] > ((o == 2 || o == 3) ? L.rot_threshold : 0.0f);
        node(c, 0, on);
        text(ui, out_names[o], c.x + S(ui, 9), c.y - half, on ? ink : faint, true);
    }
}


// --- painel de operadores genéticos ----------------------------------------------------------
static bool same_ops(const OperatorParams& a, const OperatorParams& b) {
    return a.crossover == b.crossover && a.mutation == b.mutation && a.blx_alpha == b.blx_alpha &&
           a.sbx_eta == b.sbx_eta && a.poly_eta == b.poly_eta && a.poly_scale == b.poly_scale &&
           a.gauss_sigma == b.gauss_sigma && a.cauchy_gamma == b.cauchy_gamma &&
           a.original_strength == b.original_strength;
}

// histogramas por amostragem, recalculados só quando um parâmetro muda
static const float CX_RANGE = 1.5f, MUT_RANGE = 1.0f, PARENT_A = -0.5f, PARENT_B = 0.5f, MUT_GENE = 0.5f;
static void update_previews(UiState& ui, const OperatorParams& ops) {
    if (ui.preview_valid && same_ops(ui.preview_key, ops)) return;
    const int N = UiState::PREVIEW_BINS, SAMPLES = 8000;
    std::fill(ui.cx_bins, ui.cx_bins + N, 0.0f);
    std::fill(ui.mut_bins, ui.mut_bins + N, 0.0f);
    int outside = 0;
    for (int i = 0; i < SAMPLES; i++) {
        double c = crossover_gene_sample(PARENT_A, PARENT_B, ops);
        int b = (int)std::floor((c + CX_RANGE) / (2 * CX_RANGE) * N);
        if (b >= 0 && b < N) ui.cx_bins[b]++;
        double d = mutation_step_sample(MUT_GENE, ops);
        b = (int)std::floor((d + MUT_RANGE) / (2 * MUT_RANGE) * N);
        if (b >= 0 && b < N) ui.mut_bins[b]++; else outside++;
    }
    for (float* bins : { ui.cx_bins, ui.mut_bins }) {
        float mx = *std::max_element(bins, bins + N);
        if (mx > 0) for (int i = 0; i < N; i++) bins[i] /= mx;
    }
    ui.mut_outside = outside / (float)SAMPLES;
    ui.preview_key = ops;
    ui.preview_valid = true;
}

static void draw_histogram(const UiState& ui, Rectangle r, const float* bins, float range,
                           std::initializer_list<std::pair<float, const char*>> marks) {
    const int N = UiState::PREVIEW_BINS;
    DrawRectangleRec(r, bg);
    float bw = r.width / N;
    for (int i = 0; i < N; i++) {
        if (bins[i] <= 0) continue;
        float h = std::max(1.0f, bins[i] * (r.height - S(ui, 6)));
        DrawRectangleV({ r.x + i * bw + 0.5f, r.y + r.height - h }, { std::max(1.0f, bw - 1), h }, Fade(ink, 0.55f));
    }
    DrawLineV({ r.x, r.y + r.height }, { r.x + r.width, r.y + r.height }, line);
    auto px = [&](float v) { return r.x + (v + range) / (2 * range) * r.width; };
    for (auto& [v, label] : marks) {
        float x = std::round(px(v));
        DrawLineV({ x, r.y }, { x, r.y + r.height }, Fade(accent, 0.7f));
        text(ui, label, x + S(ui, 4), r.y + S(ui, 2), accent, true);
    }
    float ly = r.y + r.height + S(ui, 4);
    text(ui, TextFormat("%.1f", -range), r.x, ly, faint, true);
    text_right(ui, TextFormat("+%.1f", range), r.x + r.width, ly, faint, true);
    const char* z = "0";
    text(ui, z, px(0) - tw(ui, z, true) / 2, ly, faint, true);
}

// linha selecionável: marcador redondo + nome + descrição
static bool option_row(const UiState& ui, Rectangle r, const char* name, const char* desc, bool selected) {
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    if (selected)   DrawRectangleRec(r, raised);
    else if (hover) DrawRectangleRec(r, Fade(raised, 0.6f));
    if (selected)   DrawRectangle((int)r.x, (int)r.y, 2, (int)r.height, accent);

    float cx = r.x + S(ui, 16), cy = r.y + r.height / 2;
    float rad = std::max(4.0f, S(ui, 5));
    DrawRing({ cx, cy }, rad - 1, rad, 0, 360, 24, selected ? accent : faint);
    if (selected) DrawCircleV({ cx, cy }, rad - 3, accent);

    float tx = cx + rad + S(ui, 12);
    float block = ui.text_size + S(ui, 3) + ui.small_size;
    float ty = r.y + (r.height - block) / 2 - 1;
    text(ui, name, tx, ty, selected ? ink : muted);
    text(ui, desc, tx, ty + ui.text_size + S(ui, 3), faint, true);
    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void draw_ops_modal(UiState& ui, Config& cfg) {
    OperatorParams& ops = cfg.ops;
    update_previews(ui, ops);

    DrawRectangle(0, 0, ui.sw, ui.sh, Fade(bg, 0.72f));

    float pad = S(ui, 24), gap = S(ui, 28);
    float w = std::min(S(ui, 800), ui.sw - 2 * S(ui, 16));
    float colw = (w - 2 * pad - gap) / 2;
    float rowh = S(ui, 44);
    float chart_h = S(ui, 84);
    // altura: cabeçalho + 5 opções + parâmetros (3 linhas) + prévia + rodapé
    float h = pad + ui.text_size + ui.small_size + S(ui, 26)
            + 5 * rowh + S(ui, 18) + 3 * S(ui, ROW) + ui.small_size + S(ui, 18)
            + ui.small_size + S(ui, 8) + chart_h + ui.small_size + S(ui, 8)
            + S(ui, 26) + S(ui, 30) + pad;
    h = std::min(h, ui.sh - 2 * S(ui, 16));
    Rectangle m = { std::round((ui.sw - w) / 2), std::round((ui.sh - h) / 2), w, h };

    // clique fora fecha
    bool just = ui.ops_just_opened;
    ui.ops_just_opened = false;
    if (!just && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(GetMousePosition(), m)) {
        ui.ops_open = false;
        return;
    }

    DrawRectangleRec(m, surface);
    DrawRectangleLinesEx(m, 1, line);

    float x0 = m.x + pad, x1 = x0 + colw + gap, y = m.y + pad;
    text(ui, "Genetic operators", x0, y, ink);
    text_right(ui, "Esc to close", m.x + m.width - pad, y + 2, faint, true);
    y += ui.text_size + S(ui, 4);
    text(ui, "How parents are combined and how children are perturbed. Applies from the next generation.",
         x0, y, faint, true);
    y += ui.small_size + S(ui, 22);

    // separador vertical entre as colunas
    float sepx = x0 + colw + gap / 2;
    DrawLineV({ sepx, y }, { sepx, m.y + m.height - pad - S(ui, 44) }, line);

    // ---------- coluna esquerda: crossover ----------
    Cursor l = { x0, y, colw };
    text(ui, "Crossover", l.x, l.y, muted, true);
    l.y += ui.small_size + S(ui, 8);
    for (int i = 0; i < (int)CrossoverType::COUNT; i++) {
        auto t = (CrossoverType)i;
        if (option_row(ui, { l.x, l.y, l.w, rowh - S(ui, 2) }, crossover_name(t), crossover_desc(t), ops.crossover == t))
            ops.crossover = t;
        l.y += rowh;
    }
    l.y += S(ui, 10);
    switch (ops.crossover) {
        case CrossoverType::BLX:
            row_double(ui, l, "Alpha", &ops.blx_alpha, 0.0, 1.0, "%.2f");
            text(ui, "Range widened by alpha x |p1 - p2| on each side", l.x, l.y, faint, true);
            break;
        case CrossoverType::SBX:
            row_double(ui, l, "Eta", &ops.sbx_eta, 1.0, 40.0, "%.1f");
            text(ui, "Low eta spreads children, high eta keeps them near the parents", l.x, l.y, faint, true);
            break;
        default:
            text(ui, "No parameters", l.x, l.y + (S(ui, ROW) - ui.small_size) / 2, faint, true);
            break;
    }

    // ---------- coluna direita: mutação ----------
    Cursor rc = { x1, y, colw };
    text(ui, "Mutation", rc.x, rc.y, muted, true);
    rc.y += ui.small_size + S(ui, 8);
    for (int i = 0; i < (int)MutationType::COUNT; i++) {
        auto t = (MutationType)i;
        if (option_row(ui, { rc.x, rc.y, rc.w, rowh - S(ui, 2) }, mutation_name(t), mutation_desc(t), ops.mutation == t))
            ops.mutation = t;
        rc.y += rowh;
    }
    rc.y += rowh + S(ui, 10);   // alinha com a 5ª opção da esquerda
    switch (ops.mutation) {
        case MutationType::Original:   row_double(ui, rc, "Strength (m)", &ops.original_strength, 0.01, 1.0, "%.2f"); break;
        case MutationType::Polynomial: row_double(ui, rc, "Eta", &ops.poly_eta, 1.0, 100.0, "%.0f");
                                       row_double(ui, rc, "Max step", &ops.poly_scale, 0.05, 2.0, "%.2f"); break;
        case MutationType::Gaussian:   row_double(ui, rc, "Sigma", &ops.gauss_sigma, 0.01, 1.0, "%.2f"); break;
        case MutationType::Cauchy:     row_double(ui, rc, "Gamma", &ops.cauchy_gamma, 0.01, 1.0, "%.2f"); break;
        default: break;
    }
    ops.expected_mut_genes = std::min(ops.expected_mut_genes, (double)ui.genome_size);
    row_double(ui, rc, "Genes per child", &ops.expected_mut_genes, 0, ui.genome_size,
               TextFormat("%%.2f / %d", ui.genome_size));
    ops.expected_mut_genes = std::round(ops.expected_mut_genes * 100) / 100;
    double prob = ui.genome_size > 0 ? ops.expected_mut_genes / ui.genome_size : 0;
    text(ui, TextFormat("Each gene mutates with p = %.2f / %d = %.1f%%", ops.expected_mut_genes, ui.genome_size, prob * 100),
         rc.x, rc.y, faint, true);

    // ---------- prévias alinhadas ----------
    float py = y + ui.small_size + S(ui, 8) + 5 * rowh + S(ui, 10) + 3 * S(ui, ROW) + ui.small_size + S(ui, 18);
    text(ui, "Child gene for parents at -0.5 and +0.5", x0, py, faint, true);
    draw_histogram(ui, { x0, py + ui.small_size + S(ui, 8), colw, chart_h }, ui.cx_bins, CX_RANGE,
                   { { PARENT_A, "p1" }, { PARENT_B, "p2" } });
    text(ui, ops.mutation == MutationType::Original ? "Mutation step for a gene at 0.5" : "Mutation step",
         x1, py, faint, true);
    if (ui.mut_outside > 0.005f)
        text_right(ui, TextFormat("%.1f%% beyond +/-1", ui.mut_outside * 100), x1 + colw, py, faint, true);
    draw_histogram(ui, { x1, py + ui.small_size + S(ui, 8), colw, chart_h }, ui.mut_bins, MUT_RANGE, { { 0.0f, "" } });

    // ---------- rodapé ----------
    float fy = m.y + m.height - pad - S(ui, 30);
    DrawLineV({ m.x, fy - S(ui, 14) }, { m.x + m.width, fy - S(ui, 14) }, line);
    text(ui, TextFormat("Now: %s crossover, %s mutation, %.2f genes per child",
                        crossover_name(ops.crossover), mutation_name(ops.mutation), ops.expected_mut_genes),
         x0, fy + (S(ui, 30) - ui.small_size) / 2, muted, true);
    float bw = tw(ui, "Done") + S(ui, 36);
    if (button(ui, { m.x + m.width - pad - bw, fy, bw, S(ui, 30) }, "Done", true)) ui.ops_open = false;
}

// --- público ---------------------------------------------------------------------------------
void ui_draw_background(const UiState& ui) {
    ClearBackground(bg);
    DrawTexturePro(ui.stars.texture, { 0, 0, (float)ui.world_w, -(float)ui.world_h }, ui.viewport, { 0, 0 }, 0, WHITE);
    DrawRectangleLinesEx({ ui.viewport.x - 1, ui.viewport.y - 1, ui.viewport.width + 2, ui.viewport.height + 2 }, 1, line);
}

static void draw_toast(const UiState& ui, float cx) {
    if (ui.toast.empty() || GetTime() >= ui.toast_until) return;
    float w = tw(ui, ui.toast.c_str()) + S(ui, 28);
    float h = ui.text_size + S(ui, 18);
    Rectangle t = { cx - w / 2, ui.sh - h - S(ui, 24), w, h };
    panel(t);
    text(ui, ui.toast.c_str(), t.x + S(ui, 14), t.y + (h - ui.text_size) / 2 - 1, ink);
}

void ui_draw_overlay(UiState& ui, Config& cfg, const World* w0) {
    ui.patience = cfg.stagnation_patience;
    const bool sandbox = ui.screen == Screen::Sandbox;
    const bool turbo = cfg.turbo && !sandbox;   // o ambiente interativo sempre desenha
    if (turbo) {
        const char* s = "Turbo: rendering paused";
        float x = ui.viewport.x + (ui.viewport.width - tw(ui, s)) / 2;
        text(ui, s, x, ui.viewport.y + ui.viewport.height / 2 - ui.text_size / 2, faint);
    } else if (cfg.paused) {
        text(ui, "Paused", ui.viewport.x + S(ui, 14), ui.viewport.y + S(ui, 12), muted);
    }

    if (ui.ops_open) GuiLock();   // o modal captura toda a interação
    if (!sandbox) draw_graph(ui);
    if (w0 && cfg.show_network && !turbo) draw_network(ui, w0);
    draw_sidebar(ui, cfg);
    draw_topbar(ui, cfg, w0);
    if (ui.ops_open) { GuiUnlock(); draw_ops_modal(ui, cfg); }

    draw_toast(ui, ui.viewport.x + ui.viewport.width / 2);
}

// --- tela inicial ----------------------------------------------------------------------------
static void wrap_text(const UiState& ui, const char* s, float x, float& y, float w, Color c, bool small) {
    // quebra simples por palavras
    std::string line_s, word;
    float lh = (small ? ui.small_size : ui.text_size) + S(ui, 5);
    auto flush = [&]() { if (!line_s.empty()) { text(ui, line_s.c_str(), x, y, c, small); y += lh; line_s.clear(); } };
    for (const char* p = s;; p++) {
        if (*p == ' ' || *p == '\n' || *p == 0) {
            std::string cand = line_s.empty() ? word : line_s + " " + word;
            if (!word.empty() && tw(ui, cand.c_str(), small) > w) { flush(); cand = word; }
            if (!word.empty()) line_s = cand;
            word.clear();
            if (*p == '\n') flush();
            if (*p == 0) break;
        } else word += *p;
    }
    flush();
}

void ui_draw_start(UiState& ui) {
    ClearBackground(bg);
    DrawTexturePro(ui.stars.texture, { 0, 0, (float)ui.world_w, -(float)ui.world_h },
                   { 0, 0, (float)ui.sw, (float)ui.sh }, { 0, 0 }, 0, Fade(WHITE, 0.6f));

    struct Card { FitnessMode mode; const char* title; const char* desc; };
    static const Card cards[] = {
        { FitnessMode::Exploration, "Explorer",
          "Robots score by entering map cells they have not visited recently, facing where they go. "
          "Survival multiplies the points; every collision costs.\n"
          "Sensors: speed, alignment, 5 rays.\n"
          "Stagnation rebuilds the population." },
        { FitnessMode::Corners, "Corners",
          "All robots chase the same 4 goals in the corners, in sequence. "
          "Score: speed x alignment (reversing costs) x (1 - 0.15 x collisions) + 10000 per goal.\n"
          "Extra sensors: direction and alignment to the goal.\n"
          "Genocide every 60 generations." },
        { FitnessMode::OwnGoal, "Own goal",
          "Each robot draws its own goal 300 px away and gets a new one on reaching it. "
          "Score: speed x alignment x (1 - 0.15 x collisions) + 5000 x alignment per goal.\n"
          "Extra sensors: distance and direction to the goal. Turning needs activation above 0.3.\n"
          "Genocide every 100 generations." },
    };
    const int N = 3;

    float pad = S(ui, 22);
    float cw = std::min(S(ui, 380), (ui.sw - 2 * S(ui, 40) - (N - 1) * pad) / N);
    float ch = std::min(S(ui, 430), ui.sh * 0.6f);
    float total = N * cw + (N - 1) * pad;
    float x0 = (ui.sw - total) / 2;
    float y0 = std::max(S(ui, 150), (ui.sh - ch) / 2 - S(ui, 20));

    const char* title = "SparkRobots";
    text(ui, title, (ui.sw - tw(ui, title)) / 2, y0 - S(ui, 92), accent);
    const char* sub = "Choose how the robots evolve";
    text(ui, sub, (ui.sw - tw(ui, sub)) / 2, y0 - S(ui, 62), muted);
    DrawLine((int)x0, (int)(y0 - S(ui, 28)), (int)(x0 + total), (int)(y0 - S(ui, 28)), line);

    GuiSetFont(ui.font);
    GuiSetStyle(DEFAULT, TEXT_SIZE, (int)ui.text_size);

    // linha de ações: Continue / New run / Sandbox
    auto actions = [&](FitnessMode m, float x, float y, float w) {
        const SaveInfo& s = ui.saves[(int)m];
        float gap = S(ui, 6), bh = S(ui, 30);
        float bw = (w - 2 * gap) / 3;
        if (!s.exists) GuiDisable();
        if (button(ui, { x, y, bw, bh }, "Continue", s.exists)) { ui.start_action = StartAction::Continue; ui.start_mode = (int)m; }
        GuiEnable();
        if (button(ui, { x + bw + gap, y, bw, bh }, "New run")) { ui.start_action = StartAction::NewRun; ui.start_mode = (int)m; }
        if (!s.exists) GuiDisable();
        if (button(ui, { x + 2 * (bw + gap), y, bw, bh }, "Sandbox")) { ui.start_action = StartAction::Sandbox; ui.start_mode = (int)m; }
        GuiEnable();
    };
    auto save_line = [&](FitnessMode m) {
        const SaveInfo& s = ui.saves[(int)m];
        return s.exists ? TextFormat("Save: generation %d, %d bots", s.generation, s.bot_count) : "No save: starts from scratch";
    };

    for (int i = 0; i < N; i++) {
        Rectangle r = { x0 + i * (cw + pad), y0, cw, ch };
        bool hover = CheckCollisionPointRec(GetMousePosition(), r);
        DrawRectangleRec(r, Fade(surface, 0.96f));
        DrawRectangleLinesEx(r, 1, hover ? faint : line);
        float ix = r.x + S(ui, 20), iw = r.width - S(ui, 40);
        float y = r.y + S(ui, 18);
        text(ui, cards[i].title, ix, y, ink);
        text_right(ui, TextFormat("%d inputs", mode_inputs(cards[i].mode)), ix + iw, y + S(ui, 2), faint, true);
        y += ui.text_size + S(ui, 16);
        wrap_text(ui, cards[i].desc, ix, y, iw, muted, true);

        float by = r.y + r.height - S(ui, 20) - S(ui, 30);
        const SaveInfo& s = ui.saves[(int)cards[i].mode];
        text(ui, save_line(cards[i].mode), ix, by - ui.small_size - S(ui, 14), s.exists ? ink : faint, true);
        actions(cards[i].mode, ix, by, iw);
    }

    // modo Speed (fitness original do Edu): linha discreta abaixo dos cards
    float sy = y0 + ch + S(ui, 22);
    Rectangle sr = { x0, sy, total, S(ui, 50) };
    DrawRectangleRec(sr, Fade(surface, 0.9f));
    DrawRectangleLinesEx(sr, 1, line);
    float ty = sr.y + (sr.height - ui.text_size) / 2 - 1;
    text(ui, "Speed", sr.x + S(ui, 20), ty, ink);
    float lx = sr.x + S(ui, 20) + tw(ui, "Speed") + S(ui, 16);
    text(ui, "speed x alignment only", lx, ty + S(ui, 2), faint, true);
    lx += tw(ui, "speed x alignment only", true) + S(ui, 20);
    text(ui, save_line(FitnessMode::Speed), lx, ty + S(ui, 2), muted, true);
    float aw = std::min(S(ui, 330), total * 0.4f);
    actions(FitnessMode::Speed, sr.x + sr.width - S(ui, 10) - aw, sr.y + (sr.height - S(ui, 30)) / 2, aw);

    const char* note = "Progress is saved automatically every generation, one file per mode (src/saves).";
    text(ui, note, (ui.sw - tw(ui, note, true)) / 2, sr.y + sr.height + S(ui, 18), faint, true);
    const char* warn = "New run replaces that mode's save when its first generation ends.";
    text(ui, warn, (ui.sw - tw(ui, warn, true)) / 2, sr.y + sr.height + S(ui, 18) + ui.small_size + S(ui, 6), faint, true);

    draw_toast(ui, ui.sw / 2.0f);
}
