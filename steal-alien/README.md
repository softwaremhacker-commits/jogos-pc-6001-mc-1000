# STEAL ALIEN MC-1000

Conversão homebrew de **Steal Alien** (AX-2, ASCII, 1982; versão
NEC PC-6001 Mode 1), recriada do zero em C para o **CCE MC-1000**
(z88dk, alvo `+mc1000`). É uma implementação **original** das
regras publicamente descritas do jogo — roubar o ouro do banco
alienígena evitando a captura, cavando buracos no piso onde os
aliens ficam presos. Nenhuma ROM foi baixada e nenhum código,
desenho ou som do original foi copiado: cofres, sprites e sons
são originais, feitos para o hardware do MC-1000. Sequência 07
do conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo
Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção a
cada varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cena pede cor para separar de relance interior do
  banco, aliens, ouro, pisos e porta. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente: azul é o
  interior noturno do cofre, verde são os aliens, as escadas e
  os cofres de fundo, amarelo são o ouro e os pisos, vermelho
  são o ladrão, a porta do banco e o alarme. O CSS=1 (buff,
  ciano, magenta, laranja) foi descartado: tiraria o verde dos
  aliens e o azul da noite, as cores que identificam cada
  elemento de relance.
- A cena é desenhada uma vez por nível, na transição. Dentro do
  nível, só as entidades que mudam (ladrão e aliens) são
  apagadas e redesenhadas, com **save-under** (os bytes da VRAM
  sob cada sprite são guardados antes de desenhar e restaurados
  ao apagar); buraco cavado/fechado e ouro recolhido repintam só
  o pedaço de piso afetado — nada de apagar a tela toda a cada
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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100, pois o placar passa de
  255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Cofre de cinco andares** ligados por escadas (uma escada
  entre cada par de andares, em posição que muda por cofre).
  Três cofres fixos se repetem em ciclo, cada volta um **nível**
  com mais aliens (3 no nível 1, até 5), aliens mais rápidos e
  menos tempo de alarme.
- **Seis sacos de ouro** por nível, espalhados pelos andares:
  cada um vale **100 pontos**. Com todo o ouro recolhido, a
  **porta do banco** no topo abre (fica verde, "SAI"); chegar a
  ela vence o nível: **500 pontos + 10 por segundo** restante do
  alarme. Vida extra a cada 5000 pontos (máximo de 5).
- **Buracos no piso** são a arma do ladrão: o fogo cava um
  buraco no pedaço de piso logo à frente (não dá para cavar no
  térreo nem sobre a escada). O buraco fica aberto por **6
  segundos** e depois o piso fecha sozinho.
  - **Alien que pisa no buraco fica preso** nele por 4 segundos
    (**50 pontos**) e depois sai; se o piso fechar com ele
    dentro, ele some do cofre por um tempo e rende **200
    pontos** (renasce no topo, longe do ladrão).
  - O ladrão pode **atravessar sobre a cabeça** de um alien
    preso, mas buraco vazio não sustenta: pisar nele é cair para
    o andar de baixo — fuga útil, ou tombo para cima de outro
    alien.
- **Aliens perseguem**: no mesmo andar correm atrás do ladrão;
  em outro andar, vão até a escada que leva na direção dele e
  sobem/descem atrás. Encostar num alien livre é **captura**:
  perde uma vida e renasce no térreo (o ouro já recolhido fica
  recolhido; os buracos fecham e os aliens voltam aos postos).
- **Relógio do alarme** no HUD (100 s no nível 1, menos a cada
  nível, mínimo de 60 s): zerar também custa uma vida. Começa
  com 3 vidas; recorde guardado enquanto o programa estiver
  ligado; telas de título e fim de jogo.
- Som AY original: cavar, ouro, alien preso, piso fechando,
  porta abrindo, captura e fanfarra da fuga.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Correr esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir escada | `Q` (ou `I`) sobre a escada | cima sobre a escada |
| Descer escada | `A` sobre a escada | baixo sobre a escada |
| Sair da escada num piso | `O`/`P` ao passar pelo piso | esquerda/direita ao passar pelo piso |
| Cavar buraco à frente | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".
Para sair da escada num andar do meio, segure a direção junto
com o sobe/desce: ao passar pelo nível do piso, o ladrão sai.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`steal-alien.wav`** (fita em áudio; o jogo
tem quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `steal-alien.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `steal-alien.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `steal-alien-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/steal-alien.c` — código-fonte completo e original
  (~1850 linhas, com o motor reaproveitado dos portes
  anteriores).
- `steal-alien.bin` / `steal-alien.cas` / `steal-alien.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 15.970 bytes;
  BSS termina em `0x3F62`, folga de 158 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `steal-alien-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (15.723 bytes).
- `steal-alien.map` / `steal-alien-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `steal-alien-v1.zip` — pacote da versão 1 (fitas, fontes,
  README, prévias e teste).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o steal-alien src/steal-alien.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o steal-alien-basic src/steal-alien.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **28/28 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/nível 1/3
  aliens, `P` correndo, escada subindo um andar, fogo cavando
  buraco e o piso fechando sozinho, alien preso no buraco
  pontuando, captura tirando vida com renascimento, ouro
  pontuando, fuga pela porta vencendo o nível com mais aliens
  mais rápidos no nível 2, alarme com tempo zero tirando vida,
  fim de jogo e recomeço, fogo começando no modo joystick com
  direita/baixo/fogo funcionando e alien subindo a escada atrás
  do ladrão. `preview.png` e `preview-title.png` saíram daí (a
  prévia do jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação das regras descritas, não cópia do original: os
  **três cofres** são desenhos próprios de cinco andares com uma
  escada por andar; o original pode variar o traçado e o número
  de andares/escadas por fase.
- A perseguição dos aliens é direta (mesmo andar atrás do
  ladrão; outro andar, pela escada mais próxima do caminho):
  não há o comportamento exato de cada alien do original, nem
  aliens que evitem buracos já abertos — eles caem neles como
  manda a regra.
- Um buraco por aperto de fogo, sempre no pedaço de piso à
  frente; não dá para cavar no térreo, sobre a escada nem dois
  buracos no mesmo pedaço. O ladrão não pula: a fuga é correr,
  escada e cair pelo buraco.
- Sem música de fundo nem os sons do original; os efeitos são
  originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: mais cofres, aliens que hesitem
  diante de buracos e ajuste fino de velocidade/tempo depois do
  primeiro teste real.
