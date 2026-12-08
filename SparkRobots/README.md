## SparkRobots
Based on `Versão_Edu_Victor` (interface, network, operators, logs), with the goal modes of the two original versions (`Asteroids_Evo-main (1)` and `Versão que cada robô tem uma meta própria`), the interactive environment of `Versão Menu`, and an automatic save per mode.

### Training modes
Chosen on the start screen (or under "Restart required" in the settings panel).

| Mode | Score | Extra sensors | Genocide (default) |
|---|---|---|---|
| **Explorer** | fresh cells x alignment x survival - 15 per collision | none (7 inputs) | off |
| **Speed** | speed x alignment x (1 - 0.15 x collisions) | none (7 inputs) | off |
| **Corners** | Speed + 10000 per corner reached, 4 fixed corners in sequence | direction and alignment to the goal (9 inputs) | every 60 gen: champion + random genes (`genocidio`) |
| **Own goal** | Speed + 5000 x alignment per goal; a new goal is drawn 300 px away | distance and direction to the goal (9 inputs); turning needs activation > 0.3 | every 100 gen: champion + children of random parents (`genocidio1`) |

Corners and Own goal use the score, rewards and penalties of the original versions (reversing has negative alignment and costs points). They start with a 1000-tick generation and 6 hidden neurons, both editable. The genocide interval is a slider in the Evolution section (0 = off) and works alongside the stagnation reset.

### Save
Every mode saves itself automatically at the end of each generation, when going back to the menu and when the window is closed, in `src/saves/population_<explore|speed|corners|owngoal>.txt` (population, histories, graph and settings). The file is written to a `.tmp` and then renamed, so a crash never corrupts it. "New run" only replaces a mode's save after its first generation ends.

### Sandbox
"Sandbox" (top bar, or the card of a mode with a save) puts the **champion of that mode** alone in an endless world where it does not die:
- Corners / Own goal: left click drops food, chased in click order.
- Explorer / Speed (no goal sensors): left click places a still asteroid to test dodging.
- Right click removes an asteroid; drag a `best_genome.txt` onto the window to load another genome of the same mode.

### Where each difference lives in the code
- `config.hpp`: modes, inputs per mode, mode defaults, genocide type
- `neuralnet.cpp`: inputs per layout and the rotation threshold
- `ship.cpp`: goals, scoring per mode, goal sensors, food mode
- `world.cpp`: corner goals and the sandbox helpers
- `evolution.cpp`: genocide in `repopulation`
- `persistence.cpp`: save files
- `ui.cpp` / `main.cpp`: start screen, sandbox, screens

### Tests
From `tests/` (MSYS2 UCRT64 shell on Windows):
```
g++ -std=c++20 -O2 -I../raylib/include -I../src sim_test.cpp ../src/ship.cpp ../src/entity.cpp ../src/world.cpp ../src/asteroid.cpp ../src/bot.cpp ../src/rng.cpp ../src/spatial_hash.cpp ../src/neuralnet.cpp ../src/evolution.cpp ../src/operators.cpp ../src/persistence.cpp -L../raylib/lib -lraylib -lgdi32 -lwinmm -o sim_test && ./sim_test
```
`ui_shot.cpp` renders the start, training and sandbox screens to PNGs in a hidden window.

