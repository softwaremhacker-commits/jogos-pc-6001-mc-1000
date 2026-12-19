# SPACE INVADERS MC-1000 (PC-6001 / Compac)

Conversão homebrew do **Space Invaders da Compac para o NEC
PC-6001** (Mode 1, fita covermount da revista I/O, 1982 — no
catálogo ele aparece grafado "Space Inverders"), recriada do
zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`), a
partir de descrições públicas do jogo. Nenhuma ROM, código,
desenho ou som do original foi copiado: sprites, sons e regras
de detalhe são originais. Sequência 03 do conjunto **Jogos
PC 6001 - MC 1000**, pedido de Marcelo Coelho Silva em
2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela, temporização compensada por dt
(com compensação de atraso, para o ritmo não depender do custo
de desenho do passo da marcha), página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Identidade própria no conjunto

O conjunto tem outro clone do mesmo clássico, o **Shooting
Invaders** (Pony Canyon). Para os dois não virarem o mesmo jogo,
este aqui segue a linha clássica de fliperama:

- **Formação larga de 5 fileiras × 8 colunas (40 invasores)**,
  três espécies desenhadas do zero: lula vermelha **30** pontos,
  caranguejo amarelo **20** (duas fileiras) e polvo verde **10**
  (duas fileiras), com dois quadros de marcha (pernas
  abertas/fechadas).
- **Marcha que acelera com as baixas**: passos de 2 px, descida
  de 5 px a cada batida na borda, intervalo entre passos
  encurtando conforme a formação encolhe — com **baixo de
  4 notas** no canal B do AY a cada passo, no ritmo da marcha.
- **4 escudos amarelos erodíveis** célula a célula (16×11, com
  o arco embaixo): tiro e bomba arrancam um pedaço de 5×4
  células; os invasores destroem os escudos ao alcançá-los.
- **Nave-mãe vermelha misteriosa** cruzando o topo de tempos em
  tempos, valendo **50, 100, 150 ou 300** pontos.
- **Um único tiro do canhão por vez**, bombas em zigue-zague
  (até 4 simultâneas nas ondas avançadas, mais rápidas e
  frequentes a cada onda), tiro pode interceptar bomba.
- **3 vidas, vida extra aos 1500 pontos**, ondas que começam
  cada vez mais baixas; se a formação pousar na linha do
  canhão, é invasão consumada — fim de jogo mesmo com vidas.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o PC-6001 em Mode 1 é colorido, e a cena pede as
  fileiras vermelha/amarela/verde, os escudos amarelos, o
  canhão verde e a nave-mãe vermelha distinguíveis de relance.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: o azul faz o papel do espaço (o CG6 não tem
  preto). O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: tiraria o verde e o vermelho, as
  cores-assinatura da formação, e o fundo ficaria magenta.
- O desenho é **incremental**: a cena é desenhada uma vez por
  onda; a formação só é apagada (por fileira) e redesenhada no
  passo da marcha, com sprites pré-deslocados gravados direto
  na VRAM (sem isso os 40 invasores piscavam fileira a fileira);
  canhão, tiro, bombas e nave-mãe são apagados pela própria
  caixa e redesenhados — nada de apagar a tela toda a cada
  quadro.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo de
  jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/10).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover o canhão | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping" =
On**: sem ela o joystick 1 não entra na matriz e nenhum código
do jogo consegue ligá-la de dentro. O teclado virtual funciona
independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`space-invaders.wav`** (fita em áudio; o
jogo tem cerca de 13 KB, então o carregamento leva alguns
minutos).

1. Copie `space-invaders.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `space-invaders.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `space-invaders-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/space-invaders.c` — código-fonte completo e original
  (~1.700 linhas, com o motor reaproveitado dos portes
  anteriores).
- `space-invaders.bin` / `space-invaders.cas` /
  `space-invaders.wav` — principal (modo de jogo/TLOAD, origem
  `0x0100`, 13.580 bytes; BSS termina em `0x360C`, folga de
  2.547 bytes até `0x3FFF` nos 16 KB da máquina base).
- `space-invaders-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (13.333 bytes).
- `space-invaders-v1.zip` — pacote com README, fonte, teste,
  prévias e as fitas (`.wav`/`.cas` das duas versões).
- `space-invaders.map` / `space-invaders-basic.map` — símbolos
  do build (o smoke test lê as variáveis por eles).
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-invaders src/space-invaders.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-invaders-basic src/space-invaders.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título com tabela de pontos, `M` começando no modo teclado
  com 3 vidas/onda 1/40 invasores, `P`/`O` movendo o canhão,
  `M` atirando, formação marchando e soltando bombas, nave-mãe
  cruzando o topo, tiro matando invasor e pontuando, vida extra
  aos 1500, placar espelhado em `MC_SCOREA`, tiro erodindo o
  escudo, nave-mãe abatida pontuando o mistério, bomba tirando
  vida do canhão com renascimento, limpar a formação abrindo a
  onda 2, formação pousando encerrando o jogo (invasão) e fogo
  começando no modo joystick com direita e tiro funcionando.
  `preview.png` e `preview-title.png` saíram daí. Ritmo medido
  no emulador: ~18 passos de marcha em 10 s na onda 1 (o
  projetado é ~17), com a compensação de atraso ligada.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- É uma **recriação a partir de descrições públicas** do clone
  da Compac, não uma conversão da fita: formação, ritmo e
  pontuação seguem a linha clássica do gênero, sem afirmar que
  a fita da revista I/O tinha exatamente estes números.
- A nave-mãe **surge inteira na borda** da tela (não desliza
  entrando pixel a pixel), porque o blit de sprites não recorta
  fora da tela.
- As bombas são de um tipo só (zigue-zague); não há os tipos
  distintos (rolante/predadora) de outras versões, nem o
  "tiro que atravessa" — um tiro por vez, sempre.
- A tela de título leva ~1,5 s para se desenhar por completo
  (texto e escudos são desenhados na hora); o jogo em si roda
  no ritmo projetado.
- Sem música de abertura; os efeitos (tiro, explosões, baixo da
  marcha, nave-mãe, vida extra) são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: tipos de bomba distintos, ajuste
  fino de ritmo/dificuldade depois do primeiro teste real e o
  Shooting Invaders com identidade própria para fechar o par.
