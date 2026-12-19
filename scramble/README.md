# SCRAMBLE MC-1000

Conversão homebrew inspirada no clássico de rolagem horizontal
Scramble (Konami, versão PC-6001), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`), a partir de descrições
públicas da mecânica. Nenhuma ROM, código, arte ou som original
foi copiado — desenhos, terreno e sons são originais. Sequência
02 do conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo
em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor dos portes anteriores (Freeway, H.E.R.O.,
Pitfall!): modo de jogo do MC-1000, IRQ própria de 368 Hz só
contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo
de entrada escolhido por quem começa, desenho incremental,
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Vídeo: CG6 (e a dúvida CG6 × RG6)

- **CG6: 128×192, 4 cores**, VRAM em `0x8000`, porta
  `0x80 = 0x98`, **CSS=0** (verde/amarelo/azul/vermelho): azul é
  o céu, verde o terreno e o teto da caverna, vermelho são
  tanques, foguetes e OVNIs, amarelo é a nave, a base e o HUD.
- A rolagem é incremental: a cada coluna nova (4 px) as linhas
  da VRAM são deslocadas 1 byte à esquerda em assembly (`LDIR`)
  e só a coluna da direita é desenhada; os objetos do solo
  deslocam junto com a VRAM e as entidades móveis são apagadas
  repintando o fundo sob elas. Nada de apagar a tela toda.
- **Dúvida sinalizada para Marcelo:** em RG6/HGR (256×192,
  2 cores) o terreno e a nave ganhariam o dobro de resolução
  horizontal — visão à frente mais fina numa rolagem —, mas
  perderiam as cores que distinguem tanque/foguete (vermelho)
  de terreno e nave, e a barra de combustível. A versão entregue
  é CG6; `preview-rg6-mock.png` é um mock da mesma cena em
  256×192 monocromático para ele comparar e decidir se quer uma
  variante RG6. Não travou a entrega.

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

- **Nave com rolagem horizontal** sobre terreno gerado por
  regra: colinas, trecho de foguetes, **caverna** (teto e chão),
  cidade com prédios, segunda caverna e a **base inimiga** no
  fim do trecho de 240 colunas. Direita acelera a rolagem,
  esquerda freia.
- **Fogo dispara tiro e bomba ao mesmo tempo**: tiro reto e
  bomba em arco, como no clássico.
- **Combustível drena** sem parar; **destruir tanques**
  reabastece (+35) e vale 150 pontos. Sem combustível, perde
  vida.
- **Foguetes** no solo decolam quando a nave se aproxima
  (50 pontos); **OVNIs** cruzam a tela em zigue-zague
  (100 pontos); **base** vale 800.
- **3 vidas**, vida extra aos 10.000 pontos, invulnerabilidade
  breve ao renascer (recuando um pouco no trecho) e **voltas
  mais rápidas** a cada trecho completado, com OVNIs mais
  frequentes. Recorde enquanto o programa estiver ligado.
- Som AY original: tiro, bomba, explosão, reabastecimento e
  fanfarra da base.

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

Arquivo principal: **`scramble.wav`**.

1. Copie `scramble.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**, até o
   prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos) → **File Manager →
   Cassette** → selecione `scramble.wav`.
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e Enter (a tela fica parada
   enquanto escuta a fita — esperado).
6. Menu → **Tape Control → Play** e aguarde carregar.
7. Comece com **`M`** (teclado) ou **fogo do joystick**.

Reserva: `scramble-basic.wav`, monte igual, rebobine, **`LOAD`**,
Play e, no `OK`, **`RUN`**. O `.cas` é para outros emuladores;
no MAME, `.wav`.

## Arquivos

- `src/scramble.c` — fonte completo e original (1.088 linhas).
- `scramble.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD; BSS termina em `0x3451`, folga até `0x3FFF` nos
  16 KB da máquina base).
- `scramble-basic.bin` / `.cas` / `.wav` — reserva `LOAD`+`RUN`.
- `scramble.map` / `scramble-basic.map` — símbolos do build.
- `build.sh` — recompila com o z88dk local do Freeway, se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (requer `pip install z80 pillow`).
- `preview.png` / `preview-title.png` — jogo e título do smoke.
- `preview-rg6-mock.png` — mock RG6 para a decisão CG6 × RG6.
- `scramble-v1.zip` — pacote da v1.

## Como recompilar

```sh
./build.sh
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho conferido contra
  os 16 KB.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz AY
  simulada impondo a direção do reg7 (começando errada de
  propósito): **24/24 verificações** — vídeo CG6, reg7 e linhas
  varridas, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado (3 vidas, fuel 100,
  volta 1), `Q` sobe/`A` desce, rolagem avança, combustível
  drena, placar espelhado, fogo = tiro + bomba, destruir tanque
  pontua e reabastece, bater no terreno perde vida e renasce,
  fim do trecho vira volta 2, fogo do joystick começa no modo
  joystick com cima/baixo/fogo funcionando.
- **Não provado pelo smoke:** carregamento da fita, cores
  exatas, ritmo e leitura de teclado/joystick de tela no
  MAME4droid — é o teste do Marcelo. Foto da tela ajuda se algo
  parecer errado.

## Limitações declaradas

- Trecho único de 240 colunas gerado por regra, repetido em
  voltas mais rápidas; não há os estágios distintos do
  original nem o labirinto final em zigue-zague.
- Rolagem em passos de 4 px (coluna), não pixel a pixel; a
  nave se move suave dentro da tela.
- Um tiro e uma bomba por vez; foguetes sobem retos, OVNIs em
  zigue-zague simples; sem os sons de motor/alarme do original.
- WAV com `--fast` (emulador); para MC-1000 real, gerar sem
  `--fast`.
- Dúvida aberta: variante RG6/HGR (ver mock) só se Marcelo
  pedir depois de comparar.
