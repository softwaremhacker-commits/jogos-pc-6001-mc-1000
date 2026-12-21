# 3D FLIGHT SIMULATOR MC-1000 (PC-6001 AX-9, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior (terreno,
> missões e instrumentos). Conjunto **PC 6001 - PL48 + MC 1000**,
> pedido de Marcelo Coelho Silva em 2026-12-18. Não publicado
> ainda.

Conversão homebrew do **3D Flight Simulator (AX-9, ASCII,
1984; NEC PC-6001, 32 KB)**, recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** a partir de descrições públicas do gênero:
nenhuma ROM foi baixada e nenhum código, desenho ou som do
original foi copiado — modelo de voo, terreno, missões, telas
e sons são originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores (Canyon
Climber e anteriores): modo de jogo do MC-1000, IRQ própria
de 368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental, temporização compensada por dt, página
de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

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
  2 cores): num simulador, a leitura principal é separar de
  relance céu, solo, pista e alerta. **CSS=0** (verde,
  amarelo, azul, vermelho): azul é o céu e o painel, verde é
  o solo, vermelho é a pista, as montanhas e os alertas,
  amarelo são as marcações, os portões, as nuvens e os
  instrumentos. O CSS=1 (buff, ciano, magenta, laranja) daria
  céu magenta e tiraria o verde do solo e o vermelho do
  alerta. Sem dúvida de modo a apresentar: o RG6 daria linhas
  mais finas, mas perderia essa separação.
- Desenho **incremental**: painel e rótulos uma vez por
  tentativa; a janela 3D só redesenha quando a vista
  quantizada muda (horizonte, bank, rumo, posição, altitude),
  com céu/solo por preenchimento de faixas contíguas;
  instrumentos só redesenham o valor/barra que mudou, com
  números alinhados a byte escritos direto na VRAM. Nada de
  apagar a tela toda a cada quadro.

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
  registrador de direção (reg7=`0x5C`: tons A+B, ruído no C,
  IOA saída, IOB entrada) a cada varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva e **também
  exige PL48 + ROM B** (passa de 16 KB igual).

## O jogo

Voo em primeira pessoa a partir da cabine: horizonte que
inclina com o bank e sobe/desce com o pitch, pista em
perspectiva com linha central, montanhas, nuvens, linhas do
solo, mira central e painel completo — **SPD** (nós), **ALT**
(pés), **HDG** (rumo), **VSI** (pés/min), **GATE** (distância
ao portão em centenas de metros), **WIND**, **THR** (manete),
horizonte artificial, barras de manete/combustível/proximidade
do portão e avisos (stall, combustível baixo, objetivo).

- **4 missões** (selecione com `O`/`P` no título, começa na
  escolhida e avança em sequência): **Circuito** (sem vento),
  **Vento Oeste**, **Montanha** (portões mais altos) e
  **Noite Fechada** (vento cruzado e portões mais longe).
  Cada missão: **decolar** da pista 36, passar pelos **3
  portões** amarelos na ordem (anel na janela 3D; vale estar
  a até 400 m e ±350 pés da altitude do portão) e **pousar**
  de volta na pista.
- **Pontos:** decolagem 200, cada portão 300, pouso por
  qualidade (200 a 1000, pela velocidade e pela razão de
  descida no toque) e, ao completar a missão, bônus de
  combustível (2 por %). Pousar antes de completar os portões
  pontua o pouso e dá para decolar de novo e seguir.
- **Modelo de voo simplificado e original:** manete, pitch e
  bank com retorno ao neutro, curva pelo bank, vento com
  deriva, combustível que consome com a manete, **stall**
  abaixo de 48 nós (nariz cai, perde altitude, aviso sonoro
  e visual), planeio sem motor, terreno com mapa de alturas
  32×32 e colisão com montanhas.
- **Pouso válido:** na pista, rumo alinhado (36 ou 18),
  42–88 nós, descida até 650 pés/min e bank até 16°. Fora
  disso, ou batendo no terreno, é queda. **3 vidas**
  (tentativas); completar as 4 missões encerra com tela de
  voo completo. Recorde guardado enquanto o programa estiver
  ligado.
- Som AY original: motor contínuo no canal B (período segue
  a manete), vento/ruído no canal C, aviso de stall, sino de
  portão, decolagem, pouso, queda e fanfarra de missão.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9). **Não misture os modos no meio da partida.**

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Inclinar (bank) esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Cabrar (pitch up) | `Q` (ou `I`) | cima |
| Picar (pitch down) | `A` | baixo |
| Manete + (segurar) | `M` ou espaço | botão de fogo (ou `9`) |
| Manete − / freio no solo | `B` | `B` |
| Título: escolher missão | `O` / `P` | esquerda/direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Para decolar: segure o fogo até a manete encher, ganhe
velocidade e cabre com `Q`/cima acima de 55 nós. Para pousar,
alinhe com a pista, reduza a manete com `B` e toque suave.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar (emulador com PL48 + ROM B)

