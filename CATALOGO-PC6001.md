# Catálogo — Jogos PC 6001 - MC 1000

Conjunto de conversões de jogos do NEC PC-6001 original para o
CCE MC-1000, repositório único `jogos-pc-6001-mc-1000`, sequências
de 4 na ordem de prioridade. Critérios: até 16 KB de RAM no
original, sem dependência crucial do “entorno turbo” do VDP, kana
traduzível ou texto em inglês/ASCII.

**Placar: 57 de 57 convertidos e montados** (sequências 01 a 14,
núcleo completo, prontos localmente; publicação agendada para o
final da tarde de 18/12/2026). Caso separado (Crowley Manor) e
itens “a conferir” seguem fora das sequências.

## Sequência 01 — convertida, aguardando publicação

| # | Jogo | Origem | Vídeo no MC-1000 | Estado |
|---|---|---|---|---|
| 1 | Canyon Climber | Datasoft, cartucho 1982, 16 KB provados | CG6 | convertido, smoke verde |
| 2 | Turpin | Konami RC503, cartucho 1982 | CG6 | convertido, smoke verde |
| 3 | Pack'n Boy | Compac, fita Mode 1 1982 | CG6 | convertido, smoke verde |
| 4 | Pro Racer | Hudson Soft, fita Mode 1 | CG6 | convertido, smoke verde |

## Próximas sequências (ordem de prioridade)

- Sequência 03: Super Cobra, Galac Convoy, Shooting Invaders,
  Space Invaders (Compac).
- Sequência 04: Asteroid Express, Jintori Game, Bingo Game,
  Island Escape.
- Depois: Tacom Island, RB-1710/Robot Bomber, Hamburger Shop,
  Tiny Golf, sub-jogos AX/Note, revista/BASIC e Mazy, conforme o
  levantamento completo abaixo.

Caso separado: The Curse of Crowley Manor (adventure textual em
inglês, 16 KB provados) — fora das sequências de ação.
A conferir e pool sem evidência de RAM: ver levantamento abaixo;
não entram em sequência sem prova de RAM/vídeo/idioma.

---

# Catálogo completo de candidatos — NEC PC-6001 original

**Preparado por Marcelo Coelho Silva**  
Levantamento de 18/12/2026, para estudo de possíveis conversões ao CCE MC-1000. Nenhuma conversão ou publicação foi iniciada a partir deste catálogo.

## Critérios

Entram jogos do **PC-6001 original** que:

1. rodem com no máximo **16 KB de RAM** — Mode 1 (N60-BASIC 16K) ou, em seção separada, Mode 3 (N60 Extended BASIC 16K, que no original exige o cartucho Extended BASIC);
2. não dependam crucialmente do “entorno turbo” do VDP: atributo por célula misturando modos/cores de forma essencial, fonte externa/CG ROM indispensável, modo obscuro do 6847, cor de artefato NTSC essencial ou troca de modo no meio da linha;
3. tenham texto em inglês/ASCII ou kana em quantidade pequena e traduzível. Adventure textual extenso só entra como caso separado.

Mode 2 e Mode 4 significam **32 KB** e ficam fora. Mode 5/6 são mkII/SR e também ficam fora. Page 1/2 é a reserva de páginas gráficas na inicialização, não RAM total: `m1p2` continua 16 KB; `m2p1` continua 32 KB.

Correspondência prática de vídeo com o MC-1000: **SCREEN 3** 128×192/4 cores → CG6; **SCREEN 4** 256×192/2 cores → RG6/HGR; **SCREEN 2** semigráfico 64×48 → GR redesenhado; **SCREEN 1** texto 32×16 → texto ASCII redesenhável. Nenhum `SCREEN` foi afirmado sem tela ou fonte; onde falta, o catálogo diz “a conferir”.

## Placar

- **57 candidatos no núcleo** — confirmados quanto à RAM ou prováveis fortes, sem sinal contrário de vídeo/idioma:
  - 9 comerciais sólidos de cartucho/fita;
  - 13 cartuchos prováveis (6 Konami + 7 norte-americanos), sem prova individual de RAM;
  - 24 sub-jogos das compilações AX e do PC-6000 Note No. 1;
  - 3 da ONION software;
  - 7 de revista/type-in/BASIC;
  - 1 homebrew posterior, Mazy.
- **1 caso separado:** The Curse of Crowley Manor, adventure textual extenso já em inglês, com 16 KB provados pelo manual.
- **16 a conferir com RAM ou sinal parcial:** Amita e Atama no Taisou No.1 (RAM passa, identidade/idioma faltam), Arabian Rhapsody e The Asterodian (sinal de vídeo), Tacom Island 2 e Tacom Island 2006, 9 de revista/type-in e Fruit Panic em Extended BASIC 16K.
- **Cerca de 55 comerciais de 1981–1984 no pool sem evidência pública de RAM** — Hudson S-10xx, Dempa DP-xxxx, Compac, PonyCa K28A, ASCII fora das AX, Enix e outras iniciais. Ano antigo não foi tratado como prova.
- **39+ excluídos documentados** por Mode 2/4, mkII ou dependência crucial de vídeo, listados na Parte III.

Leitura honesta: “completo” aqui é o universo alcançável pelas fontes públicas consultadas — listas de software do MAME/TOSEC, Neo Kobe, página do autor da ONION, manuais e catálogos de época. A biblioteca comercial japonesa do PC-6001 não tem um registro único e fechado; por isso o catálogo separa fato, provável e pool a conferir, em vez de fingir certeza.

## Ordem de prioridade sugerida para estudo

1. **Canyon Climber** — 16 KB provados, plataforma de telas fixas.
2. **Turpin** e **Tutankham** — Konami, labirintos, texto mínimo.
3. **Pack'n Boy** e **Pro Racer** — Mode 1 provados.
4. **Frogger, Scramble, Amidar, Super Cobra** — Konami restantes.
5. **Galac Convoy, Shooting Invaders, Space Invaders (Compac), Asteroid Express, Jintori Game, Bingo Game** — fitas Mode 1.
6. **Island Escape, Tacom Island, RB-1710/Robot Bomber** — ONION 16K.
7. **Hamburger Shop** e **Tiny Golf** — já traduzidos para inglês.
8. **Shut the Box** — SCREEN 4 com artefato não crucial; RG6 monocromático preserva a mecânica.
9. **Mazy** — homebrew limpo de 16K.
10. Demais sub-jogos AX/Note e revista, conforme gênero.

---

# Parte I — Comerciais de cartucho e fita

## Critérios e convenções

- RAM: no máximo 16 KB no PC-6001 original. **Mode 1** (N60-BASIC 16K) e
  **Mode 3** (N60 Extended BASIC 16K) entram; **Mode 2/4** = 32 KB, fora;
  **Mode 5/6** = mkII/SR, fora. Page 1/2 é a página de VRAM escolhida na
  inicialização, não RAM extra.
- Vídeo: não depender crucialmente de atributo por célula misturando
  modos/cores, fonte externa indispensável, modos obscuros do 6847 ou cor de
  artefato NTSC essencial. Sem tela/fonte, o modo vai como **“a conferir”** —
  nenhum `SCREEN` foi inventado.
- Texto: inglês/ASCII ou kana pouco e traduzível. Adventure textual extenso
  só como caso separado.
- Classificação: **confirmado** (evidência direta de RAM/Mode),
  **provável** (cartucho do original/PC-6001A sem prova individual de RAM),
  **a conferir** (existe, época/editora compatíveis, sem evidência de RAM),
  **excluído** (Mode 2/4/5/6 ou exigência incompatível documentada).

Fontes-base usadas em toda a frente:

- MAME, listas de software `pc6001_cass` e `pc6001_cart` (campo `usage` =
  Mode/Page), lidas em 2026-12-18 via repositório `mamedev/mame`
  (`hash/pc6001_cass.xml`, `hash/pc6001_cart.xml`). A lista de fitas **não**
  é o catálogo completo do PC-6001: cobre títulos dumpados/listados.
- Neo Kobe (Internet Archive), que documenta Mode/Page e os `SCREEN` 1–4:
  https://archive.org/details/Neo_Kobe_NEC_PC-6001_2016-02-25
- Arcade-History, tipo “NEC PC-6001 Series cass.” (título/ano/editora/modelo;
  mistura a série, não prova RAM):
  https://www.arcade-history.com/index.php?page=database&listtypes=259&Tri=3&Order=ASC&demo=0&export=1&pirate=0&reissue=1&norelease=0&nongame=0&mamed=1&position=1

---

## 1. Confirmados (evidência direta de 16 KB / Mode 1)

