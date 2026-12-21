# CAVIT MC-1000 (PC-6001, homebrew Inufuto, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito (26.947 bytes), para caber o escopo maior
> — 12 cavernas, 4 tipos de inimigo, partículas, linha de baixo
> no AY, telas de ajuda rotativas no título e tela final.
> Conjunto **PC 6001 - PL48 + MC 1000**, pedido de Marcelo
> Coelho Silva em 2026-12-18. Não publicado ainda.

Conversão homebrew de **Cavit** (homebrew de Inufuto para o NEC
PC-6001 de 32 KB), recriada do zero em C para o **CCE MC-1000**
(z88dk, alvo `+mc1000`). É uma implementação **original** das
regras publicamente descritas — cavar túneis debaixo da terra
para recolher **todos os baús de tesouro enterrados**, contra o
relógio, desviando dos monstros subterrâneos; derrubar as
grandes pedras sobre os inimigos é opcional, mas rende pontos
e combos. Nenhuma ROM foi baixada e nenhum código, desenho ou
som do original foi copiado: cavernas, sprites e sons são
originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores: modo de jogo
do MC-1000, IRQ própria de 368 Hz só contando ticks, leitura
direta da matriz pelo AY-3-8910 (reescrevendo o registrador de
direção a cada varredura), modo de entrada escolhido por quem
começa, desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**:
principal de `0x0100` a `0x6A43` (BSS conferido no `.map`),
reserva BASIC com BSS até `0x6C21`. A VRAM CG6 segue em
`0x8000`. Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a grade de células pede cor para separar de relance
  terra, túnel, baú, pedra e perigo. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente: vermelho é a
  terra, azul é o túnel cavado, amarelo são os baús e as
  pedras, verde é o cavador, a grama e a rocha-mãe. O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: a terra
  ficaria magenta e não haveria o azul do túnel nem o verde.
- A caverna é desenhada uma vez por nível/transição (direto na
  VRAM, padrão de 2 bytes por célula). Dentro do nível, só a
  célula cavada é redesenhada e as entidades (cavador,
  inimigos, pedras tremendo/caindo) usam **save-under** — nada
  de apagar a tela toda a cada quadro. Caixas de intro/pausa
  guardam e restauram a região sob elas.

## Regra do projeto: modo de jogo do MC-1000

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo
  de jogo em `0x0100`–`0x01FF`, **reinicializada** na partida
  (música/shape desligados com `0xFF`, ganchos `MC_JOB`/
  `MC_JOBM` como `RET`, placares zerados) e placar **espelhado**
  em `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**. A IRQ de 368 Hz é própria (só conta ticks)
  e entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva e **também exige
  PL48 + ROM B** (passa de 16 KB igual).

## O jogo

- **Grade 16×14** sob a superfície: terra vermelha com
  estratos, túneis azuis já cavados, baús e pedras enterrados
  e, dos níveis seguintes, **rocha-mãe** verde que não se cava.
- **12 cavernas** com nome e dica na intro, cada uma com mais
  baús (4 a 8), inimigos (2 a 6), pedras (3 a 8), rocha-mãe e
  tempo próprio; depois da 12ª, tela final e volta ao nível 1
  mais difícil, mantendo pontos e vidas. As cavernas são
  geradas por semente fixa por nível (túneis pré-cavados de
  tabela + posicionamento com restrições); na volta seguinte os
  túneis espelham.
- **Objetivo:** recolher todos os baús antes do tempo acabar.
  Baú vale **100 + 50 por linha de profundidade** (dobro no
  difícil); cavar uma célula vale **10**; vencer o nível paga
  **bônus de 10 por segundo restante**.
- **Pedras grandes:** cave por baixo e a pedra treme e cai pela
  coluna. Esmagar inimigo vale **200, dobrando a cada um na
  mesma queda** (combo até 3.200; dobro no difícil). A pedra
  também mata o cavador e quebra ao pousar.
- **4 tipos de inimigo:** vermelho perseguidor, verde
  patrulheiro (anda em linha), amarelo escavador (atravessa a
  terra com frequência, piscando como fantasma — fantasma não
  mata; materializa perto do cavador) e chifrudo veloz. Todos
  podem atravessar a terra de vez em quando, como no clássico
  do gênero; rocha-mãe, baú e pedra bloqueiam até o fantasma.
- **3 vidas**, vida extra a cada **10.000 pontos**. Perde vida
  por toque de inimigo sólido, pedra na cabeça ou **tempo
  esgotado** (o relógio volta a 45 s). Ao renascer na boca do
  poço, túneis cavados e baús recolhidos ficam; inimigos
  voltam aos bolsos. Recorde guardado enquanto o programa
  estiver ligado.
- **3 dificuldades** no título (`O`/`P` ou esquerda/direita):
  fácil (mais tempo, inimigos lentos), normal e difícil (menos
  tempo, inimigos rápidos, baú e combo em dobro).
- Som AY original: efeitos no canal A (cavar, baú, esmagar,
  pedra, morte, aviso de tempo, vida extra), **linha de baixo**
  no canal B e ruído no canal C (mixer `0x58`).

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).
**Não misture os modos no meio da partida.**

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Cavar/andar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Cavar/andar para cima | `Q` (ou `I`) | cima |
| Cavar/andar para baixo | `A` | baixo |
| Pausa | `M` ou espaço | botão de fogo (ou `9`) |
| Título: dificuldade | `O`/`P` | esquerda/direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Cavar é andar contra a terra: a célula leva um instante para
abrir (com partículas e som) e vira túnel. Pedra embutida e
rocha-mãe não se cavam nem se atravessam.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`cavit.wav`** (fita em áudio; o jogo tem
quase 27 KB, então o carregamento leva alguns minutos).
**Exige ROM B + PL48 (48 KB)** — no emulador, a configuração
com a expansão/48 KB; na máquina base de 16 KB não carrega.

1. Copie `cavit.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione `cavit.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, escolha a dificuldade com **`O`/`P`** e
   comece com **`M`** (teclado) ou com o **fogo do joystick**
   (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `cavit-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`. Também
  exige PL48 + ROM B.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/cavit.c` — código-fonte completo e original (2.349
  linhas, com o motor reaproveitado dos portes anteriores).