Arquivo principal: **`3d-flight-simulator.wav`** (fita em
áudio; o jogo tem ~20 KB, então o carregamento leva alguns
minutos). A máquina precisa estar configurada com **48 KB
(PL48) e a ROM B** — na máquina base de 16 KB a fita não cabe.

1. Copie `3d-flight-simulator.wav` para a pasta de fitas do
   emulador (nome exato, sem sufixo `(1)`).
2. Inicie o **MC-1000 com PL48 + ROM B** até o prompt `OK`
   do BASIC.
3. Monte a fita no cassete (só estar na pasta não monta) e
   **rebobine**.
4. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
5. Dê **Play** no controle da fita e aguarde carregar.
6. Na tela de título, escolha a missão com `O`/`P` e comece
   com **`M`** (teclado) ou com o **fogo do joystick**.

### Se não carregar

- **Versão alternativa (BASIC):**
  `3d-flight-simulator-basic.wav`, monte do mesmo jeito,
  rebobine, digite **`LOAD`**, dê Play e, no prompt `OK`,
  digite **`RUN`** (também exige PL48 + ROM B). Rebobine
  antes de qualquer nova tentativa e dê Play depois do
  `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. O WAV usa **`--fast`** (pensado para emulador); para
um MC-1000 real com PL48, gerar sem `--fast`.

## Arquivos

- `src/3d-flight-simulator.c` — código-fonte completo e
  original (1.792 linhas, com o motor reaproveitado dos
  portes anteriores).
- `3d-flight-simulator.bin` / `.cas` / `.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, **20.542 bytes**;
  BSS termina em `0x513E`, abaixo da janela de VRAM em
  `0x8000`, dentro dos 48 KB da PL48).
- `3d-flight-simulator-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**20.295 bytes**, BSS até `0x531C`, também
  exige PL48 + ROM B).
- `3d-flight-simulator-v1.zip` — pacote com o WAV principal
  (`3d-flight-simulator.wav`).
- `3d-flight-simulator.map` / `3d-flight-simulator-basic.map`
  — símbolos do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — aproximação para a
  pista com portão à frente e tela de título, capturadas
  nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o 3d-flight-simulator src/3d-flight-simulator.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o 3d-flight-simulator-basic src/3d-flight-simulator.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 e BSS abaixo de `0x8000`.
- Smoke test em emulador Z80 genérico (sem BIOS, pilha no
  topo dos 48 KB), matriz do AY simulada impondo a direção
  do reg7 (começando com a direção errada de propósito):
  **26/26 verificações** — vídeo CG6, reg7 no título e
  reescrito nas varreduras, linhas Y0/Y1/Y2/Y4/Y5/Y7,
  variáveis do modo de jogo, vetor IM1 próprio, título,
  seleção de missão com `O`/`P`, `M` começando no modo
  teclado na pista, manete/decolagem pontuando, `P`
  inclinando e curvando o rumo, `B` reduzindo a manete,
  portão pontuando e avançando o objetivo, stall com perda
  de altitude, pouso suave completando a missão e avançando
  para a próxima, queda no terreno encerrando o jogo,
  recomeco com 3 vidas, fogo começando no modo joystick com
  cima cabrando, baixo picando (bit Q sem cancelar) e
  direita inclinando/curvando. `preview.png` e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no emulador com PL48 + ROM B de
  verdade — é o teste do Marcelo. Se algo parecer errado,
  uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- É uma **recriação original inspirada** nas descrições do
  simulador do PC-6001, não uma cópia: missões, portões,
  terreno, modelo de voo e painel são próprios. Não há os
  procedimentos/instrumentos detalhados de um simulador
  completo (sem trem retrátil, flaps manuais, rádios ou
  cartas de aproximação); o trem é fixo e o pouso é julgado
  por velocidade, razão de descida, bank e alinhamento.
- Uma única pista (36/18) e um único cenário de montanhas
  para as 4 missões; o que muda é vento, posição/altitude
  dos portões e distância.
- A janela 3D é uma projeção simplificada (horizonte,
  trapezio da pista, triângulos de montanha, anel do
  portão), sem preenchimento de polígonos gerais nem
  objetos no solo além de pista/montanhas/nuvens.
- O quadro é pesado para o Z80: em voo reto a janela só
  redesenha quando a vista muda, mas manobrando a taxa fica
  abaixo dos 30 fps nominais, com a lógica compensada por dt
  (até 8 passos por quadro) para manter o tempo real.
- Sem vida extra por pontos; recorde só enquanto ligado.
- O WAV usa `--fast` (emulador); para hardware real com
  PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de sensibilidade de
  pitch/bank e da qualidade do pouso depois do primeiro
  teste real, e uma segunda pista/destino por missão se o
  Marcelo quiser.
