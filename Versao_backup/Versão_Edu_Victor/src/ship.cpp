#include "ship.hpp"
#include <raymath.h>
#include <cmath>
#include <functional>
#include <algorithm>
#include "palette.hpp"

using namespace std;

enum class SensorType {
    Speed,
    Alignment,
    
    // Sensores de Proximidade (Raycasts)
    Ray_Left90,   // Esquerda total
    Ray_Left45,   // Diagonal Esquerda
    Ray_Front,    // Frente
    Ray_Right45,  // Diagonal Direita
    Ray_Right90,  // Direita total
    
    COUNT
};

// constructor -----------------------------------------------------------------------------
Ship::Ship(float x, float y, int window_w, int window_h, Texture2D& ship_tex, unsigned int id, std::function<void(void)> callback)
: Entity(x,y,window_w,window_h,ship_tex,id,callback)
{
    acceleration           = 0.4;
    angular_acceleration   = 0.01;
    angular_drag           = 0.95;
    max_angular_velocity   = 0.1;
    collisionradius        = 25;
    drag                   = 0.98;
    type                   = 0;
    score                  = 0;
    desired_movement_accumulator = 0;
    ray_max_dist           = 150;
    killable               = false;
    is_best                = false;
    ray_sensors.fill(0.0f);

    explore_cols = (int)std::ceil(window_w / EXPLORE_CELL) + 1;
    int rows     = (int)std::ceil(window_h / EXPLORE_CELL) + 1;
    last_visit.assign((size_t)explore_cols * rows, -EXPLORE_FRESH - 1);
}


// methods ----------------------------------------------------------------------------------
InputArray Ship::scan_inputs(){
    InputArray output = {false,false,false,false};
    if(IsKeyDown(KEY_DOWN))  output[0] = true;
    if(IsKeyDown(KEY_UP))    output[1] = true;
    if(IsKeyDown(KEY_RIGHT)) output[2] = true;
    if(IsKeyDown(KEY_LEFT))  output[3] = true;
    return output;
}

void Ship::movement(const InputArray& inputs){
    // rotate right
    if (inputs[2]) angularvelocity += angular_acceleration;
    
    // rotate left
    if (inputs[3]) angularvelocity -= angular_acceleration;
    
    // thrust forward
    if (inputs[1]){
        speeds.x += acceleration*cosf(facing_angle);
        speeds.y += acceleration*sinf(facing_angle);
    }
    
    // thrust backward
    if (inputs[0]){
        speeds.x -= 0.5*acceleration*cosf(facing_angle);
        speeds.y -= 0.5*acceleration*sinf(facing_angle);
    }
}

void Ship::update()
{   
    if(!active) return;
    Entity::update();
    
    if(coll_count > 4 && killable == false){
        killable = true;
    }

    tick_count++;
    if(type == 0) movement(scan_inputs());
    angularvelocity *= angular_drag;
    speeds = { speeds.x*(float)drag, speeds.y*(float)drag };

    //cap ship angular velocity
    if(angularvelocity > max_angular_velocity) angularvelocity = max_angular_velocity;
    if(angularvelocity < -max_angular_velocity) angularvelocity = -max_angular_velocity;

    if(fitness_mode == 1){
        // original: premia velocidade alinhada (inclusive girando em círculos no lugar)
        desired_movement_accumulator += abs_speed*alignment_coefficient;
        score = desired_movement_accumulator*(1-0.15*coll_count);
        if(score < 0) score = 0;
    } else {
        // exploração: pontos ao entrar numa célula não visitada nos últimos EXPLORE_FRESH ticks,
        // Girar no lugar não rende nada; morrer cedo perde todos os pontos futuros.
        int cx = std::clamp((int)(position.x / EXPLORE_CELL), 0, explore_cols - 1);
        int cy = std::max(0, (int)(position.y / EXPLORE_CELL));
        size_t cell = std::min(last_visit.size() - 1, (size_t)cy * explore_cols + cx);
        // vale mais quando a nave entra olhando para onde vai (alinhamento ~1);
        // derivar girando entra com alinhamento aleatório e rende bem menos
        if(tick_count - last_visit[cell] > EXPLORE_FRESH){
            fresh_cells++;
            explore_points += std::max(0.0f, alignment_coefficient);
        }
        last_visit[cell] = tick_count;
        // multiplicado pela fração da geração sobrevivida: correr e morrer cedo não compensa
        float survived = std::min(1.0f, (float)tick_count / std::max(1, gen_duration));
        score = EXPLORE_POINTS * explore_points * survived - COLLISION_COST * coll_count;
    }

    // grava o rastro a cada 3 ticks
    if(tick_count % 3 == 0){
        trail[trail_head] = position;
        trail_head = (trail_head + 1) % TRAIL_LEN;
        if(trail_count < TRAIL_LEN) trail_count++;
    }
}

