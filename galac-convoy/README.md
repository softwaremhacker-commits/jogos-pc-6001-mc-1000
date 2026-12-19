# GALAC CONVOY MC-1000

Conversão homebrew do clássico de tiro espacial **Galac Convoy**
(PonyCa; versão NEC PC-6001 Mode 1), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras publicamente descritas do jogo — escoltar
um comboio de naves de carga que atravessa a tela, atirando nos
atacantes que se aproximam por cima e mergulham sobre os
cargueiros. Nenhuma ROM foi baixada e nenhum código, desenho ou
som do original foi copiado: sprites, cenário e sons são
originais, feitos para o hardware do MC-1000. Sequência 03 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo de
entrada escolhido por quem começa, desenho incremental com
save-under sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o jogo é de leitura instantânea de quem é quem —
  comboio, escolta e atacantes precisam se distinguir pela cor.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o espaço profundo estrelado, amarelo
  são a escolta e o casco dos cargueiros, vermelho são os
  atacantes, seus tiros e as explosões, verde são os contêineres,
  os tiros da escolta e os marcadores da rota do comboio. O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: o fundo ficaria
  magenta e não haveria azul de espaço nem verde.
- O cenário (estrelas + rota) é desenhado uma vez por onda.
  Dentro da onda, só as entidades que mudam são apagadas e
  redesenhadas, com **save-under** (os bytes da VRAM sob cada
  sprite são guardados antes de desenhar e restaurados ao
  apagar, na ordem inversa do desenho) — nada de apagar a tela
  toda a cada quadro. Cargueiros entrando e saindo pelas bordas
  são recortados pixel a pixel.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto de 255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **O comboio**: 5 cargueiros entram pela esquerda, em fila, e
  atravessam a tela pela rota marcada até sair pela direita. O
  HUD mostra o estado de cada carga (amarelo navegando, verde
  salva, vermelho perdida), pontos, onda e vidas.
- **Os atacantes** surgem no topo, aproximam-se por cima do
  cargueiro-alvo e então **mergulham** sobre ele, acelerando no
  fim do mergulho e corrigindo a mira. Se acertam o cargueiro,
  **a carga é perdida** (e o atacante também). Se passam do
  comboio, passam a ameaçar a escolta; saindo por baixo, voltam
  por cima com novo alvo. Em mergulho, também disparam contra a
  escolta.
- **A escolta** (você) voa na metade inferior da tela e atira
  para cima (até 3 tiros simultâneos, tiro contínuo segurando o
  fogo). Colisão com atacante ou tiro inimigo destrói a escolta:
  perde uma vida e renasce no centro, invulnerável por alguns
  segundos. Começa com **3 vidas**.
- **Pontos**: atacante abatido **100**; cada cargueiro que sai a
  salvo **200**; comboio inteiro salvo na onda, bônus de **500**.
- **Ondas seguintes**: resolvido o comboio (salvo ou perdido),
  vem a próxima onda — mais atacantes simultâneos (até 6),
  surgimento mais frequente, mergulho rápido mais cedo, tiros
  inimigos mais frequentes e comboio um pouco mais veloz. Se o
  **comboio inteiro for perdido**, perde uma vida e a onda se
  repete. Recorde guardado enquanto o programa estiver ligado;
  telas de título e de fim de jogo.
- Som AY original: tiro, explosão, carga salva, cargueiro
  perdido, morte da escolta e fanfarra da onda.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Mover cima/baixo | `Q` (ou `I`) / `A` | cima (ou `I`) / baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`galac-convoy.wav`** (fita em áudio; o jogo
tem cerca de 15 KB, então o carregamento leva alguns minutos).

1. Copie `galac-convoy.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `galac-convoy.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `galac-convoy-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/galac-convoy.c` — código-fonte completo e original
  (~1630 linhas, com o motor reaproveitado dos portes
  anteriores).
- `galac-convoy.bin` / `galac-convoy.cas` / `galac-convoy.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 15.493 bytes;
  BSS termina em `0x3D85`, folga de 635 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `galac-convoy-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.246 bytes; BSS até `0x3F63`).
- `galac-convoy.map` / `galac-convoy-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `galac-convoy-v1.zip` — pacote da versão 1 (fontes, fitas,
  prévias e este README).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o galac-convoy src/galac-convoy.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o galac-convoy-basic src/galac-convoy.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com onda 1/3 vidas/5
  cargueiros, comboio avançando, `O`/`P`/`Q`/`A` movendo a
  escolta, `M` atirando, tiro abatendo atacante e pontuando
  100, mergulho destruindo cargueiro, comboio inteiro salvo com
  bônus avançando para a onda 2, comboio inteiro perdido
  custando vida e repetindo a onda, fogo começando no modo
  joystick com movimento e tiro, colisão destruindo a escolta
  com renascimento, fim de jogo sem vidas e volta ao título.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação das regras descritas, não do programa original:
  número de cargueiros (5), valores de pontos, ritmo das ondas e
  comportamento dos atacantes (aproximação + mergulho com mira
  corrigida) são escolhas desta versão, ajustáveis depois do
  primeiro teste real.
- Os atacantes miram um cargueiro por vez e não formam esquadrões
  nem padrões sincronizados; o tiro inimigo mira só a escolta
  (não destrói carga — quem destrói carga é o mergulho).
- A escolta voa só na metade inferior da tela (não sobe até a
  rota do comboio), para o mergulho continuar legível.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de dificuldade das ondas
  e do ritmo do mergulho depois do teste no MAME4droid.