## Asteroids_Evo
The goal of this project is to create an Asteroids-like game using a simplified self-developed physics engine, and implement an [Evolutionary Algorithm](https://en.wikipedia.org/wiki/Evolutionary_algorithm) to teach an AI to play the game on its own, learning to move forward while avoiding collisions. Developed in C++. Graphics done using [Raylib](https://github.com/raysan5/raylib).

<img width="796" height="494" alt="image" src="https://github.com/user-attachments/assets/7b834b96-6501-46de-839e-0d390e987a4d" />

This project is ongoing and in development.

## How to run
**To compile and run on Windows:** Install either [w64devkit](https://github.com/skeeto/w64devkit), [Windows Terminal](https://github.com/microsoft/terminal) or a similar tool. Navigate to the /src directory, and use ``'make run'``. (If using Windows Terminal, make sure to have OpenGL installed)

**To compile and run on Linux:** Navigate to the /src directory, and use ``'make run'``.
Make sure you have the ``libgl1-mesa-dev`` package installed. If you don't, install it using ``'sudo apt install libgl1-mesa-dev'``.

## How it works

### Robots
Robots piloting spaceships must learn to dodge asteroids and other spaceships in an Asteroids-like simulated space environment. A simple physics engine is implemented to run this simulation. You can also play the game yourself by ticking the "Player" checkbox in the settings panel. Your ship will spawn at the start of the next generation, and can be controlled with the arrow keys. 

Robots are given spaceships which they can control with the same method as the player. During a game tick, the robot must choose whether to send a forward, backward, left or right input. They can also choose to press multiple inputs simultaneously. A generation lasts for a predetermined amount of game ticks, after which the robots will reproduce to evolve. See the evolution section for more details on this.

The robots can sense the world around them through a series of 7 sensors, divided into: 5 sensors that allow them to see the distance to the closest object in 5 directions (raycasts directed foward, left, right, forward-left, and forward-right), one sensor that tells it it's own speed, and one sensor that tells it how aligned its facing direction is with its movement direction (so that it can know if it's moving forward or drifting sideways).

By default, robots are implemented as single [Perceptrons](https://en.wikipedia.org/wiki/Perceptron). A multilayer perceptron (one hidden tanh layer) can be enabled in the settings panel. Each robot has a set of 32 genes; The first 28 serve as weights for the values obtained from the sensors, and the last 4 serve as thresholds for output activation. 

During each game tick, each robot makes the choice of pressing or not an input by taking the values measured from the 7 sensors, multiplying them by the value in the corresponding weight gene, adding them together, and comparing this result against the value in the corresponding threshold gene. If the threshold is crossed, they will press that input, otherwise, they will not.

<img width="630" height="289" alt="image" src="https://github.com/user-attachments/assets/afa3737f-bf43-4f84-9270-97480db76d11" />

*Diagram showing the artificial neuron currently implemented. Sourced from Wikipedia.*

### Evolution
In the first generation, the robots are given randomly generated float values for their genes.

A generation consists of a predetermined amount of game ticks to be simulated. Each simulation begins with a predetermined amount of ships and asteroids, scattered around the screen randomly. During the simulation, robots will earn score by moving forward, and lose score for colliding with asteroids, other ships, or screen edges. To reduce luck as a factor in scoring, each generation simulates 8 worlds in parallel with different randomized starting conditions. Each robot is then given its final score through the average of its performance in all simulations, discarding the best and worst scores (trimmed average).

At the end of a generation, child robots will be generated. For each child, two parents are chosen through a [2's Tournament selection](https://en.wikipedia.org/wiki/Tournament_selection), and they will reproduce sexually. In this case, sexual reproduction means that to generate a child's genome, each child gene is obtained by taking the average of the parent's genes, then applying mutations (a variation of +- 25% in addition to a random flat value) to a random number of genes.

In addition, the best-performing robot will also have a clone of it inserted into the next generation, with no changes to the genome.

After this is done, the new generation will have been built, populated by one clone of the previous best individual and the rest of the invididuals generated using the sexual reproduction method. This new population is then evaluated with the same simulation method, and the selection and reproduction method is applied again, repeating this process ad infinitum.

*todo: 2's tournament diagram here*

The idea is that robots with higher scores will get to reproduce more often, thus propagating their genes, while random mutations allow them to randomly explore new stategies. Over time, the average score of the population should increase, which can be seen in the fitness graph shown in the program. As more generations pass, the robots should get increasingly better at dodging obstacles on their own. 

## TO-DO list
- [x] Improve GUI for choosing parameters/settings during runtime
- [x] Better documentation (see [DOCUMENTACAO.md](DOCUMENTACAO.md), pt-BR)
- [x] Better logging of evolution data (`src/logs/run_*/generations.csv`)
- [x] More advanced neural networks to evolve (optional MLP with a hidden layer)
- [x] More advanced/optimized physics (flat spatial grid, batched multithreading)
- [ ] Dynamic selective pressure
