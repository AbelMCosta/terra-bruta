# Revisão geral de 29/12/2026

Feita antes de mexer em mais alguma coisa, com as skills bug-triage, perf-profile, tech-debt, balance-check, ux-review, security-audit, test-evidence-review e release-checklist.

Gravidade: **S1** fecha o jogo ou perde dados, **S2** função importante com defeito, **S3** incomoda, **S4** aspeto.

## Ordem de prioridade

### 0. Prioridade pedida a 30/12: todas as máquinas em todos os terrenos

| # | O quê | Gravidade | O que se viu | O que fazer |
|---|---|---|---|---|
| 0 | As máquinas têm muitos erros conforme o terreno | S2 | Em jogo: patinam, atolam, a lâmina enterra-se | `Tests/test_machines.cpp`: cada máquina em 6 terrenos, 5 estados de humidade e 3 relevos; corrigir tudo o que falhar |

### 1. Não perder nada nem fechar sozinho

| # | O quê | Gravidade | O que se viu | O que fazer |
|---|---|---|---|---|
| 1 | O jogo que se joga, os jogos guardados e os conteúdos vivem numa pasta temporária | S1 | 272 dos 394 ficheiros de `Content` são mais novos do que a única cópia (25/12) | Passar o jogo para uma pasta normal, cópia nova, atalho atualizado |
| 2 | O jogo fechou com erro da placa gráfica após 20 minutos | S1 | "GPU Crash", falha de memória num cálculo da placa; causa por determinar | Registo detalhado da placa gráfica, sessão longa automática (soak-test), isolar o efeito |
| 3 | A gravação automática (5 em 5 minutos) usa o mesmo espaço que F5 | S2 | `TerraGameSubsystem.cpp:616`, `TerraPlayerController.cpp:182` | Espaço próprio para a automática |
| 4 | Uma mudança de formato inutiliza os jogos guardados, com mensagem errada | S2 | `TerraSave.cpp:159` recusa outra versão; a cópia `.bak` não é tentada se o conteúdo falhar mais à frente | Ler as versões anteriores, tentar a cópia, mensagem certa |

### 2. Física da escavação (o mais importante para quem joga)

| # | O quê | Gravidade | O que se viu | O que fazer |
|---|---|---|---|---|
| 5 | A terra salta e voa à frente da lâmina | S2 | `test_blade`: 23 falhas (superfície aos saltos 12, grãos depressa demais 10, alto demais 1) | Limitar a energia dada aos grãos; troca suave entre grão e chão |
| 6 | Quebras de fluidez ao enfiar a lâmina depressa | S2 | Visto em jogo; 50 a 55 imagens/s a 1440p, objetivo 60 | Medir com o computador livre e atacar o maior custo |
| 7 | Mota escorrega um pouco demais no molhado e cai em montes | S3 | `test_bike`: 26° com limite de 25°; `test_grain_vehicle`: 5 quedas em 128 | Afinar aderência; repetir após cada mudança no terreno |
| 8 | Lama despejada não faz um só monte | S3 | `test_grain_vehicle`: segundo monte de 0,25 m | Rever o assentar da lama |

### 3. Personagem (pedido antes da água)

| # | O quê | Gravidade | O que fazer |
|---|---|---|---|
| 9 | Porta aberta e corrimãos cruzam-se; o braço atravessa a porta na pá | S3 | Afastar os corrimãos ou mudar a dobradiça |
| 10 | Peito na T-shirt, cinta, colete em primeira pessoa, triângulos na manga | S3 | Refazer a roupa e fotografar |

### 4. Água e terra molhada

| # | O quê | Gravidade | O que se viu | O que fazer |
|---|---|---|---|---|
| 11 | A corrente não arranca terra | S2 | `test_water`: 7 falhas esperadas | Erosão, depósito, água barrenta, espuma, margens molhadas |

### 5. Perceber e gostar do jogo

