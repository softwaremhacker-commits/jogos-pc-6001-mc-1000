# SPACE SATAN 1 MC-1000

Conversão homebrew do clássico espacial **Space Satan 1**
(PC-6000 Note No.1, ASCII, 1983, Mode 1), recriada do zero em C
para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
implementação **original** das regras publicamente descritas do
jogo — a nave defende a superfície contra ondas de demônios
espaciais, com tiro rápido, bomba de área limitada e um chefe
demoníaco a cada quatro ondas. Nenhuma ROM foi baixada e nenhum
código, desenho ou som do original foi copiado: sprites, chefe,
sons e pontuação são originais, feitos para o hardware do
MC-1000. Sequência 11 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo de
entrada escolhido por quem começa, desenho incremental com
save-under sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cena pede cor para separar de relance céu, nave,
  demônios, tiros e solo. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: azul é o céu
  profundo, vermelho são os demônios e o solo do planeta,
  amarelo são a nave, os tiros e os olhos, verde são o casco e
  os detalhes. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: o céu ficaria magenta e não haveria o vermelho
  dos demônios.
- A cena (céu, estrelas, solo) é desenhada uma vez por onda, na
  transição. Dentro da onda, só as entidades que se movem são
  apagadas e redesenhadas, com **save-under** (os bytes da VRAM
  sob cada sprite são guardados antes de desenhar e restaurados
  ao apagar, na ordem inversa do desenho) — nada de apagar a
  tela toda a cada quadro. Demônio parado nem é apagado: só
  redesenha quando muda de posição ou morre, e o chefe só quando
  muda de posição, bate a asa ou pisca ao ser atingido.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100, pois o placar passa de
  255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Ondas de demônios em formação** (5×2): a formação anda de um
  lado para o outro e **desce** a cada batida na borda; se chegar
  à altura da nave, a nave é destruída e a formação recua. Os
  demônios **atiram bolas de fogo** e, da onda 2 em diante,
  **mergulham** sobre a nave perseguindo a posição dela (quem
  escapa volta à formação). Cada onda anda e atira mais rápido,
  e a formação acelera conforme os demônios morrem.
  - Fileira de baixo: **diabretes** (10 pontos).
  - Fileira de cima: **demônios morcego** (20 pontos) e, da
    onda 3 em diante, **brutamontes de chifres amarelos**
    (30 pontos, **2 tiros** para matar).
- **Tiro rápido** segurando o fogo (até 3 tiros na tela).
- **Bomba de área**: estoque limitado (começa com 3, +1 por onda
  limpa, máximo 5). Sobe e explode ao encostar num demônio ou no
  chefe — ou **apertando de novo** para detonar no ar, na altura
  certa. A explosão mata todos os demônios ao redor e tira 6 de
  vida do chefe.
- **Chefe a cada 4 ondas** (4, 8, 12…): um demônio gigante de
  chifres e asas que atravessa o topo da tela, **cospe fogo em
  leque de três** e **invoca diabretes** que mergulham na nave.
  Tem barra de vida no HUD (22 tiros na onda 4, +4 por encontro
  seguinte), pisca ao ser atingido e vale **500 pontos + 50 por
  onda**. Matar o chefe limpa também os diabretes invocados.
- **Pontos:** diabrete 10, morcego 20, brutamontes 30, bônus de
  **100 × onda** ao limpar a onda, chefe como acima. **Vida
  extra a cada 5.000 pontos** (máximo 6). O HUD mostra pontos,
  onda, vidas, bombas e recorde (ou a barra do chefe).
- **3 vidas.** Perde vida ao ser atingido por bola de fogo, ao
  encostar num demônio ou quando a formação desce até a nave.
  Ao perder vida, a nave explode, renasce no centro com
  invulnerabilidade piscando e os projéteis somem. Recorde
  guardado enquanto o programa estiver ligado; telas de título
  e fim de jogo.
- Som AY original: tiro, explosão da bomba, demônio morto, morte
  da nave, lançamento da bomba, chefe atingido, onda limpa e
  vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover a nave | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Atirar | `M` ou espaço (segurar) | botão de fogo (segurar) |
| Lançar/detonar a bomba | `Q` (ou `I`) | cima |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
lança a bomba; no modo joystick, o mesmo ponto elétrico é o
"baixo" (sem função aqui) e a bomba é o "cima".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`space-satan.wav`** (fita em áudio; o jogo
tem quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `space-satan.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `space-satan.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `space-satan-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/space-satan.c` — código-fonte completo e original
  (~1957 linhas, com o motor reaproveitado dos portes
  anteriores).
- `space-satan.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 15.949 bytes; BSS termina em
  `0x3F4D`, folga de 178 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `space-satan-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.702 bytes).
- `space-satan-v1.zip` — pacote com o WAV principal
  (`space-satan.wav`).
- `space-satan.map` / `space-satan-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` / `preview-boss.png` —
  telas do jogo, do título e do chefe capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-satan src/space-satan.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-satan-basic src/space-satan.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho da principal
  conferido contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **25/25 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado na onda 1 com 10
  demônios/3 vidas/3 bombas, `P`/`O` movendo a nave, `Q`
  lançando a bomba e a explosão matando em área e pontuando,
  tiro matando demônio da formação, onda limpa avançando com
  bônus e bomba extra, onda 4 sendo a do chefe, tiro matando o
  chefe com 1 HP (pontua, espelha o placar em `MC_SCOREA` e
  volta às ondas de demônios), formação descendo até a nave com
  1 vida levando ao fim de jogo e fogo voltando ao título, fogo
  começando no modo joystick com direita movendo, cima lançando
  bomba e fogo atirando. `preview.png`, `preview-title.png` e
  `preview-boss.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- É uma **recriação original inspirada** na descrição do
  clássico (nave contra demônios espaciais em ondas, tiro,
  bomba e chefe), não uma cópia dos desenhos, da formação ou da
  pontuação do PC-6000; sprites, chefe e regras de pontos são
  próprios.
- A formação é de **10 demônios (5×2)** e anda em passos de
  4 px; o chefe é um só modelo que volta mais resistente a cada
  encontro, sem fases nem ataques novos além do leque de fogo e
  da invocação de diabretes.
- A explosão da bomba é desenhada menor que o raio de dano
  (o dano pega uma caixa de 41×41 px ao redor do centro).
- A variante BASIC (`LOAD` + `RUN`) tem BSS até `0x412B`, acima
  dos 16 KB da máquina base — a principal (TLOAD) é a que cabe
  nos 16 KB, como nos portes anteriores; a BASIC é reserva para
  máquina/emulador com mais RAM.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade da
  formação, dos mergulhos e do fogo depois do primeiro teste
  real, e um segundo modelo de chefe se o Marcelo quiser.
