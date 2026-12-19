# BREAK OUT MC-1000

Conversão homebrew do clássico **Break Out** (AX-1, ASCII, 1982;
versão NEC PC-6001 Mode 1), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras clássicas do breakout — raquete, bola com
ângulo conforme o ponto de impacto, fileiras de blocos coloridos,
velocidade crescente, vidas e fases. Nenhuma ROM foi baixada e
nenhum código, desenho ou som do original foi copiado.
Sequência 06 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo de
entrada escolhido por quem começa, desenho incremental sem apagar
a tela, temporização compensada por dt, página de variáveis do
modo de jogo reinicializada com placar espelhado e serviços de IRQ
da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o jogo pede cor para separar fundo, blocos, raquete
  e bola de relance. **CSS=0** (verde, amarelo, azul, vermelho)
  foi escolhido deliberadamente: azul é o fundo, as fileiras de
  blocos alternam vermelho/amarelo/verde, as paredes e a raquete
  são verdes com filete amarelo e a bola é amarela com centro
  vermelho — o objeto mais rápido da tela é o que mais contrasta
  com o fundo. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: o fundo ficaria magenta ou buff claro e a bola
  perderia contraste.
- A parede de blocos é desenhada uma vez por fase. Dentro da
  fase, o bloco quebrado é apagado sozinho e bola/raquete são
  apagadas só no retângulo antigo (redesenhando os blocos vivos
  que a bola sobrepunha) e redesenhadas na posição nova — nada
  de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Parede de 10×6 blocos** entre paredes laterais e teto, com a
  raquete (20 px; 16 px da fase 4 em diante) na base e bola de
  3×3. No saque a bola acompanha a raquete; fogo/`M` lança,
  alternando o lado da saída a cada saque.
- **Ângulo pelo impacto:** o ponto onde a bola bate na raquete
  define a saída em 9 zonas — centro sai quase reto, bordas
  saem bem inclinadas (e um pouco mais baixas, para não virar
  bola horizontal eterna). É a mira do jogo: use as bordas para
  mandar a bola aos cantos da parede.
- **Pontos por fileira**, de cima para baixo: 60, 50, 40, 30,
  20, 10. Bloco de duas pancadas vale 5 na primeira.
- **Velocidade crescente:** a cada 6 blocos quebrados a bola
  acelera um nível (até 6 níveis por fase) e cada fase já começa
  mais rápida que a anterior, com teto de velocidade. A física
  anda pixel a pixel em cada eixo, então a bola não atravessa
  bloco, parede nem raquete mesmo na velocidade máxima.
- **3 vidas**, vida extra a cada 1500 pontos, recorde guardado
  enquanto o programa estiver ligado. Bola no fundo (linha
  vermelha) perde vida e volta ao saque com a parede como está.
- **Fases com padrões:** 1 parede cheia, 2 xadrez, 3 pirâmide,
  4 colunas, repetindo o ciclo mais rápido e com blocos duros —
  da fase 3 a fileira do topo aguenta duas pancadas (faixa azul
  no meio; some na primeira), da fase 5 também a segunda
  fileira. Limpar a parede avança de fase.
- Som AY original: raquete, parede, bloco (fileira de cima mais
  aguda), perda da bola, fim de fase e vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque o joystick 1 divide
linhas da matriz com o teclado (esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover a raquete | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Lançar a bola | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`break-out.wav`** (fita em áudio).

1. Copie `break-out.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `break-out.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick); lance a bola com `M`/fogo.

### Se não carregar

- **Versão alternativa (BASIC):** `break-out-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/break-out.c` — código-fonte completo e original (~1250
  linhas, com o motor reaproveitado dos portes anteriores).
- `break-out.bin` / `break-out.cas` / `break-out.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 9.672 bytes;
  BSS termina em `0x26C8`, folga de 6.455 bytes até `0x3FFF`
  nos 16 KB da máquina base).
- `break-out-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (9.425 bytes).
- `break-out.map` / `break-out-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `break-out-v1.zip` — pacote da versão 1 (fitas, README,
  previews, fonte, build e smoke test).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o break-out src/break-out.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o break-out-basic src/break-out.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **28/28 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/fase 1/60
  blocos, `O`/`P` movendo a raquete, bola acompanhando no saque,
  lançamento para cima, blocos quebrados em jogo real de 7 s com
  a raquete seguindo a bola, bloco quebrado pontuando 10 e
  quicando, aceleração no 6º bloco, ângulo do centro (quase
  reto) e das duas bordas (inclinado para o lado certo), perda
  de vida com volta ao saque, fim de jogo e retorno ao título,
  avanço para a fase 2 ao limpar a parede e fogo começando no
  modo joystick com direita e lançamento funcionando.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Uma bola por vez** e sem cápsulas/poderes (raquete larga,
  laser, multibola) das versões posteriores do gênero; o escopo
  é o breakout clássico do AX-1.
- Os padrões de fase são quatro (cheia, xadrez, pirâmide,
  colunas) repetidos com mais velocidade e blocos duros; não há
  desenhos de parede do original — são originais.
- A raquete anda em velocidade fixa (sem aceleração analógica);
  o ângulo sai das 9 zonas do impacto, não de um cálculo
  contínuo.
- Sem música de abertura; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: cápsulas clássicas (raquete larga,
  vida, bola lenta) e ajuste fino de velocidade depois do
  primeiro teste real.