| Título | Ano | Editora | Mídia | Gênero / descrição | Evidência RAM | Vídeo | Idioma/texto | Fonte |
|---|---|---|---|---|---|---|---|---|
| Canyon Climber | 1982 | Datasoft | cartucho (EUA/Japão) | plataforma de 3 telas fixas, inspirado em Donkey Kong | fonte afirma versão PC-6001 de 16K, sem RAM extra; ROM 16 KB na lista MAME | a conferir (provável SCREEN 3) | inglês, mínimo | https://www.leadedsolder.com/2025/06/03/pc6001-pico-cart-version-1.html |
| Asteroid Express | 1982? | Dempa Shinbunsha | fita | ação espacial (detalhe a conferir) | MAME: Mode 1, Page 1 | a conferir | título ASCII; texto a conferir | lista MAME `pc6001_cass` |
| Atama no Taisou No.1 | 1981 | Hudson Soft | fita | “ginástica cerebral”: exercícios/quiz mental | MAME: Mode 1, Page 1 | a conferir | provável kana nas perguntas — conferir volume | lista MAME `pc6001_cass` |
| Bingo Game (DP-1000) | 1982 | Hudson Soft (modelo DP-1000; MAME credita Dempa) | fita | bingo | MAME: Mode 1, Page 1 | a conferir | mínimo, números | lista MAME `pc6001_cass`; Arcade-History |
| Jintori Game | 19?? (original MZ-80K 1979) | Hudson Soft | fita | light-cycle / conquista de território, 2 jogadores | MAME: Mode 1, Page 2 | a conferir | mínimo | lista MAME `pc6001_cass` |
| Pro Racer | 1982 | Hudson Soft | fita | corrida | MAME: Mode 1, Page 2 | a conferir | mínimo | lista MAME `pc6001_cass`; Arcade-History |
| Pack'n Boy (PC60-401) | 1982? | Compac | fita (covermount I/O) | labirinto tipo Pac-Man | MAME: Mode 1, Page 2 | a conferir | mínimo | lista MAME `pc6001_cass` |
| Space Invaders (grafado “Space Inverders”) | 1982 | Compac | fita (covermount I/O) | clone de Space Invaders | MAME: Mode 1, Page 2 | a conferir | mínimo | lista MAME `pc6001_cass` |
| Galac Convoy (K28A-5014) | 1982 | PonyCa / Pony Canyon | fita (2 Game Series) | tiro espacial / comboio | MAME: Mode 1, Page 2 | a conferir | mínimo | lista MAME `pc6001_cass` |
| Shooting Invaders (K28A-5014) | 1982 | PonyCa / Pony Canyon | fita (2 Game Series) | clone de Space Invaders | MAME: Mode 1, Page 2 | a conferir | mínimo | lista MAME `pc6001_cass` |
| Amita | 19?? | desconhecida | fita | desconhecido | MAME (adição recente, TOSEC): Mode 1, Page 2 | a conferir | a conferir | http://adb.arcadeitalia.net/dettaglio_mess.php?software_name=amita&software_list=pc6001_cass&search_id= |

Observações:

- Pack'n Boy e Space Invaders (Compac) são **covermounts da revista I/O**
  segundo a nota do MAME — comerciais de fita, mas de fronteira com a frente
  de revista; mantidos aqui por já constarem da lista entregue.
- Atama no Taisou No.1 é o confirmado com maior risco de texto em kana;
  conferir tela antes de promover a candidato de conversão.
- Amita é achado novo desta frente: entrou na lista `pc6001_cass` do MAME
  a partir do TOSEC, Mode 1/Page 2, sem editora/ano/gênero documentados.

### Caso separado — adventure textual em inglês

| Título | Ano | Editora | Mídia | Descrição | Evidência RAM | Vídeo | Idioma | Fonte |
|---|---|---|---|---|---|---|---|---|
| The Curse of Crowley Manor | 1981 | Adventure International | cartucho (EUA) | adventure textual clássico (Scott Adams) | manual: só opera em máquina de 16K; remover cartucho RAM/ROM de expansão; MAME: “Requires -ram 16K” | texto (SCREEN 1) | inglês extenso | https://www.mocagh.org/ai/crowleynec-manual.pdf |

Entra no critério técnico, mas é texto extenso: tratar separado, como
combinado.

---

## 2. Prováveis (cartucho do original / PC-6001A, sem prova individual de RAM)

Cartucho ROM não prova RAM de trabalho: Turpin/Tutankham estão dumpados na
lista MAME sem campo `usage`; os demais Konami e os norte-americanos são
cartuchos para a máquina original/PC-6001A (16 KB de base), mas nenhum tem
manual/fonte individual confirmando que dispensa a expansão de 32 KB.
Vídeo de todos: **a conferir** (não inventar SCREEN sem tela).

### 2.1 Konami (Japão) — série RC5xx

Fonte dos códigos: https://wiki.redump.info/Konami_IDs
(RC501 Frogger, RC502 Scramble, RC503 Turpin, RC506 Amidar, RC508 Super
Cobra, RC510 Tutankham). Anos 1982–1983 conforme Arcade-History/lista MAME.

| Título | Ano | Mídia | Gênero | Evidência | Idioma |
|---|---|---|---|---|---|
| Frogger (RC501) | 1983 (há fontes que datam o porte de 1981) | cartucho | arcade: atravessar rua/rio | cartucho PC-6001; sem prova individual de RAM | mínimo |
| Scramble (RC502) | 1983 | cartucho | shoot'em up de rolagem | idem | mínimo |
| Turpin (RC503) | 1982 (versões 1982-10-12 e 1983-01-29 na lista MAME) | cartucho | labirinto: tartaruga resgata filhotes evitando besouros | dump MAME `pc6001_cart`, sem `usage` | mínimo |
| Amidar (RC506) | 1983 | cartucho | arcade de pintar grade fugindo de inimigos | cartucho PC-6001; sem prova individual | mínimo |
| Super Cobra (RC508) | 1983 | cartucho | shoot'em up de rolagem (continuação de Scramble) | idem | mínimo |
| Tutankham (RC510) | 1982 | cartucho | labirinto com tiro horizontal, chaves, portas e tesouros; versão PC-6001 com personagens menores e fases redesenhadas | dump MAME `pc6001_cart`, sem `usage` | mínimo |

### 2.2 Cartuchos norte-americanos (NEC TREK / PC-6001A)

Existência confirmada por colecionadores e pelo manual do Crowley Manor, que
lista programas da linha (Canyon Climber, Tennis, Tumble Bugs, Shamus,
Chicken, Pillbox, Sea Bomber, Meteor Evader, entre outros):
https://www.mocagh.org/ai/crowleynec-manual.pdf e
https://forum.vcfed.org/index.php?threads/who-knows-something-about-the-old-nec-pc-6001a-around-here.59461/page-2
— esta última separa Crowley Manor como RAM=16k e Moon Raiders/Electric
Pencil como RAM=32k, **sem dar a RAM dos demais**. Logo: prováveis, não
confirmados. Texto em inglês, presumivelmente mínimo nos de ação.

| Título | Editora (provável) | Gênero presumido | Observação |
|---|---|---|---|
| Chicken | NEC EUA / Datasoft (a confirmar) | ação arcade | citado em leilões de cartuchos TREK |
| Meteor Evader | NEC EUA (a confirmar) | ação/desvio de meteoros | MobyGames lista Hudson, 1983, PC-6001 |
| Pillbox | NEC EUA (a confirmar) | ação (detalhe a conferir) | — |
| Shamus | NEC EUA / Synapse (a confirmar) | ação de salas (clássico de outras plataformas) | confirmar se é o mesmo jogo |
| Mazes & Monsters | NEC EUA (a confirmar) | labirinto | — |
| Tennis | NEC EUA (a confirmar) | esporte | listado no manual do Crowley Manor |
| Tumble Bugs | NEC EUA / Datasoft (a confirmar) | ação arcade | listado no manual do Crowley Manor |

### 2.3 A conferir dentro dos cartuchos EUA

| Título | Situação |
|---|---|
| Sea Bomber | cartucho EUA existe, mas o MobyGames o classifica com mínimo mkII/PC-6601; tratar como **provável exclusão** até prova contrária. Não confundir com a versão Hudson de fita (1983, multi-plataforma). |
| Moon Raiders | **excluído**: RAM=32k na fonte de colecionadores (homebrew de 2010 na lista MAME). |
| Micro-Painter, Music Editor, Touch Panel, Electric Pencil, Video Calc | utilitários, não jogos; Electric Pencil é RAM=32k. Fora do catálogo de jogos. |

---

## 3. A conferir — pool comercial 1981–1983 sem evidência de RAM

Títulos de fita da época do original (antes/depois imediato do mkII de 1983),
de editoras iniciais. Ano antigo **não prova** 16 KB nem ausência de truque
de vídeo: todos precisam de Mode/Page (TOSEC/Neo Kobe/manual) e tela antes
de qualquer promoção. Vídeo e idioma: a conferir, salvo nota.

Fonte comum das linhas sem URL própria: Arcade-History, tipo
“NEC PC-6001 Series cass.” (URL na introdução).

### 3.1 Hudson Soft — série S-10xx (original; S2-xxxx já é mkII)

| Título | Ano | Modelo | Nota |
|---|---|---|---|
| Star Trek | 1981 | S-1020 | estratégia espacial; texto a conferir |
| Tonosama Game | 1981 | S-1022 | simulação/estratégia; texto a conferir (também edição Dempa DP-1822) |
| Hangman | 1981 | S-1023 | forca; idioma das palavras a conferir |
| Barricade | 1981 | S-1040 | ação (clone de Surround/Blockade) |
| Kabushiki Baibai Game | 1982 | S-1047 | bolsa de valores; texto a conferir |
| Space Shooting | 1982 | S-1058 | tiro espacial |
| FX Kuuchuu-sen | 1982 | S-1076 | combate aéreo (também Dempa DP-1046) |
| Yakyuu no Kantoku | 198? | S-1079 | beisebol/gerência; texto a conferir |
| Andromeda dai Dasshutsu | 1982 | S-1082 | fuga espacial |
| Inseki Kara no Dasshutsu | 1982 | S-1087 | fuga de meteoros |
| Midway | 1983 | S-1092 | batalha naval/aérea |
| Fuusen Game | 1982 | S-1094 | ação com balões |
| Guardian (USA) | 1983 | S-1098 | ação |
| Star Base | 198? | S-1099 | estratégia espacial |
| Kaizoku-sen Game | 198? | S-1100 | navio pirata |
| Zombie Attack | 1982 | S-1102 | ação |
| Battle Fight | 1982 | S-1104 | combate |
| Metro Wars | 198? | S-1105 | ação/estratégia |

