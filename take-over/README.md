# TAKE OVER MC-1000

Conversão homebrew de **Take Over** (MA soft/ONION soft, 1984;
NEC PC-6001, **RAM32K Page2**), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). A descrição pública do
original é escassa — ação/história em busca do **Dark Star
Diamond** —, então esta é uma implementação **original** desse
tema: infiltrar a fortaleza de 8 salas, achar as 3 chaves
estrela que destrancam o cofre, pegar o diamante e sair pela
plataforma da entrada para tomar a fortaleza, desviando e
atirando nos guardas robô. Nenhuma ROM foi baixada e nenhum
código, desenho ou som do original foi copiado: salas, sprites
e sons são originais, feitos para o hardware do MC-1000.
Conjunto **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

**Crédito: Preparado por Marcelo Coelho Silva.**

## Requisito: ROM B + PL48 (48 KB)

Como o original pede RAM32K, esta conversão é do conjunto
PL48: **exige a ROM B (MC-1000B) com a expansão PL48 conectada
(48 KB de RAM)** — não roda na máquina base de 16 KB nem só com
a ROM A. O binário principal tem 17.507 bytes e o BSS termina em
`0x4563`, acima dos 16 KB (`0x3FFF`) e bem dentro dos 48 KB.

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Canyon Climber): modo de jogo do MC-1000, IRQ própria
de 368 Hz só contando ticks, leitura direta da matriz pelo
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
  2 cores): a fortaleza pede cor para separar de relance piso,
  parede, porta, guarda, item e perigo. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul
  é o piso, vermelho são as paredes e blocos, amarelo são os
  detalhes, chaves e tiros, verde são a saída, o pedestal e a
  energia. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: o piso ficaria magenta e sumiriam o azul e o
  verde que marcam saída e energia. Sem dúvida CG6×RG6.
- A cena é desenhada uma vez por sala, na transição. Dentro da
  sala, só as entidades que mudam (herói, guardas, tiros) são
  apagadas e redesenhadas, com **save-under** (os bytes da VRAM
  sob cada sprite são guardados antes de desenhar e restaurados
  ao apagar) — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização (também exige PL48/48 KB).

## O jogo

- **Fortaleza de 8 salas** em grade 4×2 (Entrada, Corredor,
  Laboratório, Arquivo, Depósito, Gerador, Segurança e Cofre),
  ligadas por portas nos quatro lados, com blocos internos
  próprios de cada sala. O HUD mostra pontos, energia, vidas e
  chaves; o rodapé mostra a sala, o nível e mensagens.
- **Objetivo:** achar as **3 chaves estrela** (Arquivo, Depósito
  e Gerador; 250 pontos cada), entrar no **Cofre** — as portas
  dele ficam trancadas sem as 3 chaves —, pegar o **Dark Star
  Diamond** no pedestal (1.000 pontos) e voltar à **plataforma
  de saída** da Entrada: fortaleza tomada, **2.000 pontos +
  10 por ponto de energia restante**, e o próximo nível recomeça
  com guardas mais rápidos e que atiram com mais frequência.
- **Guardas robô** patrulham cada sala (1 a 3 por sala) e atiram
  quando alinhados com o herói. Dois tiros destroem um guarda
  (150 pontos). Encostar num guarda tira 15 de energia e levar
  um tiro tira 20, com invulnerabilidade breve piscando.
- **Energia 100, 3 vidas.** Zerar a energia perde uma vida e
  renasce na Entrada com energia cheia (chaves e diamante já
  pegos são mantidos). **Gemas** valem 100 pontos e cápsulas de
  **energia** restauram 40. Recorde guardado enquanto o programa
  estiver ligado; telas de título, fortaleza tomada e fim de
  jogo.
- Som AY original: tiro, item, dano, impacto, morte e fanfarra
  da fortaleza tomada.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Mover cima | `Q` (ou `I`) | cima |
| Mover baixo | `A` | baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo". O
tiro sai na direção que o herói encara (última direção movida).

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`take-over.wav`** (fita em áudio; o jogo tem
mais de 17 KB, então o carregamento leva alguns minutos).
Pré-requisito: **ROM B + PL48 (48 KB)** configurados.

1. Copie `take-over.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `take-over.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `take-over-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/take-over.c` — código-fonte completo e original
  (1.839 linhas, com o motor reaproveitado dos portes
  anteriores).
- `take-over.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **17.507 bytes**; BSS termina em
  `0x4563`, dentro dos 48 KB da PL48 e acima dos 16 KB da
  máquina base). CAS 17.518 bytes, WAV 7.508.496 bytes.
- `take-over-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**17.260 bytes**; BSS até `0x4741`, também
  exige PL48/48 KB). CAS 17.271 bytes, WAV 7.436.476 bytes.
- `take-over-v1.zip` — pacote com o WAV principal
  (`take-over.wav`).
- `take-over.map` / `take-over-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (o Cofre
  com o diamante) e do título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o take-over src/take-over.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o take-over-basic src/take-over.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 (e acima dos 16 KB da base, como o
  original RAM32K).
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado (sala 1, 3 vidas,
  energia 100, 0 chaves), `P`/`Q`/`A`/`O` movendo nas quatro
  direções, `M` atirando e dois tiros destruindo um guarda
  (+150), chave estrela recolhida (+250), cofre trancado sem as
  3 chaves e aberto com elas, Dark Star Diamond recolhido
  (+1.000), saída com o diamante tomando a fortaleza e subindo
  ao nível 2 com chaves zeradas, energia zerada perdendo vida e
  renascendo na Entrada, game over e recomeço, fogo começando no
  modo joystick com direita/cima/baixo e tiro funcionando.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade (com ROM B + PL48) — é o teste do
  Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- A descrição pública do original resume-se a gênero, tema
  (busca do Dark Star Diamond) e RAM32K; a fortaleza de 8 salas,
  as 3 chaves, os guardas e todas as regras concretas são
  **recriação original** a partir desse tema, não cópia de
  telas, história ou mecânicas do PC-6001.
- Movimento em 4 direções, sem diagonal; um tiro do herói por
  vez e até dois tiros inimigos simultâneos por sala.
- Guardas patrulham em linha reta e só atiram alinhados na
  horizontal ou vertical; não perseguem entre salas. Ao trocar
  de sala, os guardas dela voltam às posições iniciais (os
  destruídos também retornam numa nova visita).
- Morrer mantém chaves e diamante já pegos; só a energia e a
  posição voltam ao início. Sem bônus de tempo e sem vida extra
  por pontos.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  guardas e da frequência dos tiros depois do primeiro teste
  real, e vida extra a cada 5.000 pontos se o Marcelo quiser.