| # | O quê | Gravidade | O que se viu | O que fazer |
|---|---|---|---|---|
| 12 | Quem começa não é ensinado | S2 | Só uma mensagem de boas-vindas; funções como nivelar ou estacas não foram descobertas | Guia de 5 passos num jogo novo, avança sozinho e esconde-se com N (escrito, por testar) |
| 13 | Missão da estrada | feito | Verificado no código a 29/12: já diz, em metros, o que falta calcar, nivelar, baixar ou secar | Confirmar em jogo |
| 14 | Dinheiro desequilibrado | S3 | Só o salto era injusto: paga 7 000 € e exigia um camião de 48 000 €. Preços do minério: não avaliado, falta tempo de jogo medido | Camião passa a ser emprestado (feito, por testar) |
| 15 | Quase só há som das máquinas | S3 | Sem passos, água, vento ou terra; um só volume | Sons próprios e volumes separados |
| 16 | As teclas não se podem mudar e falta o brilho da imagem | S3 | Definições revistas | Mudar teclas, brilho |

### 6. Aspeto

| # | O quê | Gravidade |
|---|---|---|
| 17 | Mota de motocross realista | S4 |
| 18 | Cabine do camião, tapete e bomba | S4 |
| 19 | Mapa final (só quando for pedido) | S4 |

### 7. Para outros jogarem e ajudarem

| # | O quê | Gravidade | O que fazer |
|---|---|---|---|
| 20 | Nunca se fez uma versão instalável | S2 | Empacotar e abrir num computador limpo |
| 21 | O guia de montagem não foi testado do zero | S3 | Seguir o guia numa pasta nova |
| 22 | Os testes não correm sozinhos quando alguém envia código | S3 | Testes automáticos no GitHub |
| 23 | Rede local | - | No fim, como combinado |

## Skills usadas em cada ponto (regra desde 29/12)

O desenvolvimento segue esta lista por ordem, com as skills de `.claude/skills`. Cada ponto passa por quatro passos: descrever o problema (`bug-report` ou `quick-design`), fazer, rever (`game-code-review`) e provar (`regression-suite`, `smoke-check`, `test-evidence-review`). O que não foi medido escreve-se como "não avaliado".

Todos os agentes, novos ou já existentes, podem usar qualquer uma destas skills. Quem os chama indica as que servem à tarefa.

| Pontos | Skills |
|---|---|
| 1 a 4, segurança do jogo | `soak-test`, `smoke-check`, `bug-report`, `save-systems`, `performance-optimization` |
| 5 a 8, física e fluidez | `physics-tuning`, `perf-profile`, `regression-suite`, `test-flakiness` |
| 9 e 10, personagem | `art-bible`, `asset-spec`, `asset-audit` |
| 11, água | `quick-design`, `architecture-decision`, `shader-programming`, `unreal-niagara` |
| 12 a 16, perceber o jogo | `ux-design`, `ux-review`, `balance-check`, `audio-design`, `input-systems`, `localize` |
| 17 a 19, aspeto | `asset-spec`, `asset-audit`, `level-design` |
| 20 a 23, lançamento | `unreal-packaging`, `release-checklist`, `onboard`, `test-setup`, `security-audit` |
| No fim de cada grupo | `bug-triage`, `tech-debt`, `scope-check`, `write-changelog` |

As restantes (conceito novo, combate, história, eventos, gestão de equipas) ficam para quando houver um ponto que as peça.
## O que está bem

- Sem falhas hoje: terreno a rolar, passagens, solos, zonas, física, personagem, processamento e volume.
- Jogo guardado com verificação de estragos, escrita segura e cópia anterior.
- 200 ficheiros e 46 mil linhas sem notas de trabalho esquecidas; 22 ficheiros acima de 500 linhas, nenhum urgente.
- Textos sem frases presas no código, em quatro línguas. Há comando de consola e tamanho da interface ajustável.

## O que não foi avaliado

- Fluidez medida hoje: não se correu o jogo, para não ocupar o computador.
- `test_terrain` e `test_vehicle` não foram repetidos hoje; passaram a 28/12.
- Segurança em rede: ainda não há rede.

## Estado em 29/12/2026, à noite

