# ISLAND ESCAPE MC-1000

Conversão homebrew do jogo de fuga da ilha misteriosa
(Island Escape, ONION software, PC-6001 RAM16K Page1, 1982)
para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
**implementação original**, escrita do zero a partir apenas
das regras públicas conhecidas — esquerda/direita move,
cima/baixo muda a velocidade, avançar a distância fecha a
fase desviando de obstáculos e inimigos. Nenhuma ROM, código,
arte ou som do original foi copiado ou consultado; desenhos,
fases e sons são originais. Sequência 04 do conjunto
**Jogos PC 6001 - MC 1000**, pedido de Marcelo em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo
de jogo reinicializada com placar espelhado e serviços de IRQ
da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o mar dos dois lados da praia,
  amarelo é a areia do caminho, verde é a mata das margens
  (e as cobras) e vermelho são caranguejos, troncos, cocos e
  perigos. O CSS=1 (buff, ciano, magenta, laranja) tiraria o
  verde da mata e o azul do mar, as duas cores que definem a
  ilha. O RG6/HGR (256×192, 2 cores) também foi descartado:
  aqui cor distingue mar, areia, mata e perigo de relance, e
  a resolução do CG6 basta para sprites de 12 px.
- O cenário (mar, areia, mata, palmeiras) é desenhado uma vez
  por fase. A cada quadro só as entidades que se movem —
  fugitivo, obstáculos, inimigos, fruta e as marcas de
  rolagem das margens (ondas e tufos) — são apagadas com
  **save-under** (bytes da VRAM sob cada sprite guardados
  antes de desenhar e restaurados ao apagar, na ordem inversa
  do desenho) e redesenhadas. Nada de apagar a tela toda.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000
  -subtype=gaming` (startup=2): carregamento por **TLOAD**,
  origem `0x0100`, entrada em `0x0200`, página de variáveis
  de sistema do modo de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar**
  em `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- O fugitivo **corre sozinho praia acima**, entre o mar e a
  mata, rumo ao barco. **Esquerda/direita desvia**;
  **cima acelera** e **baixo freia** (velocidade de 1 a 4).
  Correr mais rápido avança a distância e os pontos mais
  depressa, mas dá menos tempo para desviar — é a troca
  central do jogo.
- **Completar a distância da fase fecha a fase** (barra
  "META" no topo), com bônus de 250 × número da fase. São
  **5 fases** (metas de 850 a 1450), cada uma mais longa e
  com obstáculos mais próximos; completar a quinta é a fuga
  completa, com tela de vitória.
- **Obstáculos e inimigos** descem pelo caminho: **pedras** e
  **troncos** (da fase 2) são fixos; **caranguejos** andam
  de lado, **cobras** serpenteiam e **cocos** rolam ao
  encontro mais rápido que o cenário. Desviar de um vale
  **10 pontos**; **frutas** no caminho valem **100**.
- **3 vidas**: bater perde uma, freia para a velocidade 1,
  limpa o caminho e retoma com invulnerabilidade breve
  piscando. Recorde guardado enquanto o programa estiver
  ligado; telas de título, fim de jogo e vitória.
- Som AY original: acelerar, frear, passos, fruta, batida,
  fim de fase e fanfarra da fuga.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Desviar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Acelerar | `Q` (ou `I`) | cima (ou `I`) |
| Frear | `A` | baixo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado,
`Q` acelera; no modo joystick, o mesmo ponto elétrico é o
"baixo" (freio).

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro. O
teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`island-escape.wav`** (fita em áudio; o
jogo tem cerca de 14 KB, então o carregamento leva alguns
minutos).

1. Copie `island-escape.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `island-escape.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `island-escape-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/island-escape.c` — código-fonte completo e original
  (~1330 linhas, com o motor reaproveitado dos portes
  anteriores).
- `island-escape.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 14.442 bytes; BSS termina em
  `0x396A`, folga de 1.685 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `island-escape-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (14.195 bytes).
- `island-escape.map` / `island-escape-basic.map` — símbolos
  do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `island-escape-v1.zip` — pacote com todos os arquivos
  acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o island-escape src/island-escape.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o island-escape-basic src/island-escape.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito): **30/30 verificações** —
  vídeo CG6, reg7 no título e reescrito nas varreduras,
  linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor
  IM1 próprio, título, `M` começando no modo teclado com 3
  vidas/fase 1/velocidade 1, `O`/`P` desviando, corrida
  avançando distância e pontos, obstáculos surgindo, `Q`
  acelerando até o teto 4, `A` freiando, velocidade maior
  avançando mais distância, placar espelhado, completar a
  distância fechando a fase com bônus, fruta coletada,
  batida perdendo vida e freiando, fogo começando no modo
  joystick com lados/cima/baixo funcionando, fase 5 completa
  como vitória e fogo voltando ao título. `preview.png` e
  `preview-title.png` saíram daí (a prévia do jogo guarda o
  melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- Recriação pelas regras públicas conhecidas, não pelo
  programa original: número de fases (5), metas de distância,
  tipos de obstáculo/inimigo, pontuação e a praia entre mar e
  mata são desenho desta conversão, não afirmação sobre o
  conteúdo do jogo de 1982 além das regras citadas.
- O cenário é fixo por fase (a rolagem é dada pelas marcas
  das margens e pelas entidades descendo), sem rolagem de
  fundo pixel a pixel.
- A velocidade muda em degraus de 1 a 4 por toque de
  cima/baixo (sem aceleração contínua nem botão de corrida).
- Sem música de fundo; só efeitos AY originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade,
  densidade e metas depois do primeiro teste real, e fases
  com desenho próprio (rio, ponte, aldeia) se o Marcelo
  quiser expandir a fuga.
