# HEAD-ON MC-1000

Conversão homebrew inspirada no clássico da pista circular
(Head-On, AX-6, ASCII, 1982, PC-6001 Mode 1), recriada do zero
em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`).
Implementação **original**: nenhuma ROM, código, arte ou som do
original foi copiado — desenhos, tabelas trigonométricas e sons
são originais, feitos para o hardware do MC-1000. Sequência 10
do conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo em
2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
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
  2 cores): a cena pede cor para separar de relance grama,
  asfalto, carro do jogador e carros contrários. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é a grama (fora da pista e ilha
  central) e os pontos coletáveis, azul é o asfalto, amarelo é
  o carro do jogador, as faixas tracejadas e as bordas, e
  vermelho são os carros em sentido contrário. O CSS=1 (buff,
  ciano, magenta, laranja) foi descartado: não haveria verde
  para a grama nem azul para o asfalto, as duas cores da cena.
- A pista (asfalto elíptico, ilha, faixas, largada quadriculada
  e os 48 pontos) é desenhada uma vez por fase, na transição.
  A cada quadro só os carros são apagados e redesenhados, com
  **save-under** (os bytes da VRAM sob cada carro são guardados
  antes de desenhar e restaurados ao apagar) — nada de apagar a
  tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, pois o placar passa de
  255 dezenas com facilidade).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não**
  são encadeados: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **4 pistas concêntricas** (elipses) ao redor de uma ilha
  central. O jogador gira num sentido e os carros contrários no
  outro: **todo encontro é uma colisão frontal em potencial**, e
  trocar de pista é a única defesa.
- **48 pontos por fase** (12 por pista, verdes com centro
  amarelo). Coletar todos avança de fase, com bônus de
  **100 × fase**. Cada ponto vale **10**, ou **20 em turbo**.
- **3 vidas**; bater de frente perde uma vida, mostra a explosão
  e reposiciona os carros com invulnerabilidade breve (carro
  piscando). **Vida extra a cada 5000 pontos** (até 5).
- **Fases**: a fase 1 tem 2 carros contrários, a 2 tem 3, da 3
  em diante são 4 — e eles ficam mais rápidos a cada fase. Os
  contrários também **trocam de pista** de tempos em tempos, às
  vezes mirando a pista do jogador.
- **Turbo** (fogo segurado): o carro anda ~60% mais rápido e o
  ponto vale o dobro — mas o tempo de reação para desviar cai
  na mesma proporção.
- HUD com pontos, pontos que faltam, vidas e fase; telas de
  título (com demonstração dos carros girando), de troca de
  fase e de fim de jogo; recorde guardado enquanto o programa
  estiver ligado.
- Som AY original: ronco do motor (sobe no turbo), ponto,
  troca de pista, batida com ruído, fanfarra de fase e de vida
  extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Pista de dentro | `Q` (ou `I`) | cima (ou `I`) |
| Pista de fora | `A` | baixo |
| Turbo (segurar) | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
vai para dentro; no modo joystick, o mesmo ponto elétrico é o
"baixo" (para fora).

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`head-on.wav`** (fita em áudio; o jogo tem
quase 13 KB, então o carregamento leva alguns minutos).

1. Copie `head-on.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `head-on.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `head-on-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/head-on.c` — código-fonte completo e original (~1030
  linhas, com o motor reaproveitado dos portes anteriores).
- `head-on.bin` / `head-on.cas` / `head-on.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 12.794 bytes; BSS
  termina em `0x32FA`, folga de 3.333 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `head-on-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (12.547 bytes).
- `head-on.map` / `head-on-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `head-on-v1.zip` — pacote com fontes, fitas, README e prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o head-on src/head-on.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o head-on-basic src/head-on.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **24/24 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título com pista/grama, `M` começando no modo teclado com
  3 vidas/fase 1/48 pontos/2 contrários, carro girando, `Q`
  trocando para dentro e `A` para fora, turbo pelo fogo,
  coleta de ponto pontuando, colisão frontal perdendo vida e
  reposicionando, fim de jogo na última vida com volta ao
  título, último ponto avançando para a fase 2 (48 pontos
  novos, 3 contrários, bônus) e fogo começando no modo
  joystick com cima/baixo trocando de pista.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- A pista é uma **elipse** (para caber nas 128×192 do CG6 com
  HUD), não o retângulo arredondado do original; são 4 pistas
  concêntricas e 48 pontos por fase.
- Os carros têm 3 poses (horizontal, vertical e diagonal), não
  rotação contínua; nas curvas eles "viram" em degraus.
- Os contrários trocam de pista por regra simples (às vezes
  mirando o jogador), sem a IA completa do original; não há
  modo de 2 jogadores nem variação de velocidade do jogador
  além do turbo.
- Sem a música de abertura do original; os efeitos e o ronco do
  motor são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade e da
  janela de colisão depois do primeiro teste real, e poses
  diagonais desenhadas em vez de quadradas.
