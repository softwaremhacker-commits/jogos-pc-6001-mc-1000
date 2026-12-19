# ASTEROID EXPRESS MC-1000

Conversão homebrew inspirada no clássico de ação espacial
Asteroid Express (Dempa, NEC PC-6001 Mode 1), recriada do zero em
C para o **CCE MC-1000** (z88dk, alvo `+mc1000`), a partir apenas
de descrições públicas do jogo. Nenhuma ROM, código, arte ou som
do original foi copiado — desenhos, regras, sons e textos são
originais. Sequência 04 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui, sem dúvida real** (por isso não há
  segunda imagem em RG6): o jogo se lê por cor — nave, asteroide,
  estação e combustível precisam se distinguir de relance, e o
  RG6/HGR (256×192, 2 cores) tiraria exatamente isso. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido deliberadamente:
  azul é o espaço (fundo, com estrelas verdes/amarelas rolando),
  amarelo é a nave, os tiros e as luzes da estação, verde são
  os asteroides, a estação e o HUD, vermelho é o perigo (chama
  do motor, cápsula, alertas e vidas). O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: o fundo ficaria magenta ou
  buff e não haveria azul para o espaço.
- O fundo (espaço + estrelas) é desenhado uma vez; a cada quadro
  só as entidades são apagadas e redesenhadas, com **save-under**
  (os bytes da VRAM sob cada sprite são guardados — todos antes
  de desenhar qualquer um — e restaurados ao apagar, na ordem
  inversa) — nada de apagar a tela toda a cada quadro.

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
  código e a mesma inicialização.

## O jogo

- A nave **atravessa um campo de asteroides com rolagem**
  horizontal (estrelas em parallax, asteroides derivando para a
  esquerda com deriva vertical própria). Desvie para cima/baixo,
  **freie** para a esquerda ou use o **turbo** para a direita —
  o turbo acelera a rolagem e a distância, mas gasta mais
  combustível. **Atire** para abrir caminho.
- **Asteroides** grandes (12×12, 2 tiros, **150 pontos**, o
  primeiro tiro vale 25) e pequenos (8×8, 1 tiro, **100
  pontos**), com dois quadros de crateras alternando. Colidir
  perde uma vida; renasce com invulnerabilidade piscando.
- **Combustível/energia**: o tanque (barra no HUD, verde →
  amarelo → vermelho) drena o tempo todo e o dobro no turbo.
  **Cápsulas** de combustível valem **+320 de tanque e 200
  pontos**. **Estações** de acoplamento surgem periodicamente:
  atravesse pelo **vão central** entre as arcadas para acoplar
  (**tanque cheio + 500 pontos**); bater nas arcadas perde vida.
  Tanque zerado também perde vida (renasce com meio tanque).
- **Setores**: a cada 1500 de distância o setor sobe (+250
  pontos, faixa "SETOR n — MAIS DENSO") e o trecho fica **mais
  denso e mais rápido** (mais asteroides simultâneos, nascimento
  mais frequente, deriva mais veloz). Sobreviver pontua aos
  poucos; **vida extra a cada 10.000 pontos**. Começa com
  **3 vidas**; recorde guardado enquanto o programa estiver
  ligado; telas de título e fim de jogo.
- HUD com pontos, setor, vidas, barra de combustível e
  distância. Som AY original: tiro, impacto, explosão, bônus,
  morte e fanfarra de setor/vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Subir / descer | `Q` (ou `I`) / `A` | cima (ou `I`) / baixo |
| Frear / turbo | `O` / `P` (ou `Y`/`1`) | esquerda / direita (ou `Y`/`1`) |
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

Arquivo principal: **`asteroid-express.wav`** (fita em áudio; o
jogo tem quase 15 KB, então o carregamento leva alguns minutos).

1. Copie `asteroid-express.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione
   `asteroid-express.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `asteroid-express-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/asteroid-express.c` — código-fonte completo e original
  (1580 linhas, com o motor reaproveitado dos portes anteriores).
- `asteroid-express.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 14.672 bytes; BSS termina em
  `0x3A50`, folga de 1.456 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `asteroid-express-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (14.425 bytes).
- `asteroid-express.map` / `asteroid-express-basic.map` —
  símbolos do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `asteroid-express-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o asteroid-express src/asteroid-express.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o asteroid-express-basic src/asteroid-express.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **30/30 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/tanque
  cheio/setor 1, `Q` subindo sem cancelar, `A` descendo, `O`
  freando, `P` turbo, `M` atirando, asteroides nascendo,
  combustível drenando e distância andando, tiro destruindo
  asteroide e pontuando, cápsula reabastecendo, acoplagem pelo
  vão da estação enchendo o tanque, distância virando setor,
  tanque zerado e colisão perdendo vida com renascimento, fogo
  começando no modo joystick com turbo/cima/baixo/tiro
  funcionando. `preview.png` e `preview-title.png` saíram daí
  (a prévia do jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação a partir de descrições públicas: as regras são as
  do gênero (campo com rolagem, tiro, combustível, estações,
  setores mais densos), não uma cópia quadro a quadro do
  original; nomes de itens, valores e ritmo são originais.
- Asteroides grandes não se partem em pequenos ao serem
  destruídos (levam 2 tiros); não há naves inimigas atirando
  nem chefes — o perigo é o campo, as arcadas e o tanque.
- A estação é um anel de duas arcadas com vão central; não há
  animação de acoplagem, só o bônus ao atravessar alinhado.
- Sem música de fundo; os efeitos AY são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: partir asteroides grandes, tiros
  inimigos nos setores altos e ajuste fino de velocidade/
  densidade depois do primeiro teste real.