- `cavit.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **26.947 bytes**; BSS termina em
  `0x6A43`, abaixo da janela da VRAM em `0x8000`).
- `cavit-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (**26.700 bytes**, BSS até `0x6C21`; também exige PL48).
- `cavit-v1.zip` — pacote com o WAV principal (`cavit.wav`).
- `cavit.map` / `cavit-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o cavit src/cavit.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o cavit-basic src/cavit.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e BSS
  conferidos contra os 48 KB da PL48 e a janela da VRAM.
- Smoke test em emulador Z80 genérico (sem BIOS, pilha no topo
  dos 48 KB), matriz do AY simulada impondo a direção do reg7
  (começando com a direção errada de propósito): **31/31
  verificações** — vídeo CG6, reg7 no título e reescrito nas
  varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo,
  vetor IM1 próprio, título, dificuldade `O`/`P`, `M` começando
  no modo teclado com 3 vidas/nível 1/4 baús/tempo, cavar para
  baixo e para o lado pontuando, cavar até o primeiro baú e
  recolher por profundidade, rocha-mãe bloqueando, fantasma
  piscando sem matar, inimigo sólido matando com renascimento,
  pedra derrubada esmagando e pontuando, último baú vencendo o
  nível com bônus e nível 2 começando, tempo esgotado perdendo
  vida com relógio a 45, pausa e retomada, game over e
  recomeço, fogo começando no modo joystick com direita cavando
  e baixo descendo. `preview.png` e `preview-title.png` saíram
  daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade (com ROM B + PL48) — é o teste
  do Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- As 12 cavernas são **recriações originais** geradas por
  semente a partir de túneis pré-cavados de tabela; não são os
  desenhos do PC-6001. Posições de baús, pedras, rocha-mãe e
  bolsos de inimigos seguem restrições (distância do poço,
  terra sob a pedra, baú não cercado de rocha-mãe), mas não há
  garantia de solução ótima — cavar é livre, então todo baú é
  alcançável.
- Inimigo fantasma não mata até materializar num túnel perto
  do cavador (escolha de justiça declarada); a IA dos
  perseguidores é gulosa com ruído, sem busca de caminho.
- A pedra quebra ao pousar (não vira bloco permanente) e só
  cai na vertical da própria coluna; combo conta inimigos
  esmagados na mesma queda.
- Sem arma de inflar/estourar inimigo: como nas descrições do
  Cavit, o objetivo é o baú e a pedra é o ataque opcional.
  Fogo/M virou pausa (adaptação declarada).
- Título e intro levam alguns segundos desenhando (texto e
  cena em C no Z80); o jogo em si roda compensado por dt.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  inimigos, tempo por nível e frequência do fantasma depois do
  primeiro teste real com ROM B + PL48.