void Ship::DrawTrail(Color c) const {
    if(!active || trail_count < 2) return;
    // do mais antigo para o mais novo, com alpha crescente
    int start = (trail_head - trail_count + TRAIL_LEN) % TRAIL_LEN;
    Vector2 prev = trail[start];
    for(int k = 1; k < trail_count; k++){
        Vector2 cur = trail[(start + k) % TRAIL_LEN];
        float t = (float)k / trail_count;
        DrawLineEx(prev, cur, 1.0f + 1.5f*t, Fade(c, 0.22f*t));
        prev = cur;
    }
    DrawLineEx(prev, position, 2.5f, Fade(c, 0.22f));
}


void Ship::reset_sensors() {
    ray_sensors.fill(0.0f);
}

void Ship::sense_walls() {
    if (!active) return;
    float angles[] = { -90, -45, 0, 45, 90 };
    
    // Loop pelos 5 sensores
    for(int i = 0; i < NUM_RAYS; i++) {
        float ang_rad = facing_angle + angles[i] * DEG2RAD;
        
        // Vetor direção do raio
        float dx = cosf(ang_rad);
        float dy = sinf(ang_rad);

        // Evita divisão por zero
        if (abs(dx) < 0.0001f) dx = 0.0001f;
        if (abs(dy) < 0.0001f) dy = 0.0001f;

        float dist_wall = ray_max_dist * 2.0f; // Começa com valor alto (longe)

        // --- Matemática de Intersecção Ray-Box (AABB) ---
        
        // 1. Checa paredes Verticais (X)
        if (dx > 0) {
            // Raio indo para direita -> Distância até screenWidth
            float d = (screenWidth - position.x) / dx;
            if (d < dist_wall) dist_wall = d;
        } else {
            // Raio indo para esquerda -> Distância até 0
            float d = (0 - position.x) / dx;
            if (d < dist_wall) dist_wall = d;
        }

        // 2. Checa paredes Horizontais (Y)
        if (dy > 0) {
            // Raio indo para baixo -> Distância até screenHeight
            float d = (screenHeight - position.y) / dy;
            if (d < dist_wall) dist_wall = d;
        } else {
            // Raio indo para cima -> Distância até 0
            float d = (0 - position.y) / dy;
            if (d < dist_wall) dist_wall = d;
        }

        // --- Processa o sinal do sensor ---
        
        // Se a parede está dentro do alcance da visão
        if (dist_wall < ray_max_dist) {
            // Inverte para input neural (1.0 = muito perto, 0.0 = longe/sem nada)
            float signal = 1.0f - (dist_wall / ray_max_dist);
            
            // Clamping
            if (signal < 0) signal = 0;
            if (signal > 1) signal = 1;

            // O sensor pega o MAIOR perigo (seja parede ou asteroide que já foi calculado)
            if (signal > ray_sensors[i]) {
                ray_sensors[i] = signal;
            }
        }
    }
}

