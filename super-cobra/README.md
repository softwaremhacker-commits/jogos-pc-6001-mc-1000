# SUPER COBRA MC-1000

Conversão homebrew inspirada no clássico Super Cobra (Konami,
versão PC-6001), continuação do Scramble, recriada do zero em C
para o **CCE MC-1000** (z88dk, alvo `+mc1000`), a partir de
descrições públicas da mecânica. Nenhuma ROM, código, arte ou
som original foi copiado — desenhos, terreno e sons são
originais. Sequência 03 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor dos portes anteriores (Freeway, H.E.R.O.,
Pitfall!, Scramble): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental, temporização compensada por dt, página de variáveis
do modo de jogo reinicializada com placar espelhado e serviços
de IRQ da ROM **não** encadeados.

## Vídeo: CG6, CSS=0 justificado

- **CG6: 128×192, 4 cores**, VRAM em `0x8000`, porta
  `0x80 = 0x98`, **CSS=0** (verde/amarelo/azul/vermelho): azul é
  o céu, verde o terreno e o teto da caverna, vermelho são
  tanques, foguetes, torres e o perigo, amarelo é o
  helicóptero, o tesouro, a base e o HUD.
- **Justificativa do CSS:** o CSS=0 é o único conjunto CG6 com
  azul para o céu **e** vermelho para o perigo ao mesmo tempo;
  o CSS=1 (branco/ciano/magenta/laranja) perderia o céu azul e
  o contraste tanque × terreno que o jogador usa para mirar a
  bomba. Por isso a versão é CG6/CSS=0, como a do Scramble.
- A rolagem é incremental: a cada coluna nova (4 px) as linhas
  da VRAM são deslocadas 1 byte à esquerda em assembly (`LDIR`)
  e só a coluna da direita é desenhada; os objetos do solo
  deslocam junto com a VRAM e as entidades móveis são apagadas
  repintando o fundo sob elas. Nada de apagar a tela toda.

## Regra do projeto: modo de jogo do MC-1000

- Fita principal com `zcc +mc1000 -subtype=gaming`:
  carregamento por **TLOAD**, origem `0x0100`, entrada `0x0200`,
  página de variáveis `0x0100`–`0x01FF` reinicializada na
  partida (música/shape desligados, ganchos como `RET`,
  placares zerados) e **placar espelhado** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/10).
- IRQ da ROM não encadeada; IRQ própria de 368 Hz conta ticks.
- Versão BASIC (`LOAD` + `RUN`) é só reserva, mesmo código.

## O jogo

- **Helicóptero com rolagem horizontal** (rotor animado) sobre
  terreno gerado por regra: colinas mais altas que as do
  Scramble, **caverna apertada** (teto baixo e chão alto),
  cidade com prédios altos, segunda caverna ainda mais
  apertada e, no fim do trecho de 260 colunas, o **tesouro** e
  a **base**. Direita acelera a rolagem, esquerda freia.
- **Fogo dispara tiro e bomba ao mesmo tempo**: tiro reto e
  bomba em arco, como no clássico.
- **Combustível drena** sem parar (mais rápido que no
  Scramble); **destruir tanques** reabastece (+30) e vale 150
  pontos. Sem combustível, perde vida.
- **Tesouro**: voe baixo e colete o baú antes da base —
  1.000 pontos (tiro ou bomba no baú também coleta). A base
  vale 800.
- **Foguetes** no solo decolam quando o helicóptero se aproxima
  (50 pontos); **torres antiaéreas** atiram para cima (100
  pontos ao destruir); **helicópteros inimigos** cruzam a tela
  em zigue-zague (100 pontos).
- **3 vidas**, vida extra aos 10.000 pontos, invulnerabilidade
  breve ao renascer (recuando um pouco no trecho) e **voltas
  mais rápidas** a cada trecho completado, com inimigos mais
  frequentes. Recorde enquanto o programa estiver ligado.
- Som AY original: tiro, bomba, explosão, reabastecimento e
  fanfarra do tesouro/base.

## Controles

Quem começa escolhe o modo, porque a tecla **Q é eletricamente
o mesmo ponto do "baixo" do joystick 1** (linha Y1: cima=I,
baixo=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Subir / descer | `Q` / `A` | cima / baixo |
| Frear / acelerar | `O` / `P` (ou `Y`/`1`) | esquerda / direita |
| Tiro + bomba | `M` ou espaço | botão de fogo |
| Título/fim: começar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida. Se o joystick de tela
do MAME4droid não responder, confira nas configurações da
máquina a opção **"JOYSTICK A (P1) keyboard mapping" = On**.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`super-cobra.wav`**.

1. Copie `super-cobra.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**, até o
   prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos) → **File Manager →
   Cassette** → selecione `super-cobra.wav`.
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e Enter (a tela fica parada
   enquanto escuta a fita — esperado).
6. Menu → **Tape Control → Play** e aguarde carregar.
7. Comece com **`M`** (teclado) ou **fogo do joystick**.

Reserva: `super-cobra-basic.wav`, monte igual, rebobine,
**`LOAD`**, Play e, no `OK`, **`RUN`**. O `.cas` é para outros
emuladores; no MAME, `.wav`.

## Arquivos

- `src/super-cobra.c` — fonte completo e original (1.165 linhas).
- `super-cobra.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD; 14.563 bytes, BSS termina em `0x39E3`, folga até
  `0x3FFF` nos 16 KB da máquina base).
- `super-cobra-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD`+`RUN` (14.316 bytes).
- `super-cobra.map` / `super-cobra-basic.map` — símbolos.
- `build.sh` — recompila com o z88dk local do Freeway, se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (requer `pip install z80 pillow`).
- `preview.png` / `preview-title.png` — jogo e título do smoke.
- `super-cobra-v1.zip` — pacote da v1.

## Como recompilar

```sh
./build.sh
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho conferido contra
  os 16 KB.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz AY
  simulada impondo a direção do reg7 (começando errada de
  propósito): **25/25 verificações** — vídeo CG6
  (`0x80=0x98`), reg7 e linhas varridas, variáveis do modo de
  jogo, vetor IM1 próprio, título, `M` começando no modo
  teclado (3 vidas, fuel 100, volta 1), `Q` sobe/`A` desce,
  rolagem avança, combustível drena, placar espelhado, fogo =
  tiro + bomba, destruir tanque pontua e reabastece, bater no
  terreno perde vida e renasce, **coleta do tesouro vale
  1.000**, fim do trecho vira volta 2, fogo do joystick começa
  no modo joystick com cima/baixo/fogo funcionando.
- **Não provado pelo smoke:** carregamento da fita, cores
  exatas, ritmo e leitura de teclado/joystick de tela no
  MAME4droid — é o teste do Marcelo. Foto da tela ajuda se algo
  parecer errado.

## Limitações declaradas

- Trecho único de 260 colunas gerado por regra, repetido em
  voltas mais rápidas; não há os 10 estágios distintos do
  original.
- O tesouro é bônus coletável (1.000 pontos); perder o baú não
  trava a volta — no original ele é obrigatório.
- Rolagem em passos de 4 px (coluna), não pixel a pixel; o
  helicóptero se move suave dentro da tela.
- Um tiro e uma bomba por vez; foguetes sobem retos, torres
  atiram em cadência fixa, helicópteros inimigos em zigue-zague
  simples; sem os sons de motor/alarme do original.
- WAV com `--fast` (emulador); para MC-1000 real, gerar sem
  `--fast`.
