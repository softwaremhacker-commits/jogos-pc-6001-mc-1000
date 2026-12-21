# BREAK THROUGH MC-1000

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior. Conjunto
> **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
> em 2026-12-18. Não publicado ainda.

Conversão homebrew do **Break Through** (Compac, NEC PC-6001,
Mode 2 Page 2 = 32 KB, conforme o catálogo de candidatos do
PC-6001), recriada do zero em C para o **CCE MC-1000** (z88dk,
alvo `+mc1000`). É uma implementação **original**: nenhuma ROM
foi baixada e nenhum código, desenho ou som do original foi
copiado — layouts, sprites e sons são originais, feitos para o
hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

> **Dúvida sinalizada:** não foi localizada descrição pública
> detalhada da jogabilidade do original (só título, editora e
> modo de memória no catálogo e nas listas de cassetes). A
> leitura adotada é a do gênero sugerido pelo título na época:
> abrir caminho ("break through") através de muralhas de blocos
> com raquete e bola, no escopo expandido que os 48 KB
> permitem. Se o Marcelo tiver descrição, foto ou memória do
> original, as regras se ajustam a ela.

## Diferença para o Break Out já feito (16 KB)

O conjunto de 16 KB já tem o Break Out do AX-1/Mode 1
(`break-out-mc1000`: parede 10×6, 4 padrões, 1 bola). Este é
outra conversão, do avulso de 32 KB, com o escopo da PL48:

| | Break Out (16 KB) | Break Through PL48 (este) |
|---|---|---|
| Muralha | 10×6 | **12×8** (até 96 blocos) |
| Layouts | 4 padrões | **12 muralhas nomeadas** |
| Bolas | 1 | **até 3 (multibola)** |
| Blocos especiais | 2 pancadas | **2–3 pancadas, aço indestrutível, explosivo em cadeia, guarda-cápsula** |
| Cápsulas | não | **7** (W larga, M multibola, S lenta, L laser, C cola, + vida, B muro) |
| Combo | não | **bônus por blocos sem tocar na raquete** |
| Partículas | não | **explosão de 6 partículas por bloco** |
| Dificuldade | 1 | **3** (O/P no título) |
| Som | efeitos | efeitos + **linha de baixo** no canal B do AY |

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**
(BSS termina em `0x4BC4`, conferido no `.map`) e a VRAM CG6
segue em `0x8000`. Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), **bit1 CSS=0**, bit0=0 (acesso da
  CPU à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cena pede cor para separar fundo, fileiras,
  aço, explosivo, cápsula e bola de relance. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul
  é o céu noturno com estrelas, as fileiras alternam
  vermelho/amarelo/verde, o aço é verde com rebites amarelos,
  o explosivo é vermelho com núcleo amarelo, a cápsula é
  vermelha com a letra amarela e a bola é amarela com centro
  vermelho. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: o fundo ficaria magenta ou buff claro e a bola
  perderia contraste.
- A muralha é desenhada uma vez por fase. Dentro da fase, só
  o que muda é apagado e redesenhado no retângulo antigo
  (bolas, cápsula, laser, partículas, raquete), redesenhando
  os blocos vivos e estrelas que estavam sob eles — nada de
  apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware; temporização
  compensada por dt.
- Leitura direta da matriz pelo AY-3-8910, reescrevendo o
  registrador de direção (reg7=`0x5A`: tons A+B, ruído no C,
  IOA saída, IOB entrada) a cada varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva e **também
  exige PL48 + ROM B** (passa de 16 KB igual).

## O jogo

- **12 muralhas nomeadas** de 12×8 blocos (A Primeira Muralha,
  Xadrez de Pedra, A Pirâmide, As Torres de Aço, O Cofre, O
  Coração, A Fortaleza, As Colunas, O Escudo, Campo Minado, A
  Caixa Forte e O Muro Final), com banner de fase entre elas;
  depois da 12ª o ciclo recomeça mais rápido e com blocos
  reforçados. Limpar os blocos destrutíveis avança de fase e
  paga **500 + 50 por fase** de bônus.
- **Blocos:** comuns de 1 a 3 pancadas (10 a 80 pontos por
  fileira, de baixo para cima), **aço** indestrutível (só
  quica; não conta para limpar a fase), **explosivo** que leva
  os 8 vizinhos em cadeia e **guarda-cápsula**. A bola acelera
  a cada 10 blocos quebrados na fase.
- **Combo:** blocos quebrados sem a bola tocar na raquete
  somam bônus crescente (+5 por bloco da sequência, teto +50),
  mostrado como `X3`, `X4`… no HUD; o toque na raquete zera.
- **Cápsulas** caem dos blocos guarda-cápsula e a cada 8
  blocos quebrados; pegar vale 100 pontos:
  **W** raquete larga, **M** multibola (até 3; só perde vida
  quando cai a última), **S** bola lenta, **L** laser (fogo
  atira dois raios que quebram blocos), **C** cola (a bola
  gruda na raquete e relança no fogo, com o ângulo do ponto
  onde grudou), **+** vida extra e **B** muro amarelo no fundo
  que salva a bola uma vez. W/L/C duram cerca de 30 segundos.
- **3 vidas** (4 no fácil), vida extra a cada 8.000 pontos.
  No saque a bola acompanha a raquete; fogo/`M` lança,
  alternando o lado da saída. O ângulo sai da zona do impacto
  na raquete: centro quase reto, bordas bem inclinadas.
- **Dificuldade** no título com `O`/`P`: fácil (4 vidas,
  raquete de 24, bola mais lenta), normal (3 vidas, raquete
  de 20) e difícil (3 vidas, raquete de 16, bola mais rápida).
- Som AY original: efeitos no canal A (raquete, parede,
  bloco por fileira, explosão com ruído, perda, fase, vida) e
  linha de baixo no canal B durante título e jogo. Recorde
  guardado enquanto o programa estiver ligado.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover a raquete | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Lançar a bola / relançar da cola | `M` ou espaço | botão de fogo (ou `9`) |
| Atirar o laser (com a cápsula L) | `M` ou espaço | botão de fogo (ou `9`) |
| Título: dificuldade | `O`/`P` | esquerda/direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente. **Atenção:** este jogo exige a
configuração com **ROM B + PL48 (48 KB)**; no MC-1000 base de
16 KB ele não carrega.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`break-through.wav`** (fita em áudio; o
jogo tem 19 KB, então o carregamento leva alguns minutos).

1. Copie `break-through.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie a máquina **com ROM B + PL48**
   até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `break-through.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, escolha a dificuldade com `O`/`P` e
   comece com **`M`** (teclado) ou com o **fogo do joystick**.

### Se não carregar

- **Versão alternativa (BASIC):** `break-through-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/break-through.c` — código-fonte completo e original
  (1.846 linhas, com o motor reaproveitado dos portes
  anteriores).
- `break-through.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **19.140 bytes**; BSS termina
  em `0x4BC4`, abaixo da janela da VRAM em `0x8000`).
- `break-through-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**18.893 bytes**, também exige PL48).
- `break-through-v1.zip` — pacote v1 (WAV principal e de
  reserva, CAS, README, prévias, fonte, build e smoke test).