void Ship::update_sensor_with_entity(Entity* other) {
    if (!active || !other->active) return;

    Vector2 to_obj = { other->get_position().x - position.x, other->get_position().y - position.y };
    float dist_sq = to_obj.x * to_obj.x + to_obj.y * to_obj.y;
    
    // if the object's closest possible edge is beyond our max ray distance, skip it
    float max_reach = ray_max_dist + other->get_collRadius();
    if (dist_sq > max_reach * max_reach) return;

    float sensor_angles_deg[5] = {-90.0f, -45.0f, 0.0f, 45.0f, 90.0f};
    
    // Check intersection for each of the 5 sensor rays
    for (int i = 0; i < 5; ++i) {
        // 1. Calculate the actual world angle and direction of this specific ray
        float ray_angle = facing_angle + (sensor_angles_deg[i] * (PI / 180.0f));
        Vector2 ray_dir = { cosf(ray_angle), sinf(ray_angle) };
        
        // 2. Project the vector pointing to the object onto the ray's direction vector
        // This finds the closest point on the ray's infinite line to the object's center
        float tca = (to_obj.x * ray_dir.x) + (to_obj.y * ray_dir.y);
        
        // 3. If tca is negative, the object's center is behind the ship.
        // We only care if we are somehow spawned *inside* the object's radius.
        if (tca < 0.0f && dist_sq > (other->get_collRadius() * other->get_collRadius())) {
            continue; 
        }
        
        // 4. Calculate the perpendicular distance squared from the object's center to the ray
        float d2 = dist_sq - (tca * tca);
        float radius_sq = other->get_collRadius() * other->get_collRadius();
        
        // 5. If that distance is greater than the radius, the ray misses the circle completely
        if (d2 > radius_sq) {
            continue; 
        }
        
        // 6. The ray hits! Calculate the exact distance to the circle's surface
        float thc = sqrtf(radius_sq - d2); // Distance from the projected center to the edge
        float dist_to_surface = tca - thc; 
        
        // If we are currently inside the object, distance to surface is 0
        if (dist_to_surface < 0.0f) {
            dist_to_surface = 0.0f;
        }

        // If the surface is further than the sensor can see, ignore it
        if (dist_to_surface > ray_max_dist) {
            continue;
        }

        // 7. Calculate the signal strength (1.0 = touching, 0.0 = at max distance)
        float signal = 1.0f - (dist_to_surface / ray_max_dist);
        
        if (signal < 0.0f) signal = 0.0f;
        if (signal > 1.0f) signal = 1.0f;

        // 8. Apply the signal if it's the strongest one we've seen so far on this sensor
        if (signal > ray_sensors[i]) {
            ray_sensors[i] = signal;
        }
    }
}

void Ship::getSensors(SensorArray& s) const {
    s[(int)SensorType::Speed]       = abs_speed/20.0f + 0.01f;       // Speed divided by 20.0 for normalization
    s[(int)SensorType::Alignment]   = alignment_coefficient;
    s[(int)SensorType::Ray_Left90]  = ray_sensors[0];
    s[(int)SensorType::Ray_Left45]  = ray_sensors[1];
    s[(int)SensorType::Ray_Front]   = ray_sensors[2];
    s[(int)SensorType::Ray_Right45] = ray_sensors[3];
    s[(int)SensorType::Ray_Right90] = ray_sensors[4];
}


void Ship::DrawExtra(){
    if(!active) return;

    Entity::DrawExtra();

    // raios de visão: traço fino até o limite, ponto no obstáculo detectado
    float angles[] = { -90, -45, 0, 45, 90 };
    for(int i=0; i<NUM_RAYS; i++) {
        float val = ray_sensors[i];
        float ang_rad = facing_angle + angles[i] * DEG2RAD;
        Vector2 dir = { cosf(ang_rad), sinf(ang_rad) };

        if(val > 0) {
            Vector2 hit = { position.x + dir.x * ray_max_dist * (1.0f - val),
                            position.y + dir.y * ray_max_dist * (1.0f - val) };
            Color c = Fade(pal::accent, 0.45f + 0.5f*val);
            DrawLineV(position, hit, c);
            DrawCircleV(hit, 2.5f, c);
        } else {
            Vector2 end = { position.x + dir.x * ray_max_dist, position.y + dir.y * ray_max_dist };
            DrawLineV(position, end, Fade(pal::ink, 0.06f));
        }
    }

    DrawText(TextFormat("%.0f pts | %d col", score, coll_count), position.x + 22, position.y + 18, (int)debug_text_size, pal::muted);
}