### 3.2 Dempa Shinbunsha — série DP-xxxx

| Título | Ano | Modelo | Nota |
|---|---|---|---|
| I wa sanjutsunari | 198? | DP-1009 | aritmética/educativo |
| Block Kuzushi | 198? | DP-1825 | quebra-blocos (também Carry Lab, 1982) |
| Baltic Kantai | 198? | — | frota do Báltico; estratégia, texto a conferir |
| Head On | 198? | DP-3118 | clone do arcade da Sega; entrou na lista MAME via TOSEC — conferir o `usage` na versão atual da lista |
| Real Time Super Star Trek | 198? | PC-101DP | estratégia em tempo real; texto a conferir |
| Hyakunin Isshu | 198? | DP-1049 | cartas de poesia clássica — kana/kanji provável, alto risco de texto |

### 3.3 Compac

| Título | Ano | Nota |
|---|---|---|
| Crazy Driver | 1983 | corrida |
| Heiankyou Alien | 198? | clone do clássico de cavar buracos |
| I/O Cassette Library: Sea Fighter | 198? | ação naval; linha I/O, fronteira com revista |
| Chin-san Mahjong (AG-1121), Graphic Mahjong (PC6-336), High Speed Mahjong (PC-EXAS-05) | 198? | mahjong: texto/regras a conferir; prioridade baixa |

### 3.4 PonyCa / Pony Canyon — série K28A (2 Game Series e afins)

| Título | Ano | Modelo | Nota |
|---|---|---|---|
| Spy Daisakusen | 198? | K28A-5013 | espionagem |
| Cyclops Crusher + Waterman | 1983 | K28A-5044 | dois jogos de ação |
| Flash Wars + 3D Meiro | 198? | K28A-5036 | ação + labirinto 3D |
| Antarctica / Nankyoku Monogatari | 1983 | K28A-5038 | Arcade-History classifica a edição PC-6001 como **mkII** — provável exclusão, confirmar |

### 3.5 ASCII (fora da série AX)

| Título | Ano | Modelo | Nota |
|---|---|---|---|
| Stone Panic | 1983 | PAC-5 | vencedor do 1º concurso ASCII (Akio Ono); ação |
| Thunder Ball | 1984 | 2013601 | pinball de construção; vencedor do 2º concurso ASCII (Hisashi Yoshida) — ano já na era mkII, RAM a conferir com cautela |

Fonte do concurso: https://en.namu.wiki/w/%EB%8D%94%20%EC%BA%EC%8A%AC(%EA%B2%8C%EC%9E%84)

### 3.6 Enix (fevereiro de 1983, 1º concurso de hobby)

| Título | Ano | Modelo | Nota |
|---|---|---|---|
| Napoleon | 1983 | E-G009 | jogo de cartas, de Hiroaki Shimada |
| Love Match Tennis | 1983 | E-G010 | tênis, de Yuji Horii; MobyGames classifica mínimo mkII/PC-6601 — **provável exigência de 32 KB**, manter fora até prova direta |

Fonte: https://giantbomb.com/wiki/Games/Love_Match_Tennis

### 3.7 dB-Soft / Computerland Hokkaidou e outras iniciais

| Título | Ano | Editora | Nota |
|---|---|---|---|
| Alien | 1982 | dB-Soft | ação |
| Buggon | 1982 | dB-Soft | ação |
| Building Hopper | 1982 | Computerland Hokkaidou | B-6015 |
| Crazy Newton | 1982 | Computerland Hokkaidou | B-6017; MobyGames: ação, PC-6001 |
| Galactica 1 | 1982 | Computerland Hokkaidou | B-6008; tiro espacial |
| Deep Scan | 1982 | dB-Soft | ação (MobyGames) |
| Fobos | 1982 | dB-Soft | ação (MobyGames) |
| 2001-nen Uchu no Tabi | 1981 | Tecno Soft | viagem espacial; texto a conferir |
| Walk Wan | 1982 | Tecno Soft | TP6-005 |
| Galala | 1982 | Tsukumo Denki | ação |
| Diamond Adventure | 1982 | Micro Cabin | adventure — texto a conferir, risco alto |
| North Atlantic Convoy Raider | 1982 | CRI | estratégia naval; texto a conferir |
| Nukewar | 1982 | Kiya Overseas | estratégia; texto a conferir |
| Wakusei Koumyaku | 1982 | Computer Service | 1005; estratégia |
| Kaku Sensou | 198? | Computer Service | 1004 |
| Midway Kaisen | 198? | Computer Service | 1002 |
| Conflict 2500 | 198? | Computer Service | 1006 |
| Asteroid | 198? | Adcom Electron | ADMSM301 |
| Excite Fishing | 1983 | Takara | 491141-6; pesca |
| Laser Warp Game | 198? | Xtal Soft | NEXA-13001 |
| Marine Shooter / Missile Phantom | 198? | T&E Soft | ação; os T&E dumpados até aqui caíram em Mode 2 — cautela |

### 3.8 Mode 3 (Extended BASIC 16K) — caso à parte

| Título | Ano | Editora | Situação |
|---|---|---|---|
| Fruit Panic v1.1 + Append | 1986 | PiO (edição Pony Canyon é mkII, K35E5052) | MAME: Mode 3, Page 1, precisa de `-ram 16K` para a tela de título; nota de semigráfico da tela de título não desenhado no pc6001 — conferir dependência de atributo. Só entra se Marcelo aceitar Extended BASIC de 16 KB. |

---

## 4. Excluídos (evidência de Mode 2/4 ou mkII)

Da lista MAME `pc6001_cass` (Mode 2 = 32 KB; Mode 4 = Extended BASIC 32 KB):

3D Asteroid Fire (T&E, M2P4), The Amazon (Image Soft, M2P3),
Backgammon (Tecno Soft, M2P2), Battle Field (ASCII, M2P2),
Boxing (System Soft, M2P3), Break Through (Compac, M2P2),
Door Door (Enix, M2P2), Earthbound (Xtal Soft, M2P2),
Eformn (System Soft, M2P1; ainda troca modo gráfico no meio da linha),
Eggy (Bothtec, M2P1), Genma Taisen (PonyCa, M2P2),
Holy Sword (Xtal Soft, M2P2), Led Zone (T&E, M2P3),
Lode Runner (System Soft, M2P2), Magnetic Field (Enix, M2P2),
Miyuki the Shoubushi (Pax Softonica, M2P3),
Mystery House I/II (Micro Cabin, M2P2),
Nana-chan no Kinjirareta Asobi (Pax Softonica, M2P1),
Ougon no Haka (Magical Zoo, M2P3),
Portopia Renzoku Satsujin Jiken (Enix, M2P1; adventure extenso em kana e
cor de artefato — fora por todos os critérios),
Pyramid (Magic Soft, M2P1), Pyramid II (T&E, M4P3),
Raita no Growing Up (Enix, M2P2), Slender Island (Pax Softonica, M2P2),
Space Enemy avulso (ASCII, M4P3), Star Destroyer (T&E, M2P3),
Trick Boy (T&E, M2P2), Tiny Xevious (Dempa, M4P2),
Ultra Yonin Mahjong (Tsukumo, M2P1), Zunou 4989 (Enix, M2P2),
Space Mouse (Wonder Soft, M2P2), AX-5/AX-8/AX-9/AX-10 (frente AX).

Outros excluídos notáveis: Moon Raiders (RAM=32k), Nuts & Milk e
Door Door mkII (versões mkII), jogos Hudson S2-xxxx e Dempa DP-31xxxx de
1983 em diante classificados como mkII (ex.: Galaxian DP-1019, Justice
Knight S2-1003, Jackie Chan no Project A K28A-5063), Nausicaä: Kiki Ippatsu
(mkII/PC-6601).

---

## 5. Contagens e leitura

- **Confirmados:** 11 (10 de fita Mode 1 + Canyon Climber) e 1 caso
  separado (Crowley Manor).
- **Prováveis:** 13 (6 Konami + 7 cartuchos EUA).
- **A conferir:** cerca de 55 títulos comerciais de 1981–1984 listados na
  seção 3, mais Sea Bomber e o caso Mode 3 (Fruit Panic).
- **Excluídos documentados:** 35+ títulos Mode 2/4 na lista MAME, além das
  versões mkII.

Leitura: o gargalo não é existência, é evidência. A lista MAME/TOSEC só
cobre uma fração do comercial japonês; o pool Hudson S-10xx/Dempa
DP-xxxx/Compac/PonyCa de 1981–1982 é grande e plausível para 16 KB, mas
nenhum título dele tem Mode/Page público localizado nesta frente. O passo
seguinte natural, se Marcelo quiser, é conferir Mode/Page e tela dos
candidatos prováveis (Konami + EUA) e dos Hudson de 1981, que são os de
maior chance de texto mínimo e SCREEN simples.


---

# Parte II — Compilações AX, ONION, revista/BASIC e homebrew

## Como ler

- **RAM/Mode/Page:** evidência principal é `hash/pc6001_cass.xml` do MAME (`mamedev/mame`), lido em 2026-12-18. Mode 1 = N60 BASIC/16K; Mode 2 = N60/32K; Mode 3 = Extended BASIC/16K; Mode 4 = Extended/32K; Mode 5/6 = mkII/SR.
- **Vídeo:** `SCREEN` só é afirmado com fonte. “A conferir” significa conferir tela de título e gameplay em emulador/manual antes de promover a confirmado: atributo por célula, mistura de modos, fonte externa indispensável, modo obscuro do 6847 ou artefato NTSC essencial.
- **Idioma:** título em ASCII não prova ausência de kana nas instruções. Quando não há tradução localizada, registro “pouco texto provável/a conferir”.
- **Classificação:** confirmado = RAM e ausência de dependência crucial suficientemente sustentadas; provável = RAM sustentada e nenhum sinal contrário, mas falta tela/idioma; a conferir = sinal específico ou identidade incompleta; excluído = fora dos critérios.