- **2 (fecho do jogo):** passo de luz em paralelo desligado; 21 minutos de teste sem fechos. Repetir com cada versão grande.
- **3 e 4 (jogos guardados):** feito. A gravação automática para o jogo 23 ms (antes 126 a 189): o terreno é copiado e o resto corre noutro processador.
- **5 (terra à frente da lâmina):** com o trabalho do Josh (ramo `fix/autosave-graos`), `test_blade` passa de 11 falhas para 1: o nivelamento automático já não trepa o monte nem capota, e a terra cai aos poucos. Num monte alto demais a máquina para e empurra: corta-se às fatias. Com a lâmina forçada para baixo já não se vira: inclina até cerca de 30 graus, medido em 18 ensaios com três partidas diferentes (`BLADE_SHIFT`; no máximo 33). `test_blade`, `test_water`, `tipfull` e `bikeheap` passam. Falha conhecida: com `BLADE_SHIFT=0.16`, terra vegetal e lâmina forçada, uma pedra solta junto às lagartas salta 11 cm num passo (limite 10); o chão não sobe. O cilindro e a mota também já avisam a terra de onde está o seu corpo (o teste `showered` despeja terra sobre as sete máquinas); o reboque já o fazia.
- **6 (fluidez):** reflexos a meia resolução. Com chuva e o buldózer: 16,4 a 18 ms; objetivo 16,7.
- **7 (mota):** escorrega 21 graus no pior caso (limite 25). Quedas em montes íngremes: 13 em 768 (antes 29); falta reduzir.
- **8 (lama):** um só monte; a verificação automática mede mal e vai ser corrigida.
- **9 (porta e corrimãos):** feito: a porta da cabina desliza para trás. Falta vê-la no cilindro e no camião.
- **10 (roupa):** feita nas dez pessoas; gola fechada por dentro e nuca sem abertura. Falta: dobra por baixo do cinto nos corpos largos; gola dos homens um pouco larga; colete ocupa muito da vista para baixo.
- **11 (água que escava):** física e aspeto no jogo: névoa e salpicos, espuma que segue a corrente, ondas, lago com cor de terra, marcas das lagartas sem quadrados. Falta: névoa parecida com fumo ao longe, reflexos em faixas no pântano, contornos escuros finos nas marcas; processador a 12 a 15 ms durante uma cheia. Movimento visto só em oito fotografias seguidas.
- **12 (primeiros passos):** feito; falta vê-lo jogado do início ao fim.
- **15 (sons):** no jogo; ninguém os ouviu ainda.
- **16 (mudar as teclas):** feito: 46 ações, aviso de tecla repetida, repor as de origem; brilho da imagem nas definições. O comando e as alavancas no rato não mudam.
- **17 (mota de motocross):** feito e no jogo: modelo novo, a roda da frente fica presa à forqueta (menos de 1 mm em toda a volta do guiador). Falta: piloto de pé, altura ao chão (27 cm em vez de 34), abrir um jogo antigo com mota.
- **21 (compilar de novo):** corrigido com `bUseUnity = false`.

## Estado em 30/12/2026

