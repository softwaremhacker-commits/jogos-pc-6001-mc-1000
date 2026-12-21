# BOXING MC-1000

> **EXIGE ROM B + expansão PL48 (48 KB).** Conjunto
> **“PC 6001 - PL48 + MC 1000”** de Marcelo Coelho Silva. Não é
> versão para a máquina base de 16 KB nem para a ROM A sozinha:
> usar com a PL48 conectada e a ROM B.

Conversão homebrew de **Boxing** (System Soft, Model G 60-9;
NEC PC-6001, 32 KB), recriada do zero em C para o **CCE
MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** a partir da descrição pública escassa do jogo —
um jogo de boxe. Nenhuma ROM foi baixada e nenhum código,
desenho ou som do original foi copiado: ringue, lutadores e
sons são originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

A mecânica concreta é interpretação nossa dessa descrição,
declarada aqui: ringue lateral com torcida, escada de **5
adversários** (Zé Luva, Trovão, Muralha, Falcão e o Campeão,
cada um com mais vida, dano, agressividade, velocidade e
defesa), lutas de **3 rounds de 60 segundos**, jab, gancho e
bloqueio, barras de energia e fôlego, knockdown com contagem
até 10, TKO com 3 knockdowns no mesmo round, KO e decisão
dos juízes por pontos da luta. Vencer o Campeão recomeça a
escada; perder ou empatar encerra a campanha.

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção
a cada varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo
de jogo reinicializada com placar espelhado e serviços de IRQ
da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui, sem dúvida real contra o RG6**
  (256×192 em 2 cores): a cena pede cor para separar de
  relance os dois lutadores, as luvas e o ringue, e 2 cores
  não acrescentariam leitura a uma cena lateral de dois
  lutadores grandes. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: azul é a arena,
  verde é o tablado e o adversário (calção, luvas e cabelo),
  amarelo é a pele, as cordas e o texto, vermelho são as
  luvas e o calção do jogador e o perigo. O CSS=1 (buff,
  ciano, magenta, laranja) foi descartado: a arena ficaria
  magenta e não haveria o verde do tablado nem o vermelho
  das luvas do jogador.
- O ringue é desenhado uma vez por round, na transição.
  Dentro do round, só os dois lutadores são apagados e
  redesenhados, com **save-under** (os bytes da VRAM sob cada
  lutador são guardados sobre o fundo limpo antes de desenhar
  e restaurados ao apagar), e o HUD (barras, relógio, pontos)
  só redesenha o que mudou — nada de apagar a tela toda a
  cada quadro.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000
  -subtype=gaming` (startup=2): carregamento por **TLOAD**,
  origem `0x0100`, entrada em `0x0200`, página de variáveis
  de sistema do modo de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0`
  sem tecla pendente, placares zerados — e **espelha o
  placar** em `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado)
  **não são encadeados**: eles mexem no AY-3-8910 e na tela
  no meio do quadro. A IRQ de 368 Hz é própria (só conta
  ticks) e entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização. As duas exigem ROM B +
  PL48 (48 KB), como todo o conjunto.

## O jogo

- **Escada de 5 adversários** em sequência; cada vitória
  chama o próximo, mais forte. Vencer o Campeão mostra
  “NOVO CAMPEAO!” e recomeça a escada com o placar correndo.
  Derrota ou empate encerra a campanha (tela de fim com
  vitórias, pontos e recorde enquanto o programa estiver
  ligado).
- **Luta de 3 rounds de 60 s**, com sino, faixa “ROUND n” /
  “LUTEM!”, descanso entre rounds (fôlego cheio e um pouco
  de energia de volta) e relógio no HUD.
- **Jab** rápido e de alcance maior (4 de dano, 10 pontos),
  **gancho** mais lento, de perto e forte (9 de dano, 25
  pontos, atordoa o adversário), **bloqueio** segurando
  baixo (o golpe vira 1 de dano e consome fôlego). Socar
  consome **fôlego**, que volta com o tempo; sem fôlego não
  sai golpe, e com fôlego baixo o dano cai pela metade.
- **Knockdown:** energia zerada derruba; o juiz conta até
  10 (1 número por segundo, com bipe). Caído, o jogador
  aperta o **fogo repetidamente** para levantar a partir do
  3, voltando com energia parcial (menos a cada queda). O
  adversário levanta num número sorteado conforme a força e
  as quedas já sofridas — ou não levanta: **KO**. **3
  knockdowns no mesmo round = TKO** imediato, para qualquer
  lado. Knockdown vale 200 pontos; vencer a luta, 1.000.
- **Decisão:** se os 3 rounds acabarem sem KO/TKO, os juízes
  decidem pelos pontos da luta (golpes e knockdowns, com
  bônus por terminar com mais energia que o adversário):
  vitória, derrota ou empate.
- O adversário avança, recua, bloqueia (inclusive reagindo
  ao seu golpe), soca jab e gancho e fica atordoado ao tomar
  gancho; os parâmetros sobem a cada degrau da escada.
- Som AY original: soco no ar, impacto, sino, bipe da
  contagem, fanfarra da vitória, dor e bloqueio.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do “baixo” do joystick 1** (linha
Y1 da matriz: cima=I, baixo=Q, esquerda=Y, direita=1,
fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Avançar/recuar | `P` / `O` (ou `1`/`Y`) | direita/esquerda (ou `1`/`Y`) |
| Jab | `M` ou espaço | botão de fogo |
| Gancho | `Q` (ou `I`) + `M`/espaço | cima + botão de fogo |
| Bloqueio | `A` segurado | baixo segurado |
| Levantar da contagem | apertar `M`/espaço repetido | apertar o fogo repetido |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado,
`Q` é cima (gancho); no modo joystick, o mesmo ponto
elétrico é o “baixo” (bloqueio).

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **“JOYSTICK A (P1)
keyboard mapping” = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro. O
teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Pré-requisito do conjunto: **ROM B + expansão PL48 (48 KB)**
configuradas no emulador. Arquivo principal: **`boxing.wav`**
(fita em áudio; o jogo tem cerca de 15 KB, então o
carregamento leva alguns minutos).

1. Copie `boxing.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `boxing.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é
   esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `boxing-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos e tamanhos

