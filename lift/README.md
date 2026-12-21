# LIFT MC-1000 (PC-6001 homebrew de 32 KB, do Inufuto)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito (18.175 bytes), para caber o escopo maior.
> Conjunto **PC 6001 - PL48 + MC 1000**, pedido de Marcelo
> Coelho Silva em 2026-12-18. Não publicado ainda.

Conversão homebrew do **Lift** (homebrew do Inufuto para o NEC
PC-6001, máquina de 32 KB), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras publicamente descritas — predio de
andares sem rolagem, recolher todas as bandeiras antes de o
tempo acabar, bandeiras em pares com bônus por pegar as duas do
mesmo tipo em seguida, elevadores que só sobem servindo ao
herói e aos perseguidores, sem pulo (só esquerda/direita; o
resto é queda e elevador, podendo trocar de direção no ar),
10 fases com mais perseguidores nas últimas, bônus pelo tempo
que sobra e volta à primeira fase ao fim das dez. Nenhuma ROM
foi baixada e nenhum código, desenho, fase ou som do original
foi copiado: prédios, sprites, música e sons são originais,
feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção a
cada varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados. O escopo PL48 acrescenta as 10 fases,
até 3 perseguidores com a mesma física do herói, partículas e
música no canal B do AY.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**:
na variante principal a BSS termina em `0x47FF` e na BASIC em
`0x49DD` (conferido nos `.map` do build), e a VRAM CG6 segue
em `0x8000`.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 **CSS=0**, bit0=0 (acesso da
  CPU à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): as bandeiras precisam de cor e padrão distinguíveis
  de relance — vermelha lisa, amarela com faixa vermelha, verde
  com barra amarela e vermelha com faixa amarela — e a cena
  separa prédio (azul), andares (amarelo), poços/elevadores
  (verde) e perigo (vermelho). **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente; o CSS=1 (buff,
  ciano, magenta, laranja) daria prédio magenta e tiraria o
  verde dos elevadores e o vermelho do perigo.
- A cena é desenhada uma vez por fase, na transição. Dentro da
  fase, só as entidades que mudam (elevadores, perseguidores,
  herói) são apagadas e redesenhadas, com **save-under** (os
  bytes da VRAM sob cada sprite são guardados antes de desenhar
  e restaurados ao apagar) — nada de apagar a tela toda a cada
  quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não**
  são encadeados: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva, roda o mesmo
  código e a mesma inicialização — e **também exige ROM B +
  PL48** (passa de 16 KB igual).

## O jogo

- **10 fases originais**, cada uma um prédio de **5 andares**
  (térreo sempre inteiro) com **2 ou 3 poços de elevador** e
  vãos nos andares. Ao vencer a fase 10, volta à fase 1 na
  **volta 2**, com elevadores e perseguidores mais rápidos e
  menos tempo; cada volta acelera mais.
- **8 bandeiras por fase, em 4 pares** (dois de cada tipo).
  Bandeira vale **100 pontos**; pegar a **segunda do mesmo
  tipo logo em seguida** paga bônus do par: **+300** no total
  da segunda (100 + 200), e pares seguidos encadeados valem
  mais (100 + 200×cadeia). O HUD mostra pontos, fase (x de 10),
  vidas, tempo e bandeiras que faltam (**B**).
- **Cronômetro por fase** (80 s na fase 1, caindo até 62 s na
  fase 10; menos nas voltas seguintes). Vencer a fase paga
  **bônus de 10 pontos por segundo que sobrou**. Se o tempo
  acabar, perde vida e refaz a fase do zero.
- **Elevadores só sobem**, em ciclo contínuo (voltam ao térreo
  ao passar do topo; quem ficar dentro cai). Servem ao herói e
  aos perseguidores: entre no poço quando a cabine passar,
  saia andando no andar desejado (sai-se a meio da subida e
  pousa-se no andar) ou caia sobre o piso da cabine. No térreo,
  a cabine que chega por baixo **recolhe** quem estiver no poço.
- **Sem pulo**: só esquerda e direita. Subir é de elevador;
  descer é caindo pelos vãos e poços, podendo **trocar de
  direção no ar**. Cair de qualquer altura não machuca.
