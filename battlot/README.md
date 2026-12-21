# BATTLOT MC-1000 (PL48)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior (8 arenas, IA
> com busca de caminho, 5 tipos de tanque, power-ups).
> Conjunto **PC 6001 - PL48 + MC 1000**, pedido de Marcelo
> Coelho Silva em 2026-12-18. Não publicado ainda.

Conversão homebrew do **Battlot** (Inufuto; versão NEC PC-6001
de 32 KB), recriada do zero em C para o **CCE MC-1000**
(z88dk, alvo `+mc1000`). É uma implementação **original** a
partir da descrição pública do jogo — mover e atirar com o
tanque, **destruir a base inimiga para vencer a fase** e
impedir que a base aliada caia: **se a base aliada for
destruída 3 vezes, é fim de jogo**. Nenhuma ROM foi baixada e
nenhum código, desenho ou som do original foi copiado:
arenas, sprites, sons e regras de detalhe são originais,
feitos para o hardware do MC-1000 com PL48.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores: modo de
jogo do MC-1000, IRQ própria de 368 Hz só contando ticks,
leitura direta da matriz pelo AY-3-8910 (reescrevendo o
registrador de direção a cada varredura), modo de entrada
escolhido por quem começa, desenho incremental com save-under
sem apagar a tela, temporização compensada por dt, página de
variáveis do modo de jogo reinicializada com placar espelhado
e serviços de IRQ da ROM **não** encadeados.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**
(conferido no `.map` do build) e a VRAM CG6 segue em
`0x8000`. Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), **bit1 CSS=0**, bit0=0 (acesso da
  CPU à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a arena pede cor para separar de relance campo,
  água, floresta, tijolo, aço, bases e tanques dos dois lados.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é o campo, azul é a água e o fundo da
  floresta, vermelho é o tijolo e o inimigo, amarelo é o aço,
  o tanque do jogador e a base aliada. O CSS=1 (buff, ciano,
  magenta, laranja) tiraria o verde do campo e o vermelho do
  perigo.
- A cena é desenhada uma vez por fase. Dentro da fase, só o
  que muda é apagado e redesenhado: tanques, tiros e power-up
  com **save-under** (bytes da VRAM sob cada um guardados e
  restaurados), partículas apagadas redesenhando o tile sob
  elas, floresta redesenhada só sobre quem passa por ela e
  água animada tile a tile — nada de apagar a tela toda a
  cada quadro.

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
- Os serviços da **IRQ da ROM** (música, shape, teclado)
  **não são encadeados**. A IRQ de 368 Hz é própria (só conta
  ticks) e entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e também exige ROM B + PL48.

## O jogo

- Você comanda o tanque amarelo a partir da **base aliada**
  (embaixo). No topo fica a **base inimiga** vermelha, cercada
  por anel de tijolo — igual à sua. **Destruir a base inimiga
  vence a fase**; ela tem integridade crescente (5 na fase 1,
  +1 por fase, +2 por nível). A base aliada tem integridade
  6, reparada entre fases.
- **Se a base aliada for destruída, você perde uma das 3
  bases e refaz a fase; na terceira queda, é fim de jogo** —
  mesmo que seu tanque esteja intacto. Fogo amigo não
  danifica a própria base (nem o inimigo danifica a dele).
- Tanques inimigos nascem no topo, em cota por fase
  (8 + fase, mais no nível e na dificuldade), e **procuram
  caminho** até a base aliada ou até você (busca em largura
  na grade da arena; tijolo no caminho eles quebram a tiro).
  Ser atingido destrói seu tanque, que **renasce junto à
  base** com invulnerabilidade breve — o que conta é a base.
- **8 arenas originais** (campo, fortim, mata, rio, labirinto,
  bastião de aço, canal com ponte, última linha) que se
  repetem em **níveis** mais rápidos e povoados. Terreno:
  **tijolo** quebra a tiro, **aço** não quebra, **água** barra
  tanque mas não tiro, **floresta** esconde quem passa.
- **5 tipos inimigos:** batedor rápido (1 HP, 100 pts), padrão
  (2 HP, 200), pesado (4 HP, 400), atirador de tiro rápido
  (300) e engenheiro que só mira a base (300). Tiro contra
  tiro se anula.
- **Power-ups** a cada 5 tanques destruídos: **R** repara a
  base aliada (+3), **E** escudo que absorve um golpe, **D**
  tiro rápido/triplo por ~20 s, **B** bomba que limpa a tela,
  **A** anel de aço temporário em volta da base aliada.
- Pontos: tanques, power-up 50, fase vencida 1000 + 100 por
  ponto de integridade restante da base aliada + 100 por
  fase. **Base extra a cada 10.000 pontos** (máximo 5).
  Recorde guardado enquanto o programa estiver ligado.
- **3 dificuldades** (O/P no título: fácil, normal, difícil)
  mudando cota, simultâneos e cadência inimiga.
- Som AY original: efeitos no canal A, linha de baixo no B,
  ruído no C — tiro, tijolo, explosão, base atingida, alarme
  com a base aliada fraca, power-up e fanfarra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover | `Q` sobe, `A` desce, `O`/`P` lados | direções (ou `Y`/`1` nos lados) |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título: dificuldade | `O`/`P` | esquerda/direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado,
`Q` sobe; no modo joystick, o mesmo ponto elétrico é o
"baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro. O
teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`battlot.wav`** (fita em áudio; o jogo
passa de 16 KB, então o carregamento leva alguns minutos).
**Exige a configuração com ROM B + PL48 (48 KB)** — na
máquina base de 16 KB ele não cabe.

1. Copie `battlot.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `battlot.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. No título, ajuste a dificuldade com `O`/`P` e comece com
   **`M`** (teclado) ou com o **fogo do joystick**
   (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `battlot-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`** (também exige ROM B + PL48).
  Rebobine antes de qualquer nova tentativa e dê Play depois
  do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/battlot.c` — código-fonte completo e original
  (2.272 linhas, com o motor reaproveitado dos portes
  anteriores).
- `battlot.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`). **30.310 bytes** (`.cas` 30.321, `.wav` 12.941.052 com
  `--fast`); BSS termina em `0x7766`, abaixo da janela de
  VRAM `0x8000` — passa dos 16 KB da máquina base de
  propósito e cabe nos 48 KB da PL48.
- `battlot-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN`. **30.063 bytes** (`.cas` 30.074, `.wav` 12.876.104 com
  `--fast`); BSS até `0x7944`, também abaixo de `0x8000`.
- `battlot.map` / `battlot-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH. WAV com **`--fast`** declarado
  (pensado para emulador; para MC-1000 real com PL48, gerar
  sem `--fast`).
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (pilha em `0xBFFF`, como na PL48).
- `preview.png` / `preview-title.png` — jogo (fase da mata,
  com inimigos em campo) e título capturados nesse teste.
- `battlot-v1.zip` — pacote v1 (README, fonte, teste, prévias
  e fitas principal e BASIC).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o battlot src/battlot.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o battlot-basic src/battlot.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e fim da BSS
  conferidos contra os 48 KB da PL48 e a janela de VRAM.
- Smoke test em emulador Z80 genérico (sem BIOS, pilha em
  `0xBFFF`), matriz do AY simulada impondo a direção do reg7
  (começando com a direção errada de propósito): **32/32
  verificações** — vídeo CG6/CSS=0, reg7 no título e
  reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis
  do modo de jogo, vetor IM1 próprio, título, dificuldade
  O/P, `M` começando no modo teclado com 3 bases e
  integridades cheias, mover nas 4 direções (`Q` sobe sem
  cancelar), atirar quebrando tijolo, inimigos nascendo da
  cota e avançando rumo à base aliada, tiros destruindo
  tanque e pontuando, base inimiga destruída vencendo a
  fase com bônus, base aliada destruída perdendo 1 das 3 e
  refazendo a fase, terceira queda encerrando o jogo e
  recomeço, jogador atingido renascendo sem perder base,
  power-up recolhido, fogo começando no modo joystick com
  direções e tiro. `preview.png` e `preview-title.png`
  saíram daí.

- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade, leitura de teclado/joystick
  de tela e o comportamento na PL48/ROM B de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- Recriação original inspirada na descrição pública do
  Battlot (destruir a base inimiga; base aliada caindo 3
  vezes encerra); arenas, tipos de tanque, power-ups e
  pontuações são desenho próprio para aproveitar os 48 KB,
  não cópia do conteúdo da versão de 32 KB (que não foi
  baixada nem examinada).
- Ser atingido não tira base nem vida: o tanque renasce
  junto à base aliada; só a queda da base conta, como na
  descrição pública.
- A IA procura caminho na grade e atira em linha de mira ou
  contra tijolo/base à frente; não desvia de tiros nem
  coordena cerco entre tanques.
- Power-up some se não for recolhido em ~20 s; só um por vez
  na tela. O anel de aço volta a tijolo ao expirar.
- Partículas e a floresta redesenhada podem deixar resíduo
  de um quadro sobre tanques sobrepostos.
- O WAV usa `--fast` (emulador); para hardware real com
  PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade,
  cadência e cota depois do primeiro teste real na PL48.