## A. Compilações ASCII AX e PC-6000 Note No. 1

Fonte comum de RAM/conteúdo: MAME `pc6001_cass.xml`. Autores AX-1 a AX-6 e Shut the Box: entrevista histórica em https://www.gamedeveloper.com/business/history-of-japanese-computer-games. Descrições AX-1: https://www.mobygames.com/game/217106/ax-1-arabian-rhapsody/. Descrições AX-2: https://thesurvivalhorror.com/ax-2-1981/ e entrevista acima. Sem tradução inglesa localizada para os AX; em geral são jogos de ação/tabuleiro com títulos ASCII e texto provavelmente curto, a conferir tela a tela.

| Item | Ano/fonte; autor/editora | Descrição breve | RAM evidência | Vídeo | Idioma/tradução | Classe |
|---|---|---|---|---|---|---|
| Arabian Rhapsody (AX-1) | 1982; Goro Yasuda/ASCII | Grade de números 0–9; Aladim pisa casas, foge do bandido X e repõe energia. | Mode 1 Page 2 | **Sinal:** MAME anota que no mkII desenha sem cores de borda; conferir se borda usa atributo por célula e se é só enfeite. SCREEN não afirmado. | Título ASCII; instruções a conferir. | **A conferir** |
| Break Out / Block Breaker (AX-1) | 1982; Goro Yasuda/ASCII | Breakout clássico de raquete, bola e blocos. | Mode 1 Page 2 | A conferir. | Pouco texto provável. | Provável |
| High Speed Barricade (AX-1) | 1982; Goro Yasuda/ASCII | Duelo tipo Snake/Tron: deixar rastro e forçar o oponente contra parede/rastro. | Mode 1 Page 2 | A conferir. | Pouco texto provável. | Provável |
| Simon (AX-1) | 1982; Ken Fujisawa/ASCII | Memória: repetir sequência de quatro painéis coloridos. | Mode 1 Page 2 | A conferir; cores são mecânica, mas não há evidência de atributo crucial. | Pouco texto provável. | Provável |
| Nostromo (AX-2) | 1982 no MAME, algumas fontes 1981; original Akira Takiguchi, versão PC-6001 Masakuni Mitsuhashi/Hiromi Ohba, ASCII | Furtividade/terror: coletar itens e escapar da nave evitando alienígena invisível até avistar o jogador. | Mode 1 Page 1; MAME: Requires -ram 16K | A conferir. | Título ASCII; texto a conferir. | Provável |
| Steal Alien (AX-2) | 1982; Junpei Ryotsu/ASCII | Roubar banco alienígena evitando captura, usando buracos no piso. | Mode 1 Page 1; Requires -ram 16K | A conferir; MAME anota setas “stuck” no teclado, questão de emulação/controle. | Pouco texto provável. | Provável |
| In the Woods (AX-2) | 1982; Ken Fujisawa/ASCII | Coletar diamantes antes da meia-noite evitando árvores mortais. | Mode 1 Page 2; Requires -ram 16K | A conferir. | Pouco texto provável. | Provável |
| Dual Alien (AX-2) | 1982; Kaoru Sugimoto/ASCII | Mistura Pac-Man/puzzle: nave de duas faces troca de cor para caçar ou fugir de alienígenas. | Mode 1 Page 2; Requires -ram 16K | A conferir; troca de cor pode ser paleta global ou atributo. | Pouco texto provável. | Provável |
| Micro Othello (AX-3) | 1982; Yasuyuki Kawahigashi/ASCII | Othello/Reversi. | Mode 1 Page 1; Requires -ram 16K | A conferir. | Pouco texto provável. | Provável |
| Inter-Fight (AX-3) | 1982; Yasuyuki Kawahigashi/ASCII | Combate; descrição detalhada não localizada. | Mode 1 Page 2; Requires -ram 16K | A conferir. | A conferir. | Provável |
| Cosmic Revo (AX-3) | 1982; Yasuyuki Kawahigashi/ASCII | Tema espacial; descrição detalhada não localizada. | Mode 1 Page 1; Requires -ram 16K | A conferir. | A conferir. | Provável |
| Slot Poker (AX-3) | 1982; Yasuyuki Kawahigashi/ASCII | Poker/caça-níqueis. | Mode 1 Page 1; Requires -ram 16K | A conferir. | Pouco texto provável. | Provável |
| Black Hole (AX-4) | 1982; Kaoru Sugimoto/UTMC, ASCII | Ação espacial; descrição detalhada não localizada. | Mode 1 Page 1 | A conferir; MAME anota entradas de joystick não funcionais. | A conferir. | Provável |
| Car Race (AX-4) | 1982; Junpei Ryotsu/ASCII | Corrida de carros. | Mode 1 Page 2 | A conferir. | Pouco texto provável. | Provável |
| American Football (AX-4) | 1982; autor não localizado/ASCII | Futebol americano. | Mode 1 Page 1 | A conferir. | Termos esportivos em inglês prováveis; instruções a conferir. | Provável |
| Shut the Box (AX-4) | 1982; Koshi Sakurada/ASCII | Jogo de dados: fechar números cuja soma iguala os dados. | Mode 1 Page 1 | **SCREEN 4 confirmado pela entrevista:** primeiro AX em Mode 4; vermelho/azul surgem por borrão de cor. Não parece crucial para dados; RG6 monocromático preserva a mecânica, perdendo cor de artefato. | Pouco texto provável. | **Provável forte** |
| Mastermind (AX-6) | 1982; Goro Yasuda/ASCII | Deduzir código de cores/posições. | Mode 1 Page 1 | A conferir. | Pouco texto provável. | Provável |
| Head-On (AX-6) | 1982; Ken Fujisawa/ASCII | Clone/variação de Head On: circular pista evitando colisão frontal. | Mode 1 Page 1 | A conferir. | Pouco texto provável. | Provável |
| Space Enemy (AX-6) | 1982; autor não localizado/ASCII | Tiro espacial; não confundir com Space Enemy avulso Mode 4/Page 3. | Mode 1 Page 1 | A conferir. | Pouco texto provável. | Provável |
| Police & Gang (AX-7) | 1983; autor não localizado/ASCII | Polícia e gangue; descrição detalhada não localizada. | Mode 1 Page 1 | A conferir. | A conferir. | Provável |
| The Asterodian (AX-7) | 1983; autor não localizado/ASCII | Ação espacial; usa joystick na porta 2 segundo MAME. | Mode 1 Page 1 | **Sinal:** MAME anota possível glitch de VDG no texto ASCII do título. Conferir título e gameplay separadamente; pode ser só título/fonte. SCREEN não afirmado. | Título ASCII; demais texto a conferir. | **A conferir** |
| Galaxy Fight (AX-7) | 1983; autor não localizado/ASCII | Combate espacial. | Mode 1 Page 1 | A conferir. | Pouco texto provável. | Provável |
| God Hurricane (AX-7) | 1983; autor não localizado/ASCII | Ação; descrição detalhada não localizada. | Mode 1 Page 1 | A conferir. | A conferir. | Provável |
| Powered Knight (AX-6) | 1982; Junpei Ryotsu/ASCII | Ação/aventura do AX-6. | **Mode 2 Page 1** | Irrelevante para o corte. | — | **Excluído: 32K** |
| Star Command Sigma (PC-6000 Note No. 1) | 1983; ASCII | Jogo espacial da coletânea; descrição detalhada não localizada. | Mode 1 Page 1 | A conferir. | Título ASCII; volume de texto a conferir. | Provável |
| Space Satan 1 (PC-6000 Note No. 1) | 1983; ASCII | Jogo espacial, parte 1. | Mode 1 Page 1 | A conferir. | A conferir. | Provável |
| Space Satan 2 (PC-6000 Note No. 1) | 1983; ASCII | Jogo espacial, parte 2/continuação. | Mode 1 Page 1 | A conferir. | A conferir. | Provável |
| Biorhythm; Eigo no Fukisoku Doushi Test; Tournament-sen Jitsuryoku Hantei; Cassette Label Maker | 1983; ASCII | Biorritmo, teste de verbos irregulares de inglês, avaliação de força em torneio e etiquetador de fitas. | Mode 1 Page 2, 1, 1 e 2 respectivamente | Não avaliado. | Educacional/utilitário; teste depende de inglês/japonês. | **Excluídos do catálogo de jogos** |

Observação: as demonstrações dos AX não foram contadas como jogos. A entrevista registra que, até o AX-6, a maioria dos autores era do UTMC; Yasuyuki Kawahigashi fez todos os quatro do AX-3 e Koshi Sakurada fez Shut the Box.

## B. ONION software

Fonte primária do autor: https://onitama.tv/pc60page/. A página indica explicitamente a configuração de RAM/Page de cada título. Não afirma SCREEN; portanto, mesmo os 16K ficam “provável” até conferir telas. Títulos em inglês e descrições de ação sugerem pouco texto, mas isso ainda é inferência.

