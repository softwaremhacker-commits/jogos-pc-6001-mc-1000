# SHOOTING INVADERS MC-1000

Conversão homebrew de **Shooting Invaders** (PonyCa, NEC PC-6001
Mode 1, clone de Space Invaders) para o **CCE MC-1000** (z88dk,
alvo `+mc1000`). Sequência 03 do conjunto **Jogos PC 6001 -
MC 1000**, pedido de Marcelo Coelho Silva em 2026-12-18.

É uma **implementação original**, escrita do zero a partir das
regras clássicas públicas do gênero: nenhuma ROM, código,
desenho ou som do original foi copiado; sprites, sons e textos
são originais, feitos para o hardware do MC-1000.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cena pede cor para separar de relance as fileiras
  de invasores, o tiro, as bombas e os escudos. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o espaço/fundo, verde são o canhão,
  os escudos e as fileiras de baixo, amarelo são o tiro e as
  fileiras do meio, vermelho são a fileira de cima, as bombas e
  a nave-mãe. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: não tem verde nem vermelho e o fundo ficaria
  magenta ou ciano.
- Desenho **incremental**: o campo é desenhado uma vez por onda;
  a formação só é apagada (caixa envolvente) e redesenhada no
  passo dela, e canhão, tiro, bombas e nave-mãe são apagados na
  posição velha e desenhados na nova — nada de apagar a tela
  toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do MC-1000
na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo de
  jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (em dezenas, pois os pontos são
  múltiplos de 10).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Formação de 40 invasores** (8 colunas × 5 fileiras) que
  marcha de um lado para o outro, **desce** ao bater na borda
  (considerando só as colunas ainda vivas) e **acelera conforme
  é dizimada** — o último invasor marcha a cada quadro. Se a
  formação chegar à altura do canhão, é invasão e a partida
  acaba, mesmo com vidas sobrando.
- **Pontos por fileira**: cima **30**, meio **20**, baixo
  **10**. **Vida extra aos 1500 pontos** (uma vez por partida).
- **Canhão** na base, com **um tiro por vez** (como no
  clássico). O tiro pode anular uma bomba inimiga no caminho.
- **4 escudos destrutíveis** em arco, corroídos célula a célula
  (em cruz) pelo tiro e pelas bombas; invasores descendo por
  cima deles também comem as células.
- **Bombas** em zigue-zague, lançadas pelo invasor mais baixo de
  uma coluna sorteada: até 2 ao mesmo tempo na onda 1, mais nas
  ondas seguintes, e mais frequentes conforme a formação é
  dizimada. Atingir o canhão custa uma vida (3 no início);
  renasce no centro, piscando invulnerável por alguns segundos.
- **Nave-mãe bônus** cruza o topo de tempos em tempos valendo
  **50 a 300 pontos** (valor "misterioso", derivado do número
  de tiros).
- **Ondas**: limpar a formação abre a onda seguinte, começando
  mais baixa, mais rápida, com mais bombas e bombas mais
  velozes a partir da onda 3; escudos restaurados. Recorde
  guardado enquanto o programa estiver ligado; telas de título
  (com a tabela de pontos) e de fim de jogo/invasão.
- Som AY original: tiro, invasor atingido, explosão, nave-mãe,
  bônus/onda e o passo grave da formação, que acelera junto.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover o canhão | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`shooting-invaders.wav`** (fita em áudio; o
jogo tem cerca de 14 KB, então o carregamento leva alguns
minutos).

1. Copie `shooting-invaders.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione
   `shooting-invaders.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `shooting-invaders-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/shooting-invaders.c` — código-fonte completo e original
  (cerca de 1.700 linhas, com o motor reaproveitado dos portes
  anteriores).
- `shooting-invaders.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 14.458 bytes; BSS termina em
  `0x397A`, folga de 1.670 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `shooting-invaders-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (14.211 bytes).
- `shooting-invaders.map` / `shooting-invaders-basic.map` —
  símbolos do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `shooting-invaders-v1.zip` — pacote com fitas, README, prévias,
  fonte, build e teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o shooting-invaders src/shooting-invaders.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o shooting-invaders-basic src/shooting-invaders.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **27/27 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/onda 1/40
  invasores, escudos inteiros, `P`/`O` movendo o canhão, `M`
  atirando, formação marchando, tiro matando o último invasor,
  pontuando e abrindo a onda 2, tiro corroendo o escudo, bomba
  atingindo o canhão com perda de vida e renascimento, nave-mãe
  dando bônus, formação descendo e invertendo na borda,
  aceleração com a formação dizimada (intervalo 11 → 1), invasão
  encerrando a partida e fogo começando no modo joystick com
  direita e tiro funcionando. `preview.png` e
  `preview-title.png` saíram daí (a prévia do jogo guarda o
  melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Formação de **8×5 = 40** invasores (o clássico de fliperama
  tem 11×5); em 128 px de largura, 8 colunas mantêm os sprites
  legíveis e o curso lateral jogável.
- A aceleração é por intervalo de passo conforme os vivos (e a
  onda), não pelo redesenho um-a-um do hardware original; o
  efeito prático é o mesmo: quanto menos invasores, mais rápido.
- Um tiro por vez e bombas com trajetória em zigue-zague fixa;
  sem os três tipos de bomba do original nem a contagem de tiros
  para o valor exato da nave-mãe (aqui o bônus deriva do número
  de tiros, entre 50 e 300).
- Sem a trilha de quatro notas do original; os efeitos são
  originais e simples, com o passo grave da formação.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade das
  bombas e do último invasor depois do primeiro teste real.
