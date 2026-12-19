# SPACE ENEMY MC-1000 (PC-6001 / ASCII AX-6)

Conversão homebrew do **Space Enemy da ASCII (AX-6, 1982) para o
NEC PC-6001 em Mode 1**, recriada do zero em C para o **CCE
MC-1000** (z88dk, alvo `+mc1000`), a partir da descrição do jogo:
tiro espacial em que a nave defende a base de ondas de inimigos
que mergulham e atiram. Nenhuma ROM, código, desenho ou som do
original foi copiado: sprites, sons e regras de detalhe são
originais. Sequência 10 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo Coelho Silva em 2026-12-18. Não confundir com
o Space Enemy avulso em Mode 4.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados. O blit de
sprites 12×8 e o save/restore-under são em assembly próprio:
com 18 inimigos na tela, o blit genérico dos portes anteriores
(laço de deslocamento por byte) e o save-under em C eram lentos
demais e estouravam os 16 KB.

## Identidade própria no conjunto

O conjunto já tem dois clones de Space Invaders (o da Compac e o
Shooting Invaders). Este aqui é outro jogo:

- **A formação não marcha nem desce degrau a degrau**: 3 fileiras
  × 6 = **18 inimigos** pairam balançando no topo (comandantes
  vermelhos **60**, caçadores amarelos **40**, batedores verdes
  **30** pontos) e **se desprendem um a um em mergulhos curvos**,
  corrigindo a rota em direção ao alvo e acelerando na descida.
  Derrubar no mergulho (ou na volta) vale **o dobro**.
- **Dois tipos de mergulho**: o de passagem mira a nave, atira
  durante a descida, puxa para cima e **volta ao seu lugar na
  formação**; o **kamikaze** (piscando em vermelho, com sirene)
  mira uma das cúpulas e **bate nela**, tirando 2 de
  integridade. A proporção de kamikazes cresce a cada onda.
- **A base é o objetivo**: 3 cúpulas amarelas com 4 de
  integridade cada (pips verdes/vermelhos sobre cada uma, com
  rachaduras e escombros conforme apanham). Tiro inimigo que
  acerta a cúpula tira 1. **Se as três caírem, é fim de jogo
  mesmo com vidas sobrando.** Entre ondas, cada cúpula
  sobrevivente repara 1 ponto e a onda limpa paga bônus de
  integridade (50 por ponto restante + 100 por onda).
- **A nave tem dois tiros simultâneos** e se move também na
  vertical, numa faixa de defesa sobre as cúpulas — subir
  encurta o tiro, mas expõe a nave ao mergulhador. Não há
  escudos erodíveis nem nave-mãe.
- **3 vidas, vida extra a cada 5000 pontos.** Ondas seguintes:
  mergulhos mais frequentes, até 4 mergulhadores simultâneos,
  mais kamikazes, tiros inimigos mais rápidos e frequentes.
  Com 6 ou menos inimigos, os restantes mergulham sem parar.
- Som AY original: tiro, explosão, sirene do mergulho, impacto
  na base/nave, onda completa e vida extra.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o PC-6001 em Mode 1 é colorido, e a cena pede
  fileiras vermelha/amarela/verde, cúpulas amarelas e nave
  verde distinguíveis de relance. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente: o azul faz o
  papel do espaço (o CG6 não tem preto), o verde é a nave e os
  batedores, o amarelo são os caçadores e as cúpulas e o
  vermelho são os comandantes, o kamikaze piscante e o perigo.
  O CSS=1 (buff, ciano, magenta, laranja) foi descartado:
  tiraria o verde e o vermelho e o fundo ficaria magenta.
- O desenho é **incremental com save-under**: a cena (estrelas,
  solo, cúpulas, HUD) é desenhada uma vez por onda/transição;
  nave e inimigos guardam os bytes da VRAM sob si antes de
  desenhar e os restauram ao apagar, na ordem inversa do
  desenho. A formação estável (mesmo balanço) nem apaga nem
  redesenha — só quem muda de posição ou aparência; os tiros,
  finos, apagam pela própria caixa. Nada de apagar a tela toda
  a cada quadro.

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
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir/descer na faixa | `Q` / `A` (ou `I`/`A`) | cima/baixo |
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

Arquivo principal: **`space-enemy.wav`** (fita em áudio; o jogo
tem quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `space-enemy.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `space-enemy.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `space-enemy-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/space-enemy.c` — código-fonte completo e original (~2065
  linhas, com o motor reaproveitado dos portes anteriores e
  blit/save-under em assembly próprio).
- `space-enemy.bin` / `space-enemy.cas` / `space-enemy.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 15.976 bytes;
  BSS termina em `0x3F68`, folga de 151 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `space-enemy-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.729 bytes).
- `space-enemy.map` / `space-enemy-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (com
  mergulhador no meio da descida) e do título capturadas nesse
  teste.
- `space-enemy-v1.zip` — pacote com README, fontes, teste,
  prévias e fitas (principal e BASIC).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-enemy src/space-enemy.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-enemy-basic src/space-enemy.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **28/28 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 18 inimigos/3
  vidas/base 12, `P`/`O` movendo, `Q` subindo e `A` descendo na
  faixa de defesa, `M` atirando, mergulho natural com tiro do
  mergulhador, tiro derrubando mergulhador com pontos dobrados,
  kamikaze batendo na cúpula central e tirando integridade,
  onda limpa pagando bônus e abrindo a onda 2, tiro inimigo
  matando a nave com renascimento, cúpulas zeradas derrubando a
  base mesmo com vidas, fogo começando no modo joystick com
  direita/baixo/fogo funcionando. `preview.png` e
  `preview-title.png` saíram daí (a prévia do jogo guarda o
  melhor quadro com mergulhador na tela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **18 inimigos em 3 fileiras em todas as ondas**; a dificuldade
  cresce por frequência de mergulho, kamikazes e tiros, não por
  fileira extra (não coube nos 16 KB com o save-under de todos).
- Sem segundo quadro de animação dos inimigos: a formação
  balança de lado e sobe/desce 1 px; o kamikaze pisca com o
  sprite vermelho do comandante.
- Os tiros apagam pela própria caixa e podem apagar uma estrela
  do fundo ao passar; sobreposição rara entre mergulhador e
  formação pode deixar um resíduo de um quadro.
- A variante BASIC (`LOAD` + `RUN`) tem BSS até `0x4146`, acima
  dos 16 KB da máquina base — a principal (TLOAD) é a que cabe
  nos 16 KB, como nos portes anteriores; a BASIC é reserva para
  máquina/emulador com mais RAM.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  mergulhos e da cadência de tiro depois do primeiro teste real.