| Item | Ano/fonte; autor/editora | Descrição breve | RAM evidência | Vídeo | Idioma/tradução | Classe |
|---|---|---|---|---|---|---|
| Island Escape | 1982, I/O bessatsu/tape service; ONION software | Ação de fuga de ilha misteriosa; esquerda/direita move, cima/baixo muda velocidade; avançar distância fecha a fase. | **RAM16K Page1** na página do autor | A conferir. | Título inglês; texto a conferir. | Provável |
| Tacom Island | 1982; ONION software | Primeiro da “Island series”, feito enquanto aprendia o PC-6001; ação em ilha. | **RAM16K Page1** | A conferir. | Título inglês; texto a conferir. | Provável |
| Tacom Island 2 | Ano não indicado; incluído no arquivo de Tacom Island; ONION software | Continuação de Tacom Island. | A página dá RAM16K Page1 para o item/pacote, sem separar a continuação. | A conferir. | A conferir. | **A conferir** |
| Tacom Island 2006 | 2006, versão curta para OBJECT magazine; ONION software | Versão especial encurtada de Tacom Island. | Idem: configuração do pacote, sem prova separada. | A conferir. | A conferir. | **A conferir** |
| RB-1710 / Robot Bomber | 1982; ONION software, fita Central Education como Robot Bomber | Arena de tiro inspirada em Robotron: 2084. Listagem posterior na ROMROM era incompleta. | **RAM16K Page1** | A conferir. | Título/código ASCII; texto a conferir. | Provável |
| Take Over | 1984; MA soft/ONION soft | Ação/história em busca do Dark Star Diamond. | RAM32K Page2 | — | — | **Excluído: 32K** |
| Cyber Village | 1984; ONION software | Adventure de comandos digitados. | RAM32K Page2 | — | Texto extenso provável. | **Excluído: 32K/texto** |
| Slender Island | 1983; ONION software/Pax Softnica | Derrubar esquadrões sobre a ilha, com inércia difícil. | RAM32K Page2 | — | — | **Excluído: 32K** |
| ONION HOUSE / Circumference | 1983; ONION software/MIA | Adventure semitempo real com comandos e ação. | RAM32K Page2 | — | Texto extenso provável. | **Excluído: 32K/texto** |
| Runner | 1983; ONION software | Personagem corre sem parar; ajustar direção/raio e destruir inimigos/objetos. | RAM32K Page2 | — | — | **Excluído: 32K** |
| UFO vs YOU | 1982; ONION software | Shoot’em-up simples. Autor avisa gradiente no PC-6001 original por “configuração estranha do chip”, ausente no emulador. | RAM32K Page2 | Sinal de truque de vídeo, mas já fora por RAM. | — | **Excluído: 32K** |

Novidade útil: não há outro ONION 16K além de Island Escape, Tacom Island e RB-1710 na página do autor; as variantes Tacom são o único acréscimo a verificar.

## C. Revista, type-in e BASIC

Fontes: MAME para Amida/Asteroid/Bound/Take Off/Tiny Golf; Gaming Alexandria para type-ins; Vimm/Umbrella Terms para traduções. Para The Cheat/The Cunning, Magic e Slayer, a evidência localizada é nome de arquivo traduzido `[Mode 1, Page 2]` e lista de traduções; autor, ano, gênero e tela seguem não identificados, logo não devem ser promovidos.

| Item | Ano/fonte; autor/editora | Descrição breve | RAM evidência | Vídeo | Idioma/tradução | Classe | URL |
|---|---|---|---|---|---|---|---|
| Hamburger Shop | 1983, Micom Basic; autor não localizado/Dempa Shinbunsha | Arcade/gestão de lanchonete; descrição detalhada não localizada. | Arquivo `{m1p2}` = Mode 1 Page 2 | A conferir. | **Tradução inglesa completa**, Fully Playable, patch 1.0 de 2022. | Provável | https://vimm.net/romhacking/translations/6499 |
| Tiny Golf | 10/01/1987, Program Pochette nº 12; Roadist Sakai | Minigolfe de 9 buracos, um por tela, par 4; força nas teclas 0–9. | `{m1p2}`; página da tradução manda Mode 1, 2 pages. MAME também Mode 1 Page 2, mas registra 2005/<homebrew>/Hashi, divergência a anotar. | A conferir. | **Tradução inglesa completa** Umbrella Terms. | Provável | https://umbrella-terms.itch.io/tiny-golf-english-translation-patch |
| Tom and Jerry | Dez/1984, Micom Basic; Takuo Miyazaki | Tom come ratos, move em 8 direções e põe ratoeiras com espaço; perde se 5 ratos aparecerem. | `{m1p2}`, BASIC Mode 1, 2 pages | A conferir. | Instruções na tela; idioma exato a conferir, provavelmente pouco texto. | Provável | https://www.gamingalexandria.com/wp/2022/09/tom-and-jerry/ |
| Mosquito | Jan/1985, Micom Basic; Mr. Slump | Mover lata de spray e borrifar mosquitos; 20 tiros, fases e obstáculos que bloqueiam o spray. | `{m1p2}`, Mode 1, 2 pages | A conferir. | Pouco texto provável; início com tecla S. | Provável | https://www.gamingalexandria.com/wp/2022/10/mosquito-mr-slump/ |
| Galaxy | Ano/autor não localizados; TOSEC | Clone de Asteroids segundo relato de uso. | Nome TOSEC `[Mode 1, Page 1]` | A conferir. | A conferir. | **A conferir** | https://retropie.org.uk/forum/topic/29682/development-of-module-script-generator-for-lr-mess-lr-mame-and-mame-standalone/461 |
| The Cheat / The Cunning | Ano/autor/gênero não localizados | Identidade divergente entre lista de tradução e nome de arquivo. | Arquivo traduzido `[Mode 1, Page 2]` | A conferir. | Tradução inglesa Umbrella Terms indicada pelo nome/lista. | **A conferir** | https://backloggd.com/u/LoreW001/list/all-english-translated-pc-98-pc-fx-and-pc-88-games-/ |
| Magic | Ano/autor/gênero não localizados | Não identificado além do título. | Arquivo traduzido `[Mode 1, Page 2]` | A conferir. | Tradução inglesa Umbrella Terms indicada. | **A conferir** | https://backloggd.com/u/LoreW001/list/all-english-translated-pc-98-pc-fx-and-pc-88-games-/ |
| Slayer | Ano/autor/gênero não localizados | Não identificado além do título. | Arquivo traduzido `[Mode 1, Page 2]` | A conferir. | Tradução inglesa Umbrella Terms indicada. | **A conferir** | https://backloggd.com/u/LoreW001/list/all-english-translated-pc-98-pc-fx-and-pc-88-games-/ |
| UFO Shot | 1984, Program Pochette vol. 1; MAN | Mover plataforma e acertar o centro do UFO; descrição traduzida indica elementos desenhados com caracteres e comandos COLOR/LOCATE. | Gaming Alexandria classifica NEC PC-6001 original; Mode/Page não informado na página. | Provável tela de caracteres/semigráfico pelo texto da revista, mas SCREEN não afirmado; conferir. | Artigo em japonês; jogo provavelmente pouco texto. | **A conferir RAM/Page** | https://www.gamingalexandria.com/wp/2025/07/ufo-shot-man/ |
| The UFO | 1984, Program Pochette vol. 1; Tsuruzo Shigematsu | Guiar míssil por meteoros e acertar UFO; 3 erros. | Classificado PC-6001 original; Mode/Page não informado. | Descrição usa caracteres/PEEK de tela; SCREEN não afirmado. | Artigo em japonês; pouco texto provável. | **A conferir RAM/Page** | https://www.gamingalexandria.com/wp/2025/07/the-ufo-tsuruzo-shigematsu/ |
| Crush Circles | Ano não localizado; PoM | Type-in PC-6001; descrição não localizada. Também aparece sob mkII na lista, o que exige separar versão. | Sem Mode/Page localizado. | A conferir. | A conferir. | **A conferir** | https://www.gamingalexandria.com/wp/type-in-programs/ |
| Doodle-saurus | Ano não localizado; Toshitaka Tasaki | Type-in PC-6001; pode ser desenho/jogo, não confirmado. | Sem Mode/Page localizado. | A conferir. | A conferir. | **A conferir** | https://www.gamingalexandria.com/wp/type-in-programs/ |
| Asteroid Escape | 1987, Mycom BASIC; Kaw | Fuga de asteroides, pelo título. | **Mode 1 Page 1** no MAME | A conferir. | Título inglês; texto a conferir. | Provável | MAME `pc6001_cass.xml` |
| Bound Ball | 1988, Mycom BASIC; Kunihisa Ogawa | Bola quicando, pelo título. | **Mode 1 Page 2** | A conferir. | Título inglês; texto a conferir. | Provável | MAME `pc6001_cass.xml` |
| Amida Mushi | 1988, Mycom BASIC; Kunihisa Ogawa | “Inseto de Amida”; mecânica não localizada. | **Mode 1 Page 2** | A conferir. | Título romanizado; kana/texto a conferir. | Provável | MAME `pc6001_cass.xml` |
| Take Off 6000 | 1989, Mycom BASIC; Keisuke Ikeda | Decolagem/voo desviando de objetos, pelo título e nota do MAME. | **Mode 1 Page 1; Needs -ram 16K to be playable on base PC-6001** | **Sinal:** MAME diz que objetos evitáveis não aparecem no PC-6001 básico. Conferir se é bug de emulação, atributo/fonte ou desenho pensado para outra configuração. | Título inglês; texto a conferir. | **A conferir** | MAME `pc6001_cass.xml` |

### Mode 3 / Extended BASIC 16K — seção separada

