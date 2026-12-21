# RUNNER MC-1000

> **EXIGE ROM B + expansão PL48 (48 KB).** Conjunto
> **“PC 6001 - PL48 + MC 1000”** de Marcelo Coelho Silva. Não é
> versão para a máquina base de 16 KB nem para a ROM A sozinha:
> usar com a PL48 conectada e a ROM B.

Conversão homebrew de **Runner** (ONION software, 1983; NEC
PC-6001, RAM 32K), recriada do zero em C para o **CCE MC-1000**
(z88dk, alvo `+mc1000`). É uma implementação **original** a
partir da descrição pública escassa do jogo — o personagem
**corre sem parar** e o jogador **ajusta a direção e o raio**
(de curva) para **destruir inimigos e objetos**. Nenhuma ROM foi
baixada e nenhum código, desenho ou som do original foi
copiado: arena, sprites e sons são originais, feitos para o
hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

A mecânica concreta é interpretação nossa dessa descrição,
declarada aqui: arena vista de cima, corredor em movimento
perpétuo em 16 rumos, raio de curva de 1 a 5 (fechado gira
rápido e corre devagar; aberto gira devagar e corre rápido) e
tiro para destruir drones e caixas, em ondas cada vez mais
cheias e rápidas.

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
- **CG6 é o modo certo aqui, sem dúvida real contra o RG6**
  (256×192 em 2 cores): a cena pede cor para separar de relance
  piso, raias, parede, caixas, drones e corredor. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o piso da arena, verde são as raias,
  amarelo são a parede, as caixas e o corredor, vermelho são os
  drones e o perigo. O CSS=1 (buff, ciano, magenta, laranja)
  foi descartado: o piso ficaria magenta e não haveria o verde
  das raias nem o azul do piso.
- A arena é desenhada uma vez por onda, na transição. Dentro da
  onda, só as entidades que mudam (corredor, drones, tiros) são
  apagadas e redesenhadas, com **save-under** (os bytes da VRAM
  sob cada sprite são guardados antes de desenhar e restaurados
  ao apagar) — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- O corredor **nunca para**: avança sempre no rumo atual (16
  rumos). Esquerda/direita **giram a direção**; cima/baixo
  **ajustam o raio de curva** de 1 (fechado: gira rápido, corre
  devagar) a 5 (aberto: gira devagar, corre rápido), mostrado
  no HUD. Bater na parede **rebate** o rumo.
- **Fogo atira** no rumo atual (segurar repete com cadência).
  Destruir **drones** vale **100 pontos**; destruir **caixas**
  (objetos) vale **50**. Caixa é sólida: bater nela inverte o
  rumo, sem destruí-la — para destruir, atire.
- **Ondas:** a onda 1 tem 3 drones e 3 caixas; cada onda soma
  um drone e uma caixa (até 6 de cada), os drones perseguem
  mais rápido e o corredor corre um pouco mais. Destruir
  **todos** os alvos vence a onda e ganha **250 + 50×onda**
  pontos. Sobreviver correndo também pontua: **10 pontos** por
  segundo.
- **3 vidas** (vida extra a cada 5.000 pontos, até 5). Drone
  encostando perde vida; renasce no centro da arena, rumo
  leste, raio 3, com invulnerabilidade breve piscando e os
  drones de volta às posições de partida (alvos já destruídos
  continuam destruídos). Recorde guardado enquanto o programa
  estiver ligado; telas de título e fim de jogo.
- Som AY original: tiro, ajuste de raio, batida, explosão,
  morte, vida extra e fanfarra da onda vencida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Girar a direção | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Fechar o raio de curva | `Q` (ou `I`) | cima |
| Abrir o raio de curva | `A` | baixo |
| Atirar | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
fecha o raio; no modo joystick, o mesmo ponto elétrico é o
"baixo" e abre o raio.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar

Arquivo principal: **`runner.wav`** (fita em áudio), com a
**PL48 conectada e a ROM B** (48 KB).

1. Copie `runner.wav` para a pasta de fitas do emulador/máquina
   (nome exato, sem sufixo `(1)`).
2. Inicie o MC-1000 com PL48 + ROM B até o prompt `OK` do BASIC.
3. Monte `runner.wav` como fita cassete. (Só estar na pasta não
   monta a fita.)
4. Rebobine a fita.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Dê **Play** na fita e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `runner-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. Os WAV usam **`--fast`** (declarado: pensado para
emulador); para um MC-1000 real, gerar sem `--fast`.

## Arquivos e tamanhos

- `src/runner.c` — código-fonte completo e original (1.602
  linhas, com o motor reaproveitado dos portes anteriores).
- `runner.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`): binário de **13.132 bytes**,
  `.cas` de 13.143 bytes, `.wav` de 5.652.996 bytes; BSS
  termina em `0x344C`. Dentro do orçamento de 48 KB da
  PL48 + ROM B exigida pelo conjunto.
- `runner-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`:
  binário de **12.885 bytes**, `.cas` de 12.896 bytes, `.wav`
  de 5.548.008 bytes; BSS termina em `0x362A`.
- `runner-v1.zip` — pacote v1 com fontes, README, prévias,
  build, smoke test e as fitas WAV/CAS das duas variantes.
- `runner.map` / `runner-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o runner src/runner.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o runner-basic src/runner.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra o orçamento de 48 KB (PL48 + ROM B).
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **30/30 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/onda 1/
  raio 3/6 alvos, corrida sem parar sem tecla, `P`/`O` girando
  nos dois sentidos, `Q` fechando e `A` abrindo o raio, `M`
  atirando, tiro destruindo drone (+100) e caixa (+50), parede
  rebatendo o rumo, caixa sólida invertendo sem ser destruída,
  drone encostando matando com renascimento no centro, limpar
  os alvos vencendo a onda e subindo a seguinte com mais alvos,
  game over e recomeço, fogo começando no modo joystick com
  direita girando e cima/baixo ajustando o raio.
  `preview.png` e `preview-title.png` saíram daí (guardando o
  melhor quadro completo de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade, leitura de teclado/joystick de tela
  e o comportamento com a PL48 + ROM B de verdade — é o teste do
  Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- A descrição pública de Runner é escassa (corre sem parar;
  ajustar direção/raio; destruir inimigos/objetos). Arena vista
  de cima, 16 rumos, raio de curva 1–5 com velocidade acoplada,
  tiro, drones perseguidores, caixas sólidas e ondas são
  **interpretação nossa**, não fato do original de 1983.
- Drones perseguem em linha reta, sem desvio de caixas nem
  formação; caixas não se movem e só saem a tiro.
- O corredor só atira no rumo em que corre; não há tiro
  lateral, bomba, escudo nem item de velocidade.
- Sem bônus de tempo nem placar de distância separado; o placar
  é alvos destruídos + ondas vencidas + sobrevivência.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade/giro e da
  perseguição dos drones depois do primeiro teste real, e
  eventual modo de destruição por contato se o Marcelo preferir
  essa leitura do “destruir” original.
