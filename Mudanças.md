# Mudanças propostas para o SparkRobots

Revisão do código do SparkRobots, com melhorias para fazer depois. Nenhuma delas foi aplicada ainda.

## O que é o SparkRobots

O SparkRobots é uma cópia do `Versão_Edu_Victor` com:

- quatro modos de treino: Explore, Speed, Corners e Own goal;
- pontuação e genocídio das versões originais nos modos Corners e Own goal;
- save automático por modo, gravado a cada geração;
- um sandbox (ambiente interativo) para testar o campeão de cada modo.

A revisão considerou o uso real: uma pessoa rodando o programa no próprio computador.

## Resumo

| # | Prioridade | Problema | Arquivo |
|---|---|---|---|
| 1 | Corrigir antes de continuar | "Restart evolution" pode apagar o save de outro modo | `src/main.cpp`, `src/ui.cpp` |
| 2 | Vale corrigir | Arquivo inválido derruba o programa | `src/main.cpp`, `src/persistence.cpp` |
| 3 | Vale corrigir | O genocídio cria genes numa faixa diferente do resto | `src/evolution.cpp` |
| 4 | Vale corrigir | O sandbox muda configurações do treino | `src/main.cpp`, `src/ui.cpp` |
| 5 | Opcional | A tela inicial lê o save inteiro para mostrar 3 números | `src/persistence.cpp` |
| 6 | Opcional | A leitura do `best_genome.txt` está em `main.cpp`, sem teste | `src/main.cpp` |

**Veredito:** corrigir o 1 antes de treinar a sério; o 2 é logo em seguida.
**Enxuto:** dá para tirar ~5 linhas (item 3).

---

## Corrigir antes de continuar

### 1. "Restart evolution" pode apagar o save de outro modo

Arquivos: [`src/main.cpp`](src/main.cpp) (linhas 482-486), [`src/ui.cpp`](src/ui.cpp) (linhas 517-543)

- **O que é:** no painel lateral, dá para escolher outro modo e clicar em "Restart evolution".
- **Problema:** isso começa uma execução nova sem carregar o save do modo escolhido e sem aviso. Exemplo: você tem 500 gerações salvas em Corners e está treinando Explore. Troca para Corners e reinicia. Ao fim da 1ª geração, o save de 500 gerações é substituído por um de 1 geração. A tela inicial avisa disso no "New run", mas o painel lateral não.
- **Correção:** quando o modo escolhido for outro e já tiver save, chamar `start_training(modo, false)` em vez de `restart()`, ou seja, continuar o save. Só o "New run" da tela inicial começaria do zero. São umas 5 linhas em `main.cpp`.
- **Se não corrigir:** um clique perde horas de treino, sem volta.

## Vale corrigir

### 2. Arquivo inválido derruba o programa

Arquivos: [`src/main.cpp`](src/main.cpp) (linhas 274-276), [`src/persistence.cpp`](src/persistence.cpp) (linhas 74 e 116)

- **O que é:** o programa lê dois tipos de arquivo:
  - o `best_genome.txt` que você arrasta para a janela do sandbox;
  - os saves, lidos toda vez que a tela inicial abre.
- **Problema:** `stoi` lança uma exceção (um erro que interrompe o programa se ninguém tratar) com um cabeçalho como `hidden=`. Num save editado à mão ou estragado, um número enorme em `population` faz o `assign`/`resize` pedir memória demais. Nos dois casos o programa fecha. No caso do save, ele fecha toda vez que abre, até alguém apagar o arquivo.
- **Correção:** pôr um `try { ... } catch (...) { err = "invalid file"; return false; }` em volta do corpo de `load_best_genome` e de `load_population`, e recusar `P` ou `n` acima de um limite (por exemplo, 100000).
- **Se não corrigir:** um arquivo errado arrastado por engano fecha o programa, e um save estragado impede que ele abra.

### 3. O genocídio cria genes numa faixa diferente do resto

Arquivo: [`src/evolution.cpp`](src/evolution.cpp) (linhas 137-141)

- **O que é:** no genocídio, todos menos o campeão são trocados por indivíduos novos e aleatórios.
- **Problema:** os genes novos são sorteados entre 0 e 1, como nas versões originais. Lá, isso era o mesmo que começar do zero, porque elas também nasciam entre 0 e 1. Aqui, a população inicial nasce entre −1 e 1 (`net_random_genome`). Depois de um genocídio, todos os pesos ficam positivos, a rede perde metade das respostas possíveis e precisa de muitas mutações para recuperá-las.
- **Correção:** dentro de `random_genes`, usar `net_random_genome(params.layout)`. Isso mantém a ideia das originais ("recomeçar do zero") na escala desta rede e remove umas 5 linhas.
- **Se não corrigir:** em Corners e Own goal, as gerações logo depois de cada genocídio são mais fracas do que deveriam.

### 4. O sandbox muda configurações do treino

Arquivos: [`src/main.cpp`](src/main.cpp) (linha 372), [`src/ui.cpp`](src/ui.cpp) (linha 414)

- **O que é:** o sandbox usa o mesmo `sim.cfg` do treino.
- **Problema:** abrir o sandbox tira a pausa do treino, então quem pausou e voltou encontra o treino rodando. Marcar "Player" no sandbox também deixa o jogador ligado no treino da próxima geração.
- **Correção:** em `open_sandbox`, guardar `paused` e `player_active`, e restaurar os dois quando o usuário volta (`request_back` / `go_to_menu`).
- **Se não corrigir:** o treino continua sem você querer, ou aparece uma nave do jogador no meio da evolução.

## Opcional

### 5. A tela inicial lê o save inteiro para mostrar só 3 números

Arquivo: [`src/persistence.cpp`](src/persistence.cpp) (linhas 133-143)

- **O que é:** `read_save_info` mostra geração, bots e genoma em cada card.
- **Problema:** ela lê o arquivo todo, incluindo todos os genes e históricos, e faz isso 4 vezes sempre que você volta ao menu.
- **Correção:** parar depois da linha `population`. Isso exige separar a leitura do cabeçalho numa função à parte, com umas 10 linhas.
- **Se não corrigir:** o menu demora um pouco mais com populações grandes. Hoje ninguém percebe.

### 6. A leitura do `best_genome.txt` está em `main.cpp`, sem teste

Arquivo: [`src/main.cpp`](src/main.cpp) (linhas 263-291)

- **O que é:** é a função que confere entradas, camada oculta e tamanho do genoma.
- **Problema:** ela está presa ao `main.cpp`, então `tests/sim_test.cpp` não consegue testá-la. A falha do item 2 está justamente nela.
- **Correção:** movê-la para `persistence.cpp` e criar um teste com um arquivo válido e um inválido.
- **Se não corrigir:** um erro nessa leitura só aparece quando alguém arrasta o arquivo.

---

## O que não foi verificado

- Os fluxos na janela de verdade: clique com zoom, arrastar arquivo, Continue/Menu.
- A comparação dos scores com as versões originais lado a lado.