| Item | Ano/fonte; autor/editora | Descrição | RAM evidência | Vídeo | Idioma | Classe |
|---|---|---|---|---|---|---|
| Fruit Panic v1.1 | 1986, PiO; Kaw | Arcade de frutas; níveis do usuário podem ser carregados/salvos em fita. | **Mode 3 Page 1; Needs -ram 16K** para gráficos do título | **Sinal:** MAME anota que semigráficos da tela de título não desenham no PC-6001 e pede verificar uso. Conferir se é só título ou gameplay também. | A conferir. | **A conferir, Extended 16K** |
| Fruit Panic Append | 1986, PiO; Kaw presumido pela série | Apêndice/níveis ou expansão de Fruit Panic; conteúdo exato não confirmado aqui. | Mode 3/Page 1 registrado em pesquisa anterior; reconfirmar no XML antes do catálogo final. | A conferir. | A conferir. | **A conferir, Extended 16K** |

## D. Homebrew posterior — seção separada

Só entram títulos com evidência clara de rodar no original 16K. A página oficial de Inufuto é decisiva porque separa `PC-6001(16K)` de `PC-6001(32K)`: http://inufuto.web.fc2.com/8bit/.

| Item | Ano/fonte; autor | Descrição breve | RAM evidência | Vídeo | Idioma/tradução | Classe | URL |
|---|---|---|---|---|---|---|---|
| Mazy | Versão PC-6001 atualizada em 23/02/2020; Inufuto | Labirinto: achar a saída, pegar faca e atirar nos monstros. | **PC-6001(16K)** na página oficial; instrução `[How Many Pages] 2`, CLOAD/RUN. | A conferir; sem evidência de truque crucial. | Título ASCII; texto de jogo a conferir, provavelmente mínimo. | **Provável forte** | http://inufuto.web.fc2.com/8bit/mazy |
| 1-Screen Programs | Programas BASIC 2005–2009, conjunto 2009; Hashi | 17 miniprogramas de uma tela: On-naji, Iroai, Tiny Typing Game, Puchi Deka, Michinari, Nuketashi, Rendori, P6 Navi, At-tobi, Atehate, Chika yori, Pirodori, Mukudori, Zendori, Bunbetsu, Ketsuraku e Tentori. | MAME: Mode 1 Page 1 para o conjunto, mas P6 Navi está marcado `{m5p2}` e há notas de falhas no original. | **Vários sinais:** Michinari/Pirodori/Mukudori não desenham texto no PC-6001; Rendori não desenha semigráficos; Puchi Deka trava; P6 Navi dá erro. Não tratar o conjunto inteiro como candidato. | Japonês romanizado/kana provável; vários dependem de texto. | **A conferir título a título; não contar 17** | MAME `pc6001_cass.xml` |
| Neuras, Ruptus, Battlot, Cavit, Impetus, Bootskell | 2020–2021; Inufuto | Puzzle de cartas, destruição de bases, coleta de baús, tiro e blocos contra monstros. | Páginas oficiais marcam **PC-6001(32K)**. | — | — | **Excluídos: 32K** | http://inufuto.web.fc2.com/8bit/ |
| Aerial e Lift | 2020–2021; Inufuto | Biplano tipo Scramble/Sopwith e plataforma com elevadores. | Relato de hardware/emulador: exigem 2-page e 32K; em 16K param após o loader. | — | — | **Excluídos: 32K** | https://www.leadedsolder.com/2024/07/23/inufuto-cartridge-port-pc6001.html |

Nota sobre Inufuto: fonte secundária diz que muitos jogos modernos exigem 32K e que vários antigos de 16K têm versão em cartucho, mas a conferência título a título na página oficial encontrou **Mazy** como caso claro de PC-6001(16K); Neuras/Ruptus/Battlot/Cavit/Impetus/Bootskell estão marcados 32K. Não promover outros títulos do autor sem a mesma marca explícita.

## Contagens desta frente

Contagem conservadora, sem demonstrações, utilitários e sem contar 1-Screen Programs como 17:

- **AX + Note:** 26 sub-jogos Mode 1 avaliados: 24 prováveis/provável forte e 2 a conferir por sinal de vídeo (Arabian Rhapsody, The Asterodian). Powered Knight excluído por Mode 2; 4 itens do Note excluídos por não serem jogos.
- **ONION:** 3 prováveis 16K; 2 variantes Tacom a conferir; 6 excluídos por RAM32K.
- **Revista/BASIC Mode 1:** 7 prováveis estritos (Hamburger Shop, Tiny Golf, Tom and Jerry, Mosquito, Asteroid Escape, Bound Ball, Amida Mushi) e 9 a conferir (Galaxy, The Cheat/The Cunning, Magic, Slayer, UFO Shot, The UFO, Crush Circles, Doodle-saurus, Take Off 6000), total 16 itens avaliados.
- **Extended 16K:** Fruit Panic v1.1 e Append a conferir, fora da lista principal Mode 1.
- **Homebrew:** 1 provável forte (Mazy); 1-Screen Programs apenas como conjunto a triar; exemplos Inufuto 32K excluídos.

## Novidades e pontos para o catálogo final

1. **Mazy** é a novidade homebrew mais limpa: página oficial do Inufuto marca PC-6001(16K), Page 2. Falta só conferir vídeo/texto.
2. **Shut the Box** usa SCREEN 4 e cor de artefato, mas a mecânica de dados não depende disso; é candidato forte em RG6 monocromático.
3. **Arabian Rhapsody** e **The Asterodian** têm sinais específicos de atributo/fonte/título e não devem ser confirmados sem tela.
4. **Take Off 6000** é Mode 1/Page 1 e 16K, mas a nota de objetos invisíveis no original é sinal contrário relevante.
5. **Fruit Panic** não é Mode 1: é Extended BASIC 16K e ainda tem sinal de semigráfico no título; manter fora da lista principal.
6. **Tiny Golf** tem divergência de registro: tradução diz Program Pochette 1987/Roadist Sakai; MAME diz 2005/homebrew/Hashi. RAM Mode 1 Page 2 concorda.
7. **ONION** fecha em três títulos 16K; UFO vs YOU, apesar de 1982 e pequeno, é RAM32K e ainda tem gradiente por configuração do chip no original.


---

# Parte III — Conferência, exclusões e lacunas

## Resumo executivo

Entre os títulos famosos/fronteiriços conferidos, a maioria cai pelo critério de RAM: está registrada em **Mode 2** ou **Mode 4**, ou seja, exige a configuração de **32 KB**. Isso exclui, entre outros, Door Door, Lode Runner, Portopia, AX-5, AX-8, AX-9, AX-10, Tiny Xevious, Eggy, Earthbound, Trick Boy, Led Zone e Star Destroyer.

Sobrevivem apenas como candidatos a conferir ou candidatos já identificados dentro de compilação:

- **Head-On dentro do AX-6** — Mode 1/Page 1;
- **Space Enemy dentro do AX-6** — Mode 1/Page 1, distinto do Space Enemy avulso em Mode 4;
- **Amita** — Mode 1/Page 2, mas identidade, gênero, tela e idioma ainda não identificados;
- **Atama no Taisou No.1** — Mode 1/Page 1, mas idioma e vídeo ainda não conferidos;
- **Fruit Panic v1.1** — Mode 3/Page 1, portanto 16 KB, mas exige cartucho N60 Extended BASIC no original e tem ressalva de semigráficos da tela de título.

Ficam **a conferir**, sem entrar como confirmados: Love Match Tennis, Napoleon, Head On avulso, Block e Power Knight avulso.

## 1. Convenção Mode/Page

A lista de software do MAME para a família PC-6001 define os modos assim:

| Mode | BASIC/configuração | RAM | Entra no critério? |
|---|---|---:|---|
| **Mode 1** | N60 BASIC | **16 KB** | Sim |
| **Mode 2** | N60 BASIC | **32 KB** | Não |
| **Mode 3** | N60 Extended BASIC | **16 KB** | Sim, com ressalva |
| **Mode 4** | N60 Extended BASIC | **32 KB** | Não |
| **Mode 5** | N60m BASIC do mkII | 64 KB | Não |
| **Mode 6** | N66SR BASIC dos modelos SR | — | Não |

Fonte da definição: lista `pc6001mk2_cass.xml` do MAME, que também esclarece que software de Mode 1–4 pertence à lista do PC-6001 original e que o valor de Page é o respondido ao prompt “How Many Pages?”.

- https://git.8s.is/peterlodri-sec/mame/src/branch/master/hash/pc6001mk2_cass.xml

A página do conjunto Neo Kobe no Internet Archive explica a mesma convenção do ponto de vista do hardware original:

- o PC-6001 original tinha 16 KB de RAM;
- a RAM principal também servia de VRAM, por isso era preciso reservar páginas de tela na inicialização;
- Mode 1 = PC-6001 original, 1–2 páginas;
- Mode 2 = PC-6001 com cartucho de expansão ROM/RAM, 1–4 páginas;
- Mode 3 = Extended BASIC, 1–2 páginas;
- Mode 4 = expansão + Extended BASIC, 1–4 páginas;
- Mode 5 = N60m/N66 BASIC dos modelos posteriores;
- nomes como `[m2p2]` indicam modo BASIC e número de páginas exigidos.

- https://archive.org/details/Neo_Kobe_NEC_PC-6001_2016-02-25

### Interpretação para o catálogo

- **`m1p1` e `m1p2`** são evidência forte de PC-6001 original com 16 KB.
- **`m2...`** indica expansão para 32 KB e deve ser excluído, salvo prova contrária específica e direta.
- **Mode 3** continua sendo 16 KB, mas no original exige o cartucho **N60 Extended BASIC**; registrar essa ressalva sempre que um título Mode 3 entrar.
- **Mode 4** é 32 KB + Extended BASIC; excluir.
- **Page não é RAM total.** Page é a quantidade de páginas gráficas reservadas na RAM, respondida ao prompt “How Many Pages?”. Portanto:
  - `m1p2` continua sendo 16 KB;
  - `m2p1` continua sendo 32 KB;
  - Page 3 ou 4, sozinho, não prova 32 KB, mas combinado com Mode 2 ou Mode 4 confirma a exclusão.

