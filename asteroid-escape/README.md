# ASTEROID ESCAPE MC-1000

Conversão homebrew inspirada no jogo de fuga de asteroides
Asteroid Escape (Mycom BASIC, 1987, NEC PC-6001 Mode 1 Page 1),
recriada do zero em C para o **CCE MC-1000** (z88dk, alvo
`+mc1000`), a partir apenas da descrição pública do jogo.
Nenhuma ROM, código, arte ou som do original foi copiado —
desenhos, regras, sons e textos são originais. Sequência 12 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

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

## Diferente do Asteroid Express

O Asteroid Express (sequência 04) é travessia com rolagem:
combustível, estação de acoplamento, cápsulas e setores. O
Asteroid Escape é outra coisa: uma **arena fechada com
inércia**, no espírito de Asteroids — a nave gira, o propulsor
acelera e ela **deriva** até frear; tudo que sai por uma borda
reaparece na oposta; e cada asteroide atingido **se parte em
dois menores** (grande → médio → pequeno) até sumir. Limpar a
arena sobe a onda, com mais rochas. Não há combustível nem
estação: é sobreviver e quebrar tudo.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui, sem dúvida real** (por isso não há
  segunda imagem em RG6): o jogo se lê por cor — nave, rocha e
  disco precisam se distinguir de relance, e o RG6/HGR
  (256×192, 2 cores) tiraria exatamente isso. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul
  é o espaço (fundo da arena, com estrelas fixas), amarelo é a
  nave vetorial, os tiros e as crateras, verde são os
  asteroides e o HUD, vermelho é o perigo (chama do propulsor,
  disco voador, vidas e alertas). O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: o fundo ficaria magenta ou
  buff e não haveria azul para o espaço.
- O fundo (espaço + estrelas) é desenhado uma vez; a cada
  quadro só as entidades são apagadas e redesenhadas, com
  **save-under** (os bytes da VRAM sob cada sprite são
  guardados — todos antes de desenhar qualquer um — e
  restaurados ao apagar, na ordem inversa) — nada de apagar a
  tela toda a cada quadro. A nave é um triângulo vetorial
  desenhado por linhas nas 16 direções do bico.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000
  -subtype=gaming` (startup=2): carregamento por **TLOAD**,
  origem `0x0100`, entrada em `0x0200`, página de variáveis de
  sistema do modo de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Arena com inércia**: a nave gira em **16 direções**;
  esquerda/direita giram, cima é o **propulsor** (acelera na
  direção do bico, com chama e ruído do motor) e, ao soltar,
  ela **continua derivando** — baixo é o **freio**, que
  amortece a deriva. Nave, tiros e asteroides **atravessam as
  bordas** e reaparecem do outro lado.
- **Asteroides que se partem**: grande (12×12, **20 pontos**)
  vira dois médios (8×8, **50 pontos**), cada médio vira dois
  pequenos (6×6, **100 pontos**) e o pequeno some. Os filhos
  nascem mais rápidos que o pai. Dois quadros de crateras
  alternam. Tiros (até 6 ao mesmo tempo) saem na direção do
  bico somando metade da deriva da nave e têm vida curta.
- **Ondas**: a onda 1 tem 3 rochas grandes; cada onda seguinte
  tem uma a mais (até 6), nascidas perto das bordas, longe do
  centro, e um pouco mais rápidas. Limpar a arena vale **250
  pontos** de bônus e mostra o aviso da próxima onda.
- **Disco voador de bônus**: de tempos em tempos atravessa a
  arena ondulando; acertar vale **300 pontos**, encostar
  perde uma vida. Ele não atira.
- **3 vidas**, vida extra a cada **10.000 pontos**. Colidir
  com rocha ou disco perde uma vida (a rocha também se parte);
  o renascimento é no centro, parado, com invulnerabilidade
  piscando — e espera o centro limpar se houver rocha por
  perto. Recorde guardado enquanto o programa estiver ligado;
  telas de título, fim de jogo e aviso de onda. O HUD mostra
  pontos, onda, vidas e quantas rochas restam.
- Som AY original: tiro, quebra da rocha, destruição, disco,
  morte, onda nova/vida extra e o ruído do propulsor.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Girar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Propulsor | `Q` (ou `I`) | cima (ou `I`) |
| Freio | `A` | baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
é o propulsor; no modo joystick, o mesmo ponto elétrico é o
"baixo" (freio).

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`asteroid-escape.wav`** (fita em áudio; o
jogo tem cerca de 15,5 KB, então o carregamento leva alguns
minutos).

1. Copie `asteroid-escape.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `asteroid-escape.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `asteroid-escape-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/asteroid-escape.c` — código-fonte completo e original
  (~1650 linhas, com o motor reaproveitado dos portes
  anteriores).
- `asteroid-escape.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 15.522 bytes; BSS termina em
  `0x3DA2`, folga de 606 bytes até `0x4000` nos 16 KB da
  máquina base).
- `asteroid-escape-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.275 bytes).
- `asteroid-escape.map` / `asteroid-escape-basic.map` —
  símbolos do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `asteroid-escape-v1.zip` — pacote com todos os arquivos
  acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o asteroid-escape src/asteroid-escape.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o asteroid-escape-basic src/asteroid-escape.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **31/31 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título, `M` começando no modo teclado com 3
  vidas/onda 1/3 rochas grandes, nave no centro parada, `Q`
  propulsor acelerando, **inércia** (continua subindo ao
  soltar), `A` freando, `P`/`O` girando, `M` atirando,
  atravessar a borda e reaparecer, tiro **partindo** o
  asteroide grande em médios e pontuando, destruir o último
  pequeno subindo a onda (4 rochas), disco voador valendo
  300, colisão perdendo vida e renascendo no centro parado, e
  fogo começando no modo joystick com girar/propulsor/freio/
  tiro pelo joystick. `preview.png` e `preview-title.png`
  saíram daí (a prévia do jogo guarda o melhor quadro com o
  propulsor ligado).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade — é o teste do Marcelo. Se
  algo parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **No máximo 12 rochas ao mesmo tempo** (limite de memória
  dos 16 KB): se a arena já estiver cheia de fragmentos, um
  filho da partição pode não nascer. Na prática, com até 6
  grandes por onda, isso só aparece partindo tudo sem
  destruir os pequenos.
- O disco voador **não atira** e cruza em linha ondulante
  simples; não há hiperespaço/teletransporte.
- A nave gira em passos de 22,5° (16 direções) e a chama do
  propulsor é curta; os asteroides trocam de quadro de
  crateras em vez de girar de verdade.
- Sem música de abertura; os efeitos são originais e simples,
  e o ruído do propulsor cala quando outro efeito toca.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: disco atirando nas ondas altas,
  hiperespaço e ajuste fino de propulsor/freio depois do
  primeiro teste real.