- `break-through.map` / `break-through-basic.map` — símbolos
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o break-through src/break-through.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o break-through-basic src/break-through.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho da principal
  conferido acima dos 16 KB (exige PL48) e BSS abaixo de
  `0x8000`.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **36/36 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, dificuldade O/P no título, `M` começando no modo
  teclado com 3 vidas/fase 1/96 blocos, `O`/`P` movendo a
  raquete com a bola acompanhando no saque, `M` lançando,
  bola quebrando blocos sozinha em 7 s, bloco pontuando com
  combo, 10º bloco acelerando, ângulo centro/bordas zerando o
  combo, cápsulas M (multibola de 3), W (larga) e B (muro
  salvando a bola uma vez), laser quebrando bloco, perda de
  vida e volta ao saque, game over e retorno ao título,
  último bloco avançando para a fase 2 (49 blocos) e fogo
  começando no modo joystick com direita e lançamento
  funcionando. `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita na
  configuração ROM B + PL48, cores exatas, ritmo/velocidade e
  leitura de teclado/joystick de tela no MAME4droid de verdade
  — é o teste do Marcelo. Se algo parecer errado, uma foto da
  tela ajuda a diagnosticar.

## Limitações declaradas

- **A jogabilidade original não foi localizada em descrição
  pública** (ver a dúvida sinalizada no topo): as 12 muralhas,
  cápsulas, combo e demais regras são criação original a
  partir do título e do gênero, não reprodução documentada do
  jogo da Compac.
- Uma cápsula por vez na tela; pegar outra do mesmo tipo só
  renova o tempo. Na multibola, a cola só gruda a bola
  principal e o laser atira da raquete mesmo com 3 bolas.
- O aço não quebra nem com laser nem com explosão; fase com
  aço só termina limpando os destrutíveis.
- Sem bônus de tempo; o placar é blocos + combo + cápsulas +
  bônus de fase.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade e da
  frequência das cápsulas depois do primeiro teste real, e
  ajustar as regras se aparecer descrição do original.
