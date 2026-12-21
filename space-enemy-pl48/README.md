# SPACE ENEMY PL48 MC-1000 (PC-6001 avulso, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior. Conjunto
> **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
> em 2026-12-18. Não publicado ainda.

Conversão homebrew do **Space Enemy avulso de 32 KB do NEC
PC-6001** (a versão maior, de Mode 4), recriada do zero em C
para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
implementação **original** das regras publicamente descritas:
nenhuma ROM foi baixada e nenhum código, desenho ou som do
original foi copiado — sprites, sons e regras de detalhe são
originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

## Diferença para a versão AX-6 já feita (16 KB)

O conjunto de 16 KB já tem o Space Enemy do AX-6/Mode 1
(`space-enemy-mc1000`: 18 inimigos em 3 fileiras, 3 cúpulas,
2 tiros, 3 tipos sem animação). Esta é outra conversão, do
avulso de 32 KB, com o escopo que os 48 KB permitem:

| | AX-6 (16 KB) | PL48 (este) |
|---|---|---|
| Inimigos | 18 (3×6) | **28 (4×7)** |
| Formações | 1 grade | **6** (grade, V, arco, colunas, diamante, escada) |
| Tipos | 3, 1 quadro | **5, 2 quadros** (+ elite blindado 2 HP, tecelão em S) |
| Cúpulas | 3 × 4 HP | **4 × 5 HP** (base 20) |
| Tiros da nave | 2 | 2, **3 em leque** com power-up |
| Tiros inimigos | até 6 | até **10** |
| Nave-mãe | não | **a cada 5 ondas** (14 escoltas, leque de 3, relança escolta, 1000 pts) |
| Power-ups | não | **5** (tiro triplo, escudo, reparo, tiro rápido, bomba) |
| Partículas | não | explosões com até 48 partículas |
| Fundo | estrelas | estrelas + **5 setores** (planeta, montanhas, lua, torres, nebulosa) |
| Som | efeitos | efeitos + **linha de baixo** no canal B do AY |
| Dificuldade | 1 | **3** (O/P no título) |
| Mergulhadores | até 4 | até **6** |

A identidade do jogo se mantém: a formação paira balançando
(não marcha descendo como Space Invaders) e os inimigos se
desprendem em **mergulhos curvos** mirados — o de passagem
atira, puxa para cima e volta ao seu lugar; o **kamikaze**
(piscando em vermelho, com sirene) bate numa cúpula tirando
2 de integridade. Derrubar no mergulho vale o **dobro**.
**Se as quatro cúpulas caírem, é fim de jogo mesmo com vidas
sobrando.** Entre ondas, cada cúpula sobrevivente repara
1 ponto e a onda limpa paga bônus de integridade
(50 por ponto restante + 100 por onda). A nave se move também
na vertical, numa faixa de defesa sobre as cúpulas.
3 vidas, vida extra a cada 8000 pontos. Pontos: batedor 30,
caçador 40, tecelão 50, comandante 60, elite 80 (dobro no
mergulho), nave-mãe 1000, power-up 50.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**
(conferido no `.map` do build) e a VRAM CG6 segue em
`0x8000`. Tamanhos exatos na seção Arquivos, depois do build.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1, bit6 A/S=0, bit5 INT/EXT=0, bits4–2 GM=`110`
  (CG6), **bit1 CSS=0**, bit0=0 (CPU acessa a VRAM).
- **CG6 é o modo certo aqui** (não o RG6/HGR 256×192 em
  2 cores): a cena pede fileiras vermelha/amarela/verde,
  cúpulas amarelas, nave verde e power-ups coloridos
  distinguíveis de relance. **CSS=0** (verde, amarelo, azul,
  vermelho): o azul faz o espaço (o CG6 não tem preto), o
  verde é a nave/batedores/escudo, o amarelo são
  caçadores/elites/cúpulas e o vermelho comandantes,
  kamikaze e perigo. CSS=1 (buff, ciano, magenta, laranja)
  daria espaço magenta e tiraria verde e vermelho.
- Desenho **incremental com save-under**: cena (estrelas,
  setor, solo, cúpulas, HUD) uma vez por onda/transição;
  nave e 28 inimigos guardam/restauram os bytes sob si, na
  ordem inversa; formação estável nem apaga nem redesenha
  (só quando balanço ou quadro de animação muda); tiros,
  partículas, power-up e nave-mãe apagam pela própria caixa.
  Nada de apagar a tela toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

- Fita principal com `zcc +mc1000 -subtype=gaming`:
  carregamento por **TLOAD**, origem `0x0100`, entrada
  `0x0200`, página de variáveis do modo de jogo em
  `0x0100`–`0x01FF`, **reinicializada** na partida (música/
  shape desligados com `0xFF`, ganchos `MC_JOB`/`MC_JOBM`
  como `RET`, placares zerados) e placar **espelhado** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/10).
- IRQ de 368 Hz **própria** (só conta ticks); serviços da IRQ
  da ROM (música, shape, teclado) **não encadeados**. Entrada,
  som e desenho diretos no hardware; temporização compensada
  por dt.
- Leitura direta da matriz pelo AY-3-8910, reescrevendo o
  registrador de direção (reg7=`0x5A`: tom A+B, ruído no C,
  IOA saída, IOB entrada) a cada varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva e **também
  exige PL48 + ROM B** (passa de 16 KB igual).