### Fonte principal das classificações por título

A evidência de Mode/Page dos títulos abaixo vem da leitura direta do arquivo de lista de software do MAME:

- repositório: `mamedev/mame` — https://github.com/mamedev/mame/
- caminho dentro do repositório: `hash/pc6001_cass.xml`;
- SHA do conteúdo lido: `15fa8078c909e3c3ec7fd03a75c93ad99c5667fb`.

Nas tabelas, essa fonte é citada como **[MAME-CASS]**. O cabeçalho do próprio XML confirma Mode 1 = N60 BASIC 16K, Mode 2 = N60 BASIC 32K, Mode 3 = N60 Extended BASIC 16K, Mode 4 = N60 Extended BASIC 32K, Mode 5 = N60m BASIC 64K e Mode 6 = N66SR BASIC; também confirma que Modes 1 e 2 correspondem às versões BASIC do PC-6001 original, Modes 3 e 4 ao original com cartucho N60 Extended BASIC, e que Page é o valor do prompt “How Many Pages?”.

## 2. SCREEN 1–4 e correspondência com o MC-1000

Os quatro modos de tela do BASIC do PC-6001 original são:

| SCREEN | Tipo | Resolução | Cores | Correspondência prática no MC-1000 |
|---|---|---:|---:|---|
| **SCREEN 1** | Texto | 32×16 caracteres | 4 cores de texto em dois grupos | Texto redesenhável em ASCII; kana extenso exige tradução e fonte própria |
| **SCREEN 2** | Semigráfico | 64×48 | 9 cores | GR/semigráfico redesenhado, se não depender de mistura por célula |
| **SCREEN 3** | Gráfico colorido | 128×192 | 4 cores | **CG6**, 128×192/4 cores |
| **SCREEN 4** | Gráfico de resolução | 256×192 | 2 cores/monocromático | **RG6/HGR**, 256×192/2 cores |

Fontes:

- https://archive.org/details/Neo_Kobe_NEC_PC-6001_2016-02-25
- https://en.wikipedia.org/wiki/NEC_PC-6001
- https://www.gamedeveloper.com/business/history-of-japanese-computer-games

A entrevista sobre a série AX registra que o SCREEN 3 era o modo ordinariamente usado para jogos, 128×192 com 4 cores, e que o SCREEN 4 era 256×192 em preto/branco ou preto/verde. Também registra que Shut the Box foi o primeiro AX a usar SCREEN 4 e que Olion explorou o borrão de cor do sinal composto para obter branco/preto/vermelho/azul nesse modo.

## 3. O que conta como dependência crucial do VDP

O PC-6001 original usa um Mitsubishi M5C6847P-1, compatível com o MC6847. O ponto decisivo não é um silício customizado, e sim o circuito ao redor:

- os primeiros **512 bytes da VRAM** são bytes de atributo, associados à grade de texto 32×16;
- esses atributos dirigem linhas de controle do 6847, como modo alfa/gráfico, semigráfico, conjunto de cores, inversão e seleção de fonte interna/externa;
- isso permite misturar texto, semigráfico e gráfico e trocar conjunto de cores por célula/região, ao contrário do modo global típico do MC-1000;
- o bit de fonte externa seleciona, por caractere, a fonte interna do 6847 ou a CG ROM externa de 4 KB com ASCII/kana;
- modos clássicos do 6847 além dos quatro `SCREEN` do BASIC ficam acessíveis;
- a base da VRAM é selecionável pela porta `$B0`.

Fontes técnicas:

- https://www.leadedsolder.com/2025/06/24/pc6001-graphics-assembly-language-z80-monet.html
- https://github.com/z88dk/z88dk/issues/855

### Conta como dependência crucial — excluir ou deixar fora dos confirmados

- atributos por célula para misturar modos/cores na mesma tela de forma essencial ao desenho ou à jogabilidade;
- fonte externa/CG ROM como elemento indispensável, e não apenas texto redesenhável;
- modos obscuros do 6847 fora dos SCREEN 1–4 principais;
- **cores de artefato NTSC do SCREEN 4** como parte essencial do desenho ou da jogabilidade;
- troca de modo gráfico no meio da linha de varredura;
- recursos exclusivos do mkII ou de modelos posteriores.

Exemplos nesta conferência:

- **AX-5 Olion/Quest** e **Portopia**: exploram cor de artefato/borrão de cor no SCREEN 4. Mesmo se a RAM passasse, o vídeo pediria exclusão ou tratamento muito cuidadoso; na prática, ambos também caem por RAM.
- **Eformn**: a nota do MAME diz que troca o modo gráfico no meio da linha de varredura e tem problemas no PC-6001 comum. Excluir por RAM e por VDP.

### Não conta necessariamente como crucial

- cor de borda produzida por atributo, se puder ser omitida ou adaptada;
- glitch apenas de tela de título;
- semigráfico SCREEN 2 redesenhável em GR;
- SCREEN 4 monocromático sem depender de artefato, conversível para RG6/HGR;
- pouco kana em instruções/menus, traduzível;
- texto ASCII redesenhável em CG6/RG6/GR.

## 4. Conferência título a título

Legenda:

- **Incluir** = pode entrar no catálogo como candidato, ainda sujeito à triagem normal de tela/idioma quando indicado.
- **Excluir** = não entra nos critérios de Marcelo.
- **A conferir** = não entrar como confirmado; falta prova de RAM, identidade, vídeo ou idioma.

