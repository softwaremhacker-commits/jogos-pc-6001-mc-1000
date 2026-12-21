# PYRAMID MC-1000

Conversão homebrew do **Pyramid** do NEC PC-6001, recriada do
zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`), para o
conjunto **PC 6001 - PL48 + MC 1000** de Marcelo Coelho Silva.

> **EXIGE ROM B + expansão PL48 (48 KB).** O binário principal
> tem 22.999 bytes e o BSS termina em `0x5AD7`, acima dos 16 KB
> da máquina base: sem a PL48 não carrega. A variante BASIC
> (22.752 bytes, BSS até `0x5CB5`) também exige a PL48.

**Crédito: Preparado por Marcelo Coelho Silva.**

É uma implementação **original**: nenhuma ROM foi baixada e
nenhum código, desenho ou som do original foi copiado. Câmaras,
sprites, sons e música são originais, feitos para o hardware do
MC-1000.

## Qual Pyramid é este (registro da conferência)

As descrições públicas são escassas e divergem em detalhes:

- O catálogo local do PC-6001 (a partir da lista de cassetes do
  MAME) registra **Pyramid em Mode 2, Page 1 = 32 KB**
  (atribuído à Magic Soft) e **Pyramid II em Mode 4, Page 3 =
  32 KB + Extended BASIC** (T&E).
- Fontes japonesas (lista de obras da T&E SOFT, D4 Enterprise,
  Suruga-ya) registram **ピラミッド (Pyramid)** da T&E SOFT em
  outubro de 1982 e **ピラミッドII (Pyramid II)** em outubro de
  1983, ambos vendidos como "aventura em tempo real"
  (リアルタイムアドベンチャー) para PC-6001 em cassete.
- Nenhuma descrição pública detalhada das regras foi localizada
  nessas fontes (só título, editora, data e o gênero "aventura
  em tempo real").

Decisão registrada: converter o **Pyramid** (o de Mode 2/32 KB
do pedido), não o Pyramid II — o II é a sequência posterior, em
Mode 4 com Extended BASIC, fora do critério Mode 2. Como as
regras finas do original não estão descritas publicamente, a
recriação segue a premissa de aventura em tempo real de
escavação/escalada dentro da pirâmide: câmaras com plataformas
e escadas, areia escavável, tesouros, chave, porta de saída,
múmias e escorpiões. As 12 câmaras são originais.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM em `0x8000`.
  Porta `0x80 = 0x98`, **CSS=0** (verde, amarelo, azul,
  vermelho): azul é a sombra do interior, vermelho a pedra,
  amarelo a areia e o tesouro, verde as escadas, a porta e os
  espinhos. O CSS=1 (buff, ciano, magenta, laranja) tiraria o
  azul e o verde que separam sombra, escada e perigo. Sem
  dúvida CG6×RG6 aqui: a cena pede cor, não resolução.
- Desenho incremental: a câmara é desenhada uma vez na troca
  (tiles escritos direto na VRAM); dentro dela só entidades
  (herói, múmias, escorpião, pedra) são apagadas com save-under
  e redesenhadas, e tiles mudados (buraco, tesouro, chave,
  porta) são redesenhados um a um.

## Regra do projeto: modo de jogo do MC-1000

- Fita principal com `zcc +mc1000 -subtype=gaming`
  (carregamento por **TLOAD**, origem `0x0100`, entrada
  `0x0200`), página de variáveis do modo de jogo
  (`0x0100`–`0x01FF`) reinicializada na partida e placar
  espelhado em `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Serviços da IRQ da ROM **não** encadeados; IRQ própria de
  368 Hz só contando ticks, movimento compensado por dt.
- Leitura direta da matriz pelo AY-3-8910, reescrevendo o
  registrador de direção (reg7) a cada varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva e roda o mesmo
  código — mas também exige PL48 + ROM B pelo tamanho.

## O jogo

- **12 câmaras** originais (Entrada, Galeria, Tumba, Oferendas,
  Escorpiões, Múmias, Areia Movediça, Câmara do Sol, Rio
  Subterrâneo, Guardiões, Tesouro, Faraó), cada uma com nome e
  dica na entrada. Vencidas as 12, volta à primeira um nível
  mais rápido, com vida extra (máx. 5).
- Em cada câmara: pegue os **3 tesouros** (250 pts) e a
  **chave** (100 pts), suba as escadas e saia pela **porta**
  no topo (500 pts + 10 por unidade de ar restante).
- **Cavar:** o fogo escava a areia à frente e abaixo (ou a
  parede de areia à frente), abrindo buraco por alguns segundos
  (+10 pts). O buraco avisa piscando e **fecha**: quem estiver
  dentro fica enterrado — múmia enterrada vale 200 pts; o herói
  enterrado perde vida.