## Controles

Quem começa escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**
(linha Y1: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).
**Não misture os modos no meio da partida.**

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir/descer na faixa | `Q` / `A` (ou `I`/`A`) | cima/baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título: dificuldade | `O`/`P` (fácil/normal/difícil) | esquerda/direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches a opção **"JOYSTICK A (P1) keyboard
mapping" = On** — sem ela o joystick 1 não entra na matriz.

## Como carregar (MAME4droid / emulador com PL48 + ROM B)

Arquivo principal: **`space-enemy-pl48.wav`**. Como o jogo
passa de 16 KB, o carregamento leva alguns minutos, e a
máquina precisa estar configurada com **48 KB (PL48) e a
ROM B** — na máquina base de 16 KB a fita não cabe.

1. Copie `space-enemy-pl48.wav` para a pasta de fitas do
   emulador (nome exato, sem sufixo `(1)`).
2. Inicie o MC-1000 com PL48 + ROM B até o prompt `OK`.
3. Monte a fita (no MAME4droid: menu **START+COIN** →
   **File Manager → Cassette** → selecione o WAV; só estar
   na pasta não monta).
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e Enter. A tela fica parada
   enquanto a máquina escuta a fita — esperado.
6. **Tape Control → Play** e aguarde carregar.
7. No título, ajuste a dificuldade com `O`/`P` e comece com
   **`M`** (teclado) ou com o **fogo do joystick**.

Reserva BASIC: `space-enemy-pl48-basic.wav`, monte igual,
rebobine, **`LOAD`**, Play e, no prompt, **`RUN`** (também
exige PL48 + ROM B). O `.cas` é o mesmo programa para outros
emuladores; no MAME, `.wav`.

## Arquivos

- `src/space-enemy-pl48.c` — fonte completo e original
  (2.517 linhas).
- `space-enemy-pl48.bin` / `.cas` / `.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, **23.582 bytes**;
  maior endereço de dados/BSS no `.map`: `0x5D0A`, abaixo da
  janela da VRAM em `0x8000` e muito acima dos 16 KB da
  máquina base — é por isso que exige PL48).
- `space-enemy-pl48-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**23.335 bytes**, BSS até `0x5EE8`).
- `space-enemy-pl48.map` / `-basic.map` — símbolos do build.
- `build.sh` — recompila as duas versões com o z88dk local
  do projeto do Freeway, se existir; senão, o do PATH.
  WAV com **`--fast`** declarado (pensado para emulador;
  para MC-1000 real com PL48, gerar sem `--fast`).
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (pilha em `0xBFFF`, como na PL48).
- `preview.png` / `preview-title.png` — jogo (com
  mergulhador) e título capturados nesse teste.
- `space-enemy-pl48-v1.zip` — pacote v1 (README, fonte,
  teste, prévias e fitas principal e BASIC).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-enemy-pl48 src/space-enemy-pl48.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-enemy-pl48-basic src/space-enemy-pl48.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e teto de
  BSS conferidos contra o mapa da PL48 (abaixo de `0x8000`).
- Smoke test em emulador Z80 genérico (sem BIOS, pilha em
  `0xBFFF`), matriz do AY simulada impondo a direção do
  reg7 (começando com a direção errada de propósito):
  **34/34 verificações** — vídeo CG6, reg7 no título e
  reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7,
  variáveis do modo de jogo, vetor IM1 próprio, título,
  O/P mudando a dificuldade, `M` começando no modo teclado
  com 28 inimigos/3 vidas/base 20, `P`/`O` movendo, `Q`
  subindo e `A` descendo, `M` atirando, mergulho natural
  com tiro do mergulhador, tiro derrubando mergulhador com
  pontos dobrados, kamikaze batendo na cúpula e tirando
  integridade, onda limpa pagando bônus e abrindo a onda 2
  (formação V), tiro inimigo matando a nave com
  renascimento, cúpulas zeradas derrubando a base mesmo
  com vidas, fogo começando no modo joystick com
  direita/baixo/fogo, onda 5 com nave-mãe (HP 34) e
  14 escoltas, tiro derrubando a nave-mãe por 1000 pontos
  e power-up de escudo absorvendo um tiro sem perder vida.
  `preview.png` (com mergulhador e nave) e
  `preview-title.png` saíram daí.

- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade, leitura de teclado/
  joystick e o comportamento na PL48/ROM B de verdade —
  é o teste do Marcelo. Se algo parecer errado, uma foto
  da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação original inspirada nas descrições do clássico;
  formações, setores, power-ups e nave-mãe são desenho
  próprio para aproveitar os 48 KB, não cópia do conteúdo
  do cartucho de 32 KB (que não foi baixado nem examinado).
- A nave-mãe apaga pela própria caixa e pode apagar
  estrelas do fundo ao passar; tiros e partículas idem.
  Sobreposição rara entre mergulhador e formação pode
  deixar resíduo de um quadro.
- Power-up cai reto e some ao tocar o solo; só um por vez
  na tela. Tiro triplo/rápido duram ~20 s; escudo ~30 s ou
  até absorver um golpe.
- Elite blindado tem 2 HP e pisca avariado; tecelão só
  aparece da onda 2 em diante.
- O WAV usa `--fast` (emulador); para hardware real com
  PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  mergulhos, da nave-mãe e da cadência depois do primeiro
  teste real na PL48.