- `src/boxing.c` — código-fonte completo e original (1.622
  linhas, com o motor reaproveitado dos portes anteriores).
- `boxing.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`): binário de **15.332 bytes**,
  BSS termina em `0x3CE4` — bem dentro dos 48 KB da PL48
  (exigida pelo conjunto, embora esta conversão não precise
  de toda a memória).
- `boxing-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (15.085 bytes, BSS até `0x3EC2`).
- `boxing-v1.zip` — pacote v1 completo (fontes, teste,
  previews, binários, fitas e mapas).
- `boxing.map` / `boxing-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local
  do projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas da luta e do
  título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o boxing src/boxing.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o boxing-basic src/boxing.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho da principal
  conferido contra os 48 KB da PL48.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito): **26/26 verificações** —
  vídeo CG6, reg7 no título e reescrito nas varreduras,
  linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor
  IM1 próprio, título, `M` começando no modo teclado
  (adversário 1, round 1, lutando), `P` avançando, jab
  acertando e pontuando, `Q`+fogo como gancho mais forte,
  bloqueio reduzindo o dano a 1, knockdown do adversário com
  contagem, TKO no 3º knockdown chamando o próximo
  adversário, jogador caindo e levantando apertando o fogo,
  decisão dos juízes avançando na escada, descanso e round
  2, TKO sofrido encerrando e recomeço, fogo começando no
  modo joystick com direita e jab funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia
  da luta guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade, equilíbrio da IA e leitura
  de teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da
  tela ajuda a diagnosticar.

## Limitações declaradas

- A descrição pública do Boxing do PC-6001 é escassa; a
  mecânica (escada de 5, 3 rounds, jab/gancho/bloqueio,
  contagem, TKO, decisão) é **interpretação nossa**,
  declarada acima, não cópia de regras internas do original.
- Um jogador só, contra o computador; sem modo de dois
  jogadores, sem clinch, sem esquiva lateral e sem golpes
  no corpo — a luta é no eixo lateral do ringue.
- A decisão dos juízes usa os pontos da luta com limiares
  fixos por adversário, não cartões round a round.
- O adversário que levanta volta sempre com energia parcial
  fixa por queda; não há contagem obrigatória de 8 nem
  médico/toalha.
- Empate encerra a campanha como derrota (sem revanche
  automática).
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de dano, fôlego e
  agressividade depois do primeiro teste real, e revanche
  no empate se o Marcelo quiser.
