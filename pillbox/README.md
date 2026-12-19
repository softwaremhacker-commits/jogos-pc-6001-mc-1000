# PILLBOX MC-1000

Conversão homebrew inspirada no clássico de ação/defesa do
cartucho norte-americano PC-6001A (Pillbox), recriada do zero em
C para o **CCE MC-1000** (z88dk, alvo `+mc1000`). Código,
desenhos, regras detalhadas e sons são originais — nenhum código
ou gráfico do cartucho original foi copiado. Sequência 13 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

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
  2 cores): a cena pede cor para distinguir de relance céu,
  campo, casamata e inimigos, e os objetos são grandes o
  bastante para 128×192. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: azul é o céu e a
  fresta/porta da casamata, verde é o campo, os morros e os
  sacos de areia, amarelo é a terra, a cúpula, as nuvens e os
  projéteis, vermelho são tanques, aviões, canhão e explosões.
  O CSS=1 (buff, ciano, magenta, laranja) foi descartado: o céu
  ficaria magenta e não haveria verde para o campo nem azul
  para o céu, as duas cores principais da cena.
- A cena (céu, nuvens, morros, casamata com sacos de areia e
  terra) é desenhada uma vez por transição. Tanques, aviões,
  projéteis e bombas são apagados e redesenhados com
  **save-under** (os bytes da VRAM sob cada entidade são
  guardados antes de desenhar e restaurados ao apagar); canhão
  e pontinhos da mira são apagados repintando o fundo
  procedural — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, pois o placar passa de
  255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- Você defende a **casamata** no centro do campo, com **100 de
  integridade** (barra no HUD), **30 tiros** de munição e **3
  kits de reparo** no início.
- **Tanques** avançam pelos dois lados; ao chegar à distância
  de tiro, param e **bombardeiam a casamata** em arco (impacto
  direto −6, queda perto −3). **Aviões** cruzam o céu e soltam
  **bombas** (impacto direto −10, queda perto −5).
- O canhão mira em **11 ângulos** (esquerda/direita) com
  **força de 1 a 5** (cima/baixo); os **pontinhos vermelhos**
  mostram o começo da trajetória prevista, calculada com a
  mesma física do tiro (gravidade). Até 4 projéteis seus no ar
  ao mesmo tempo, com pequena pausa entre tiros.
- **Abates:** tanque **100 pontos**, avião **150 pontos**.
- **Reparo:** segurar **baixo+fogo juntos** gasta um kit e
  restaura **+25** de integridade (não gasta se a casamata
  estiver inteira ou sem kits).
- **Ondas:** cada onda traz uma cota de inimigos (8 na primeira,
  +2 por onda; a cada 3 inimigos, um avião), surgindo cada vez
  mais rápido e atirando com mais frequência. Limpar a onda dá
  **bônus de 250 pontos, +18 de munição, +1 kit** (máximo 5) e
  **+15 de reparo parcial**, com letreiro de nova onda.
- **Fim de jogo:** casamata destruída (integridade zero) ou
  **sem munição com inimigos em campo**. Recorde guardado
  enquanto o programa estiver ligado; telas de título e de fim
  de jogo com onda, abates e motivo do fim.
- Som AY original: tiro, explosão, impacto na casamata, reparo,
  virada de onda, clique seco sem munição e fim de jogo.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mirar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Força do tiro +/− | `Q` (ou `I`) / `A` | cima / baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Reparar (gasta kit) | `A`+`M` juntos | baixo+fogo juntos |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
aumenta a força; no modo joystick, o mesmo ponto elétrico é o
"baixo" (diminui a força, e com fogo repara).

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`pillbox.wav`** (fita em áudio; o jogo tem
quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `pillbox.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `pillbox.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `pillbox-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/pillbox.c` — código-fonte completo e original (~1490
  linhas, com o motor reaproveitado dos portes anteriores).
- `pillbox.bin` / `pillbox.cas` / `pillbox.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.791 bytes; BSS
  termina em `0x3EAF`, folga de 336 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `pillbox-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (15.544 bytes).
- `pillbox.map` / `pillbox-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `pillbox-v1.zip` — pacote da versão 1 (fontes, fitas,
  prévias, README e teste).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o pillbox src/pillbox.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o pillbox-basic src/pillbox.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **28/28 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com casamata 100,
  munição 30 e onda 1, `P`/`O` mirando, `Q`/`A` ajustando a
  força sem cancelar, `M` atirando e gastando munição, inimigos
  surgindo, tiro em arco destruindo tanque (+100), tiro
  vertical derrubando avião (+150), tanque em posição
  bombardeando e ferindo a casamata, reparo `A+M` gastando kit
  e restaurando, fogo começando no modo joystick com
  mira/força/tiro funcionando, e fim de jogo com volta ao
  título. `preview.png` (melhor quadro de uma janela) e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação da mecânica clássica de defesa, não do cartucho:
  layout, cotas de onda, danos e pontuação são desenho próprio
  para o MC-1000; não há os modos/níveis nem os gráficos do
  original do PC-6001A.
- Tanques param à distância e bombardeiam; não avançam sobre a
  casamata nem há infantaria, canhões antiaéreos separados ou
  segundo jogador.
- A mira tem 11 ângulos e 5 forças discretas, com pontinhos de
  trajetória só do trecho inicial — acertar avião rápido pede
  antecipar o movimento.
- O reparo é instantâneo ao gastar o kit (com pausa de ~1 s
  entre reparos); não há tripulação exposta nem tempo de obra.
- Sem música de fundo; os efeitos AY são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: tanques com blindagem nas ondas
  altas, avião mergulhador e ajuste fino de dificuldade depois
  do primeiro teste real.