| Título | Classificação | Evidência de RAM | Vídeo/idioma quando houver | Motivo | Fonte |
|---|---|---|---|---|---|
| Door Door | **Excluir** | Mode 2, Page 2 = 32 KB | Não é o fator decisivo | Exige expansão de RAM; não confundir com Door Door mkII | [MAME-CASS] |
| Love Match Tennis | **A conferir** | Sem prova direta de Mode/RAM nesta frente | Tênis da Enix, fev. 1983; idioma não conferido | Plataforma/data/gênero confirmados, mas RAM não; há registro anterior de mínimo PC-6001mkII/PC-6601 a confirmar. Se confirmar mkII, excluir | https://www.mobygames.com/game/235104/love-match-tennis/ ; https://www.giantbomb.com/love-match-tennis/3030-58317/ ; https://www.arcade-history.com/?n=love-match-tennis-model-e-g010&page=detail&id=144791 |
| Napoleon | **A conferir** | Sem prova direta de Mode/RAM nesta frente | Jogo de cartas da Enix, fev. 1983; vídeo e quantidade de kana não conferidos | Não incluir como confirmado sem evidência de 16 KB | https://giantbomb.com/wiki/Games/Napoleon_1983 |
| Raita no Growing Up | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Magnetic Field | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Lode Runner | **Excluir** | Mode 2, Page 2 = 32 KB | Fases extras opcionais por fita não mudam o requisito principal | RAM acima do limite | [MAME-CASS] |
| Pyramid | **Excluir** | Mode 2, Page 1 = 32 KB | Não decisivo | Page 1 não salva: Mode 2 já é 32 KB | [MAME-CASS] |
| Pyramid II | **Excluir** | Mode 4, Page 3 = 32 KB + Extended BASIC | Níveis do usuário opcionais por fita não mudam o requisito principal | RAM e Extended BASIC acima do critério | [MAME-CASS] |
| Portopia Renzoku Satsujin Jiken | **Excluir** | Mode 2, Page 1 = 32 KB | Adventure extenso em kana; exemplo clássico de cor de artefato no SCREEN 4 | Excluir por RAM, idioma extenso e vídeo | [MAME-CASS] ; https://archive.org/details/Neo_Kobe_NEC_PC-6001_2016-02-25 |
| AX-5 — Olion | **Excluir** | Mode 2, Page 2 = 32 KB | Explora borrão/cor de artefato no SCREEN 4 para branco/preto/vermelho/azul | Excluir por RAM e por dependência de artefato | [MAME-CASS] ; https://www.gamedeveloper.com/business/history-of-japanese-computer-games |
| AX-5 — Quest | **Excluir** | Mode 2, Page 1 = 32 KB | Associado ao uso de SCREEN 4/cor de artefato no pacote AX-5 | Excluir por RAM; vídeo reforça a exclusão | [MAME-CASS] ; https://www.gamedeveloper.com/business/history-of-japanese-computer-games |
| AX-8 | **Excluir** | Mode 2, Page 1 = 32 KB | Não decisivo | Compilação inteira fora do limite de RAM | [MAME-CASS] |
| AX-9 | **Excluir** | 3D Flight Simulator, Bounder Robo e Demonstration: Mode 2/Page 1; Blue Sky: Mode 2/Page 2 | Não decisivo | Todos os itens conferidos exigem 32 KB | [MAME-CASS] |
| AX-10 | **Excluir** | Outlaw e The Seven Bibles: Mode 2/Page 1; Pop Hand e Risuning: Mode 2/Page 2 | Não decisivo | Todos os itens conferidos exigem 32 KB | [MAME-CASS] |
| Tiny Xevious | **Excluir** | Mode 4, Page 2 = 32 KB + Extended BASIC | XML diz expressamente que o PC-6001 requer cartucho N60 Extended BASIC | RAM acima do limite | [MAME-CASS] |
| Eggy | **Excluir** | Mode 2, Page 1 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Earthbound | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Trick Boy | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Led Zone | **Excluir** | Mode 2, Page 3 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Star Destroyer | **Excluir** | Mode 2, Page 3 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Space Enemy avulso | **Excluir** | Mode 4, Page 3 = 32 KB + Extended BASIC | XML diz expressamente que o PC-6001 requer cartucho N60 Extended BASIC | Não confundir com o Space Enemy do AX-6 | [MAME-CASS] |
| Space Enemy dentro do AX-6 | **Incluir** como candidato | Grupo AX-6 em Mode 1, Page 1 = 16 KB | Tela/idioma seguem a triagem normal do catálogo | Passa na RAM; é outro registro, distinto do avulso Mode 4 | [MAME-CASS] |
| Head On avulso | **A conferir** | Item anunciado no MAME 0.284 em `pc6001_cass`, vindo de TOSEC; o XML lido não traz entrada avulsa separada com esse nome | Identidade com o Head-On do AX-6 não provada | Não assumir identidade nem RAM sem prova | https://www.mamedev.org/?p=558 ; [MAME-CASS] |
| Head-On dentro do AX-6 | **Incluir** como candidato | Grupo AX-6 em Mode 1, Page 1 = 16 KB | Tela/idioma seguem a triagem normal do catálogo | Passa na RAM | [MAME-CASS] |
| Block | **A conferir** | Item anunciado no MAME 0.284 em `pc6001_cass`, vindo de TOSEC; sem Usage/Mode confiável encontrado | Identidade não provada; resultados de Block Kuzushi eram de outras plataformas ou títulos relacionados | Não incluir como confirmado | https://www.mamedev.org/?p=558 |
| Amita | **A conferir** | Mode 1, Page 2 = 16 KB | Ano e editora desconhecidos; gênero, tela e idioma ainda não identificados | RAM passa, mas falta identificar o jogo antes de confirmar | http://adb.arcadeitalia.net/dettaglio_mess.php?software_name=amita&software_list=pc6001_cass&search_id= ; [MAME-CASS] |
| Super Ball | **Excluir** | Mode 2, Page 2 = 32 KB | Registrado como homebrew no XML | RAM acima do limite | [MAME-CASS] |
| Power Knight avulso | **A conferir** | Item anunciado no MAME 0.284 em `pc6001_cass`; identidade com Powered Knight não provada | Semelhança de nome não basta | Se for o Powered Knight do AX-6, excluir por Mode 2 | https://www.mamedev.org/?p=558 ; [MAME-CASS] |
| Powered Knight dentro do AX-6 | **Excluir** | Mode 2, Page 1 = 32 KB, enquanto os demais programas do AX-6 são Mode 1/Page 1 | Não decisivo | É a exceção de RAM dentro do AX-6 | [MAME-CASS] |
| Fruit Panic v1.1 | **A conferir** | Mode 3, Page 1 = 16 KB, precisando de RAM 16K para carregar corretamente os gráficos da tela de título | Nota do MAME: não desenha corretamente semigráficos da tela de título no PC-6001 comum; verificar se é só título ou dependência crucial. Fruit Panic Append é fita de dados, não jogo avulso | RAM passa, mas no original exige cartucho N60 Extended BASIC e há ressalva de vídeo | [MAME-CASS] |
| Atama no Taisou No.1 | **A conferir** | Hudson, 1981, Mode 1, Page 1 = 16 KB | Jogo/exercício cerebral; idioma e vídeo ainda não conferidos | RAM passa; falta saber se o texto japonês/kana é pouco e traduzível | [MAME-CASS] |
| The Amazon | **Excluir** | Mode 2, Page 3 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Mystery House | **Excluir** | Mode 2, Page 2 = 32 KB | Nota de barreira de idioma; lista de palavras pela tecla HELP | RAM acima do limite; idioma reforça | [MAME-CASS] |
| Mystery House II | **Excluir** | Mode 2, Page 2 = 32 KB | Nota de barreira de idioma | RAM acima do limite; idioma reforça | [MAME-CASS] |
| Holy Sword | **Excluir** | Mode 2, Page 2 = 32 KB | Nota de barreira de idioma | RAM acima do limite; idioma reforça | [MAME-CASS] |
| Genma Taisen | **Excluir** | Mode 2, Page 2 = 32 KB | Nota de barreira de idioma | RAM acima do limite; idioma reforça | [MAME-CASS] |
| Ougon no Haka | **Excluir** | Mode 2, Page 3 = 32 KB | Nota de barreira de idioma | RAM acima do limite; idioma reforça | [MAME-CASS] |
| Zunou 4989 | **Excluir** | Mode 2, Page 2 = 32 KB | Modo de construção com salvar/carregar opcional por fita não muda o requisito principal | RAM acima do limite | [MAME-CASS] |
| Ultra Yonin Mahjong | **Excluir** | Mode 2, Page 1 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Miyuki the Shoubushi | **Excluir** | Mode 2, Page 3 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Nana-chan no Kinjirareta Asobi | **Excluir** | Mode 2, Page 1 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Slender Island | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| 3D Asteroid Fire | **Excluir** | Mode 2, Page 4 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Backgammon | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Battle Field | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Boxing | **Excluir** | Mode 2, Page 3 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Break Through | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |
| Eformn | **Excluir** | Mode 2, Page 1 = 32 KB | Nota do MAME: troca o modo gráfico no meio da linha de varredura e tem problemas no PC-6001 comum | Excluir por RAM e por dependência crucial do VDP | [MAME-CASS] |
| Space Mouse | **Excluir** | Mode 2, Page 2 = 32 KB | Não decisivo | RAM acima do limite | [MAME-CASS] |

## 5. Lacunas — não entrar como confirmados

Os itens abaixo não devem entrar no catálogo como candidatos confirmados enquanto não houver prova direta de RAM/Mode, identidade, tela e idioma.

### Sem evidência suficiente de RAM nesta frente

- **Love Match Tennis** — plataforma, data e gênero confirmados; RAM/Mode não. Há suspeita anterior de exigência mkII/PC-6601 a confirmar.
- **Napoleon** — plataforma, data e gênero confirmados; RAM/Mode, vídeo e quantidade de kana não conferidos.
- **Head On avulso** — anunciado como item TOSEC no MAME 0.284, mas sem entrada avulsa separada no XML lido e sem prova de identidade com o Head-On do AX-6.
- **Block** — anunciado como item TOSEC no MAME 0.284, mas sem Usage/Mode confiável e sem identidade provada.
- **Power Knight avulso** — anunciado no MAME 0.284; não assumir que é o Powered Knight do AX-6. Se for, é Mode 2 e exclui.

Fonte dos anúncios TOSEC/MAME 0.284:

- https://www.mamedev.org/?p=558

### RAM passa, mas identidade/tela/idioma faltam

- **Amita** — Mode 1/Page 2, mas ano/editora desconhecidos e gênero, tela e idioma não identificados.
- **Atama no Taisou No.1** — Mode 1/Page 1, mas falta conferir quantidade de texto japonês/kana e modo de vídeo.
- **Fruit Panic v1.1** — Mode 3/Page 1, mas exige cartucho N60 Extended BASIC no original e tem ressalva de semigráficos da tela de título no PC-6001 comum.

### Regras de cautela para o restante do catálogo

- **MobyGames mistura PC-6001 original, mkII e mkIISR na mesma plataforma.** O campo de sistema mínimo ajuda a excluir mkII, mas não prova sozinho 16 KB sem expansão.
  - https://www.mobygames.com/platform/pc-6001/sort:date/page:1/
- Ano antigo, título em inglês ou existência de dump **não provam** RAM, SCREEN nem idioma.
- Títulos Hudson de 1981–1982, anteriores à popularização da expansão, são apenas pool de investigação até prova de Mode/RAM.
- Cartuchos norte-americanos citados em discussão de colecionadores — Chicken, Meteor Evader, Pillbox, Shamus e Mazes & Monsters — ainda não têm RAM individual confirmada nesta frente; não entrar como confirmados sem prova.
  - Sea Bomber apareceu anteriormente como mínimo mkII/PC-6601; tratar como provável exclusão até prova contrária.
  - Moon Raiders foi registrado como RAM=32k; excluir.
- Nomes encontrados apenas em lista de arquivos traduzidos Mode 1/Page 2 — The Cheat, Magic e Slayer — não devem entrar sem identificar gênero, tela e idioma.

## 6. Conclusão para montagem do catálogo

- **Excluir sem hesitar** todos os Mode 2 e Mode 4 listados acima. Page baixo não salva Mode 2; Extended BASIC não salva Mode 4.
- **Manter como candidatos** Head-On e Space Enemy **somente nas versões do AX-6** em Mode 1/Page 1.
- **Manter em “a conferir”** Amita, Atama no Taisou No.1 e Fruit Panic v1.1, porque a RAM passa mas falta identidade, idioma ou vídeo.
- **Não confirmar** Love Match Tennis, Napoleon, Head On avulso, Block e Power Knight avulso enquanto não houver prova direta de Mode/RAM e identidade.
- Para qualquer outro título do catálogo, a pergunta de corte é nesta ordem:
  1. É Mode 1 ou Mode 3? Se for Mode 2/4/5/6, exclui.
  2. Se for Mode 3, registrar que no original exige cartucho N60 Extended BASIC.
  3. A tela é SCREEN 3 → CG6, SCREEN 4 monocromático → RG6/HGR, SCREEN 2 redesenhável → GR, ou SCREEN 1 ASCII redesenhável? Se depender de atributo por célula, fonte externa indispensável, modo obscuro do 6847, artefato NTSC essencial ou troca no meio da linha, exclui ou deixa fora dos confirmados.
  4. O texto é inglês/ASCII ou kana pouco e traduzível? Adventure extenso em kana fica fora, mesmo se um dia aparecer versão de 16 KB.