- **Pântano e tração:** lagartas, pá e camião assentam em mais comprimento no solo encharcado; a água à superfície já não conta duas vezes como humidade; a lama deixa passar a água entre covas (`Terrain::SeepMud`). A lâmina de ré já não corta, e com a alavanca largada mantém a altura. Teste novo: `Tests/test_ditch.cpp` (vala do pântano até à ribeira, bomba, terra molhada, empurrar).
- **Ensaio de máquinas:** `Tests/test_machines.cpp` (588 combinações, menos de 2 minutos em paralelo). Primeira passagem: 109 com falhas (mota 37, escavadora 56 a virar, cilindro 10, pá 3, camião 2, reboque 1). Corrigido em `ShearCurve` e nos motores da escavadora. Mais 3 falhas conhecidas: a mota em terra encharcada.
- **Ensaio de ferramentas:** `Tests/test_tools.cpp` (escavar, carregar, empurrar, rebocar carregado, transportar e bascular; 6 solos × 4 humidades, com e sem grãos). Corrigido: mudanças do bulldozer aos saltos entre 1.ª e 2.ª com a lâmina cheia, torres de terra à frente das lagartas da escavadora no modo sem grãos, e terra colada na caixa e no atrelado. Rolo (`roll`) e encosta de 8° (`up`, `down`, `side`) acrescentados. Corrigido com eles: marcha atrás curta (`LowReverse`), pneus grandes em terra solta (apoio mais longo e menos resistência ao rolar) e atrito da lama seca (27°). Mudar um valor em `SoilDefaults.cpp` obriga a regenerar o `DA_*` com `SOILS_RESET=1` em `Tools/Editor/build_soils.py`, senão o jogo fica com o valor antigo.
- **Bulldozer, por resolver:** com a lâmina muito enterrada em barro seco ainda quase para de frente (5 a 6 m em 12 s, contra 26 m de ré). Em 1 de 10 variações de `test_blade` 11 sobe às cegas um monte a 30 graus e tomba no topo.
- **Concha:** menos de 8 % da capacidade é uma crosta presa ao fundo; antes nivelava-se pelo mundo e deslizava ao inclinar.
- **Bomba de drenagem:** eram quatro caixas e a água aparecia a 25 m sem mangueira. Modelo novo em `TerraPlaceablePump.cpp`: flutua, tem mangueira que segue o terreno, jato na saída e corpo sólido. As teclas de rodar também funcionam depois de colocada (e nos tapetes). Teste: `-TerraPumpShots=<pasta>`.
- **Som da água:** cada bolha era um seno que subia de tom (até 46 % da potência num só tom). Agora são seis faixas de ruído por ouvido, cada uma a subir, descer e mudar de tom por si (`FBed::Babble`). `-TerraSoundTest` recusa água com mais de 28 % num só tom.
- **Volantes e joysticks:** `Input/TerraDevices` lê os aparelhos por DirectInput (os comandos Xbox ficam com o motor) e `Input/TerraWheel` diz o que cada eixo e botão faz. Um botão carrega na tecla da sua ação, por isso tudo o que ouve as teclas funciona com ele. Teste: `-TerraWheelTest=<pasta>`, com volante e joystick simulados. **Falta:** experimentar com um volante verdadeiro, sobretudo a força e os pedais.
- **Onda ao começar um jogo novo:** o terreno encharcado ao lado do estaleiro nascia cheio até à altura da borda, mas o aterro do estaleiro e a estrada cortam essa borda. A água (até 34 cm) saía no primeiro segundo. `TerrainGen.cpp` enche agora cada poça só até à saída mais baixa. Teste: `test_areas 4 x`. As gravações guardam a água toda e não mudam.
- **Pirâmides de barro:** reproduzidas em `test_heaps` (carregadora e camião a patinar em barro encharcado: 1,9 m). A causa era `Terrain::Press`: o barro espremido repartia-se por igual em volta da roda, mesmo sobre o que já estava alto. Agora só sobe até 0,6 m acima do fundo da roda: e no máximo 0,25 m acima do terreno à volta (`RimTop`), também para o que a roda arranca a patinar. Montes de 0,3 a 0,5 m em frente (limite 0,6); até 0,75 m a virar no mesmo sítio com as rodas enterradas, e aí param (limite 0,8).
- **Balde em chão firme:** a física tocava no solo a meio de cada chapa e a aresta ficava 9 cm enterrada. Agora toca na aresta de baixo (`PressBack`): 3 cm. O limite do teste voltou a 0,6.
- **Missão da estrada:** cada ponto conta de metade da compactação pedida até à totalidade; declive, piso desigual e água contam metade. Num jogo guardado real passou de 9 % para 68 % e sobe com cada passagem (`-TerraRoadReport=<jogo>`). A meta continua nos 95 %.
- **Buldózer:** 1235 Nm (antes 950). Com 1425 o nivelamento automático subia menos e o chão dava saltos. Nivelar meio metro de barro pede duas voltas: `test_passes` passou a dar duas, porque uma só deixa montes ao lado, também com o motor antigo.
- **Grãos espremidos:** a folga entre grãos somava velocidade de um para o outro. Nenhum contacto dá agora a um grão mais do que a ferramenta mais rápida e a queda desde o grão mais alto explicam (`kSpring` em `GrainSolve.cpp`). O chão também dava saltos de 11 a 13 cm: a lâmina enchia uma cova inteira num só passo. Agora enche no máximo 8,5 cm por passo (`GrainSim::Smear`); com 6 cm o buldózer inclinava 50 a 80 graus em barro com a lâmina forçada, com 8,5 cm no máximo 30.
- **Cilindro em terra encharcada:** `test_bog`, nunca parado. A terra encharcada continua a não calcar até 60 %: tem de secar, ser drenada ou coberta com brita.
- **Tubos de betão, lavadora e ecrãs dentro do vidro:** no jogo.