- **Perseguidores** (gatos vermelhos): 1 nas fases 1–2, 2 nas
  fases 3–5, 3 da fase 6 em diante. Têm a mesma física do
  herói e miram na posição dele: se o herói está acima, vão ao
  poço mais perto, esperam o elevador e sobem; se está abaixo,
  procuram um vão para descer; no mesmo andar, perseguem.
  Encostar num perseguidor **perde vida** e refaz a fase.
- **3 vidas**, vida extra a cada 10.000 pontos (máximo 5).
  Recorde guardado enquanto o programa estiver ligado; telas
  de título (com elevadores andando), apresentação de fase,
  fase completa com bônus e fim de jogo.
- Som AY original: efeitos no canal A (bandeira, par, morte,
  fase completa, aviso de tempo), **linha grave de música** no
  canal B durante o título e o jogo, ruído no canal C na morte.
  Mixer `0x5A` (tom A+B, ruído no C, IOA saída, IOB entrada),
  reescrito a cada varredura da matriz.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Correr esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não há pulo nem botão de ação durante o jogo — é só correr,
cair e pegar elevador, como no original descrito. Não misture
os modos no meio da partida.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar (ROM B + PL48)

Arquivo principal: **`lift.wav`** (fita em áudio; o jogo tem
18 KB, então o carregamento leva alguns minutos). **Exige a
ROM B com a expansão PL48 conectada** (48 KB); sem ela, não
carrega/roda.

1. Copie `lift.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione `lift.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `lift-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`. Também
  exige ROM B + PL48.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/lift.c` — código-fonte completo e original (~1.887
  linhas, com o motor reaproveitado dos portes anteriores).
- `lift.bin` / `.cas` / `.wav` — principal (modo de jogo/TLOAD,
  origem `0x0100`, **18.175 bytes**; BSS termina em `0x47FF`,
  abaixo da janela da VRAM em `0x8000`).
- `lift-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (**17.928 bytes**, BSS até `0x49DD`; também exige PL48).
- `lift-v1.zip` — pacote com o WAV principal (`lift.wav`).
- `lift.map` / `lift-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (fase 6,
  com 3 perseguidores) e do título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o lift src/lift.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o lift-basic src/lift.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 e BSS abaixo de `0x8000`.
- Smoke test em emulador Z80 genérico (sem BIOS, pilha em
  `0xBFFF`), matriz do AY simulada impondo a direção do reg7
  (começando com a direção errada de propósito):
  **28/28 verificações** — vídeo CG6, reg7 no título e
  reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis
  do modo de jogo, vetor IM1 próprio, título, `M` começando
  no modo teclado (fase 1, 3 vidas, 8 bandeiras, tempo), `P`/`O`
  correndo, `Q` não pulando, queda pelo poço até o térreo,
  elevador recolhendo no térreo e subindo com o herói, saída
  da cabine pousando num andar, bandeira +100 e par em seguida
  com bônus (400 no total), perseguidor matando e refazendo a
  fase, tempo acabando matando, última bandeira vencendo com
  bônus de tempo e indo à fase 2, fase 10 vencida voltando à
  fase 1 na volta 2, game over e recomeço, fogo começando no
  modo joystick com esquerda/direita funcionando.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade (nem o comportamento com a
  ROM B/PL48 emulada) — é o teste do Marcelo. Se algo parecer
  errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- As 10 fases são **prédios originais inspirados** nas regras
  descritas, não cópias dos desenhos do PC-6001; traçados de
  andares, poços, vãos e posições das bandeiras são próprios.
- Detalhes de pontuação são originais onde a descrição pública
  não fixa números: bandeira 100, par em seguida 100+200
  (cadeia multiplica o bônus), bônus de tempo 10/s, vida extra
  a cada 10.000.
- Morrer ou estourar o tempo **refaz a fase do zero**
  (bandeiras de volta), em vez de só reposicionar o herói.
- A IA dos perseguidores é simples e determinística (poço mais
  perto, vão mais perto, perseguição no andar); eles podem
  cair em vãos no caminho e se recuperar pela mesma física,
  sem coordenação entre si.
- Sair da cabine é a meio da subida: não há parada do
  elevador nos andares (ele nunca para nem desce, como no
  original descrito); quem ficar dentro até o topo cai pelo
  poço quando a cabine volta ao térreo.
- Partículas apagam com o azul do prédio; sobre um andar podem
  deixar um pontinho azul até a próxima transição de fase.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  perseguidores/elevadores e dos tempos por fase depois do
  primeiro teste real.
