# METEOR EVADER MC-1000

Conversão homebrew inspirada no cartucho norte-americano
PC-6001A de ação/desvio de meteoros, recriada do zero em C para
o **CCE MC-1000** (z88dk, alvo `+mc1000`). Código, desenhos,
regras e sons são originais — nenhuma ROM, código, arte ou som
do cartucho original foi copiado. Sequência 13 do conjunto
**Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho Silva em
2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under sem apagar a tela, temporização
compensada por dt, página de variáveis do modo de jogo
reinicializada com placar espelhado e serviços de IRQ da ROM
**não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a chuva pede leitura por cor — meteoro, nave,
  cápsula e base precisam se distinguir de relance. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o espaço, vermelho são os meteoros
  em chamas e o perigo (base atingida, escudo baixo), amarelo
  é a nave, os tiros e o núcleo quente dos meteoros, verde é
  o HUD, a base e as cápsulas de reparo. O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: o espaço ficaria magenta
  ou buff e sumiria o vermelho do perigo.
- O fundo (espaço, estrelas fixas e base) é desenhado uma vez.
  A cada quadro só as entidades são apagadas e redesenhadas,
  com **save-under** (os bytes da VRAM sob cada sprite são
  guardados antes de desenhar qualquer um e restaurados na
  ordem inversa ao apagar) — nada de apagar a tela toda.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo
  de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/100, pois aqui o placar
  passa de 255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- A nave defende a **base** no rodapé de uma **chuva de
  meteoros** que caem em diagonal, com rastro de fogo,
  ricocheteando nas laterais. A nave se move livre nos dois
  eixos — desviar é metade do jogo — e atira para cima.
- **Tamanhos**: grande (12×12) aguenta **3 tiros** e vale
  **150**; médio (8×8) aguenta **2** e vale **100**; pequeno
  (6×6) cai com **1**, vale **50** e é o mais rápido. Meteoro
  já atingido mostra o núcleo amarelo rachado.
- **Escudo (0–100)**: absorve batida na nave (**−25**, com
  invulnerabilidade piscando e anel do escudo) e meteoro que
  atinge a base (**−10**, base pisca em vermelho). Escudo
  zerado custa uma nave; renasce com escudo e energia cheios
  e o céu limpo. Começa com **3 naves**; vida extra a cada
  **8000** pontos.
- **Energia (0–100)**: cada tiro custa **5** e ela regenera
  sozinha; sem energia o canhão não atira — segurar o fogo
  sem pensar seca o canhão na hora errada.
- **Cápsulas de reparo** caem de parte dos meteoros abatidos:
  pegar restaura **+35 de escudo**, **+60 de energia** e
  **+100** pontos.
- **Ondas**: cada onda tem uma cota de meteoros
  (10 + 4×onda; o HUD mostra quantos restam), nascendo cada
  vez mais rápido e caindo mais depressa. Fechar a onda dá
  bônus (200 + 50×onda) e reparo parcial de escudo (+20).
- HUD com pontos, onda, vidas, barras de escudo e energia,
  meteoros restantes e recorde (guardado enquanto o programa
  estiver ligado); telas de título e fim de jogo.
- Som AY original: tiro, cápsula, meteoro abatido, explosão,
  impacto na base, nave perdida, fanfarra de onda/vida extra
  e ruído baixo do motor ao mover.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir | `Q` (ou `I`) | cima (ou `I`) |
| Descer | `A` | baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`meteor-evader.wav`** (fita em áudio; o
jogo tem cerca de 15 KB, então o carregamento leva alguns
minutos).

1. Copie `meteor-evader.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `meteor-evader.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `meteor-evader-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/meteor-evader.c` — código-fonte completo e original
  (~1560 linhas, com o motor reaproveitado dos portes
  anteriores).
- `meteor-evader.bin` / `meteor-evader.cas` /
  `meteor-evader.wav` — principal (modo de jogo/TLOAD, origem
  `0x0100`, 15.240 bytes; BSS termina em `0x3C88`, folga de
  887 bytes até `0x3FFF` nos 16 KB da máquina base).
- `meteor-evader-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (14.993 bytes).
- `meteor-evader.map` / `meteor-evader-basic.map` — símbolos
  do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `meteor-evader-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o meteor-evader src/meteor-evader.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o meteor-evader-basic src/meteor-evader.c
```

## O que foi testado

- Compilação limpa das duas variantes, sem avisos; tamanhos
  conferidos contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título, `M` começando no modo teclado com 3
  vidas/onda 1/escudo e energia cheios, `O`/`P`/`Q`/`A`
  movendo nos dois eixos sem cancelar, `M` atirando, meteoros
  nascendo e caindo, tiro abatendo meteoro e pontuando,
  batida tirando 25 do escudo, meteoro na base tirando 10,
  cápsula restaurando escudo e energia, onda limpa avançando
  com bônus, canhão sem energia não atirando e energia
  regenerando, escudo zerado perdendo a nave e renascendo,
  fogo começando no modo joystick com
  esquerda/direita/cima/baixo/fogo funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela, com a nave
  visível).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade — é o teste do Marcelo. Se
  algo parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação pelas regras descritas, não pelo cartucho: ritmo,
  tamanhos e valores (escudo, energia, cotas das ondas) são
  escolhas originais desta versão, ajustáveis depois do
  primeiro teste real.
- No máximo **10 meteoros** e **6 tiros** simultâneos; nas
  ondas altas a cota cresce, mas a densidade na tela satura
  nesse teto.
- O tiro é sempre vertical, sem tiro diagonal nem arma
  dupla; a energia limita a cadência sustentada.
- Sem música de fundo; os efeitos são originais e simples,
  com ruído de motor ao mover.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade das
  ondas e do custo de energia depois do teste no MAME4droid.