- **Múmias** perseguem o herói e sobem/descem escadas atrás
  dele; **escorpiões** patrulham a plataforma; **espinhos**
  matam; uma **pedra rolante** cai da calha do topo de tempos
  em tempos e rola pelas plataformas. O **ar** da câmara acaba
  (HUD "AR"): zerou, perde vida.
- **3 vidas.** Ao morrer, renasce na entrada da mesma câmara
  com invulnerabilidade breve; tesouros e chave já pegos ficam.
  Recorde guardado enquanto o programa estiver ligado.
- Som AY original: pulo, cavar, tesouro, chave, múmia
  enterrada, pedra, morte, câmara vencida e uma melodia curta
  em loop quando não há efeito.

## Controles

Quem começa escolhe o modo, porque a tecla **Q é eletricamente
o mesmo ponto do "baixo" do joystick 1** (linha Y1 da matriz:
sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9). Não misture
os modos no meio da partida.

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Correr | `O` / `P` (ou `Y`/`1`) | esquerda/direita |
| Subir escada / pular | `Q` (ou `I`) | cima |
| Descer escada | `A` sobre a escada | baixo sobre a escada |
| **Cavar a areia** | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Se o joystick de tela do MAME4droid não responder, confira nas
configurações da máquina a opção **"JOYSTICK A (P1) keyboard
mapping" = On**.

## Como carregar

Pré-requisito: **MC-1000 com ROM B + PL48 conectada (48 KB)**,
no emulador ou no hardware.

1. Copie `pyramid.wav` para a pasta das fitas (no MAME4droid,
   `MAME4droid/roms`, nome exato sem sufixo `(1)`).
2. Inicie a máquina até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN**) → **File Manager → Cassette**
   → selecione `pyramid.wav`; **Tape Control → Rewind**.
4. Digite **`TLOAD`** e Enter (a tela fica parada escutando —
   é esperado), depois **Tape Control → Play** e aguarde.
5. No título, comece com **`M`** (teclado) ou **fogo**
   (joystick).

Reserva BASIC: `pyramid-basic.wav`, monte e rebobine do mesmo
jeito, digite **`LOAD`**, Play, e no prompt `OK` digite
**`RUN`**. O `.cas` é o mesmo programa para outros emuladores.

## Arquivos

- `src/pyramid.c` — código-fonte completo e original
  (1.969 linhas, com o motor reaproveitado dos portes
  anteriores).
- `pyramid.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, 22.999 bytes; BSS até `0x5AD7`).
- `pyramid-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (22.752 bytes; BSS até `0x5CB5`).
- `pyramid-v1.zip` — pacote v1 (WAV principal, este README e
  as prévias).
- `pyramid.map` / `pyramid-basic.map` — símbolos do build.
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway, se existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — câmara 3 e título
  capturados nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente (o `--fast` é para emulador; para hardware real,
gerar sem `--fast`):

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o pyramid src/pyramid.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o pyramid-basic src/pyramid.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 (e acima dos 16 KB da base, como
  declarado).
- Smoke test em emulador Z80 genérico (sem BIOS, pilha em
  `0x7F00` simulando a PL48, matriz do AY simulada impondo a
  direção do reg7): **28/28 verificações** — vídeo CG6, reg7 no
  título e reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7,
  variáveis do modo de jogo, vetor IM1 próprio, binário acima
  de 16 KB, título, `M` começando no modo teclado, `P`
  correndo, `Q` pulando, escada subindo à plataforma, fogo
  cavando a areia, tesouro pontuando, chave+tesouros abrindo a
  porta e avançando a câmara, múmia matando, espinhos matando,
  ar zerado matando, game over e recomeço, fogo começando no
  modo joystick com direita/cima/baixo funcionando.
- **Não provado pelo smoke test:** carregamento da fita na
  ROM B/PL48, cores exatas, ritmo e leitura de
  teclado/joystick no aparelho/emulador real — é o teste do
  Marcelo. Se algo parecer errado, uma foto da tela ajuda.

## Limitações declaradas

- As regras finas do Pyramid original não estão descritas
  publicamente nas fontes localizadas; as 12 câmaras e os
  valores de pontos são originais, não cópia dos desenhos do
  PC-6001 (ver registro acima).
- O pulo é curto e os tetos das plataformas o cortam: a subida
  é pelas escadas e pela escavação, como pede o tema.
- Múmias sobem escadas só quando alinhadas e com pausa entre
  tentativas; escorpiões podem cair pela abertura da escada
  para a plataforma de baixo e patrulhar lá.
- A pedra rolante cai sempre da mesma calha da câmara e rola
  em linha reta, rebatendo nas paredes.
- Sem bônus de tempo além do ar restante na porta e sem vida
  extra por pontos (só ao fechar as 12 câmaras).
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Ritmo de quadros modesto no emulador genérico (desenho
  incremental com save-under e compensação por dt); ajuste
  fino de velocidade depois do primeiro teste real.
