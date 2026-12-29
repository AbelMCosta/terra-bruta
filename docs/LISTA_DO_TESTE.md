# Lista do teste de 28/12/2026

O que apareceu ao jogar a build da meia-noite. Prioridade geral: a física da escavação.

**Decisão de quem joga (28/12):** o terreno do jogo completo comporta-se melhor do que o da área de teste volumétrica. A base é o terreno do jogo; o volumétrico fica guardado e parado.

**Ordem de trabalho em vigor: docs/REVISAO.md (29/12).**

## Encontrado ao jogar

- [ ] **Câmara só roda com um botão do rato carregado depois de "Novo jogo".** Causa: o modo de rato do menu fica ativo quando o nível recarrega. Correção escrita em `TerraPlayerController.cpp` (BeginPlay), por compilar e testar. Entretanto: Esc e voltar ao jogo.
- [ ] **Melhorar a câmara em primeira pessoa.** Pedido em jogo; falta saber o que incomoda mais. Já conhecido: ao olhar para baixo vê-se quase só o colete.
- [ ] **A mão do personagem mexe-se mal ("fica bugando").** Visto no buldózer, parado, em primeira pessoa (`imagens/teste_buldozer_maos.webp`): as duas mãos ficam no ar à frente do painel, em posição de agarrar um volante que não existe, e tapam os mostradores; as alavancas laterais ficam sem mãos. As mangas e as calças aparecem azuladas e muito claras. O ecrã da direita é só um desenho parado com barras brancas. Medir o desvio da mão ao comando em todas as máquinas, também em movimento.
- [ ] **Comandos da cabine em posição pouco realista para o personagem.** Rever volante, alavancas, pedais e banco pelo alcance real dos braços e das pernas, em todas as máquinas.
- [ ] **Falta um painel digital na cabine.** Ecrã ligado aos dados reais da máquina: inclinação e posição da máquina, posição da lança, do braço e do balde ou da lâmina, profundidade, carga, combustível e velocidade. Desenho próprio, sem marcas. (Leitura do pedido "painel digital com a tela e o posicionamento das máquinas"; confirmar se também quer um mapa com as outras máquinas.)
- [ ] **PRIORIDADE (física): o buldózer atira a areia ao ar em vez de a empurrar** (`imagens/teste_buldozer_areia.webp`; areia, 5 % de humidade, 0 km/h em 2.ª, 100 kN na lâmina). A areia devia rolar à frente da lâmina e escorrer para os lados. Medir a velocidade e a altura dos grãos junto à lâmina, com a máquina a andar, a patinar e parada; nenhum grão deve sair mais depressa do que a lâmina e o declive explicam. Conservar a massa.
- [ ] **PRIORIDADE (física e fluidez): ao empurrar muita terra, as partículas voam muito longe e as imagens por segundo caem muito.** Confirmado pelo utilizador em jogo. Os testes atuais só empurram pouca terra durante pouco tempo: criar um teste longo com a lâmina cheia (areia, terra e argila, pelo menos 60 s), medir a 1440p o tempo por imagem, o número de grãos ativos e o de grãos no ar, e ver se a queda vem dos grãos lançados que não voltam a assentar. Limite: 16,7 ms.
- [ ] **PRIORIDADE (física): ao empurrar um monte de barro, surge de repente uma pirâmide alta de "areia".** Hipóteses por verificar: (a) os grãos voltam a ser chão todos em poucas colunas (GrainExchange, MergeHeaps), sem respeitar a inclinação de repouso; (b) o material muda de barro para areia na troca; (c) o limite de grãos ativos obriga a despejar tudo de uma vez. Teste: empurrar barro com a lâmina cheia; nenhuma coluna pode subir mais do que o volume que lhe chega explica, a inclinação fica dentro da do material, e a massa conserva-se por material. Ver o jogo guardado (F5), se existir.
- [ ] **Areia no ar e no monte em flocos escuros.** O trabalho guardado dos grãos já melhora isto ao despejar; confirmar também ao empurrar.
- [ ] **Buldózer parado a 0 km/h com 100 kN na lâmina.** Verificar se é patinagem realista (peso, aderência na areia seca) ou bloqueio, e se as lagartas se enterram.
- [ ] **Nivelamento automático (pedido em jogo).** Já existe no buldózer com a tecla T, mas só segue a estrada das estacas e o jogador não o descobriu: mostrar no ecrã quando está ligado e a tecla. Falta o modo sem estacas. Objetivo: um botão liga e desliga; a lâmina sobe e desce sozinha para manter a cota e a inclinação escolhidas enquanto a máquina anda. Cota: a do gume no momento em que se liga, com ajuste fino para cima e para baixo; inclinação: plano por omissão, com declive opcional. Só comanda os cilindros reais, com a sua velocidade e força: não altera o terreno diretamente. Se a carga for demais, a lâmina alivia em vez de a máquina parar. Mexer na alavanca da lâmina devolve o controlo ao jogador. Mostrar cota alvo, diferença e estado no painel digital. Primeiro o buldózer; depois a carregadora com o balde. Teste: terreno ondulado, várias passagens, medir o desvio à cota e a conservação da massa. Fazer depois das correções da física da lâmina.
- [ ] **Estacas de nível (pedido em jogo).** Já existe a "Estaca de nivelamento" na loja (20 €, usada nas estradas das missões): partir dela e alargá-la, não criar outra. Objetivo: o jogador crava estacas no terreno e marca a cota em cada uma; duas dão uma linha com inclinação, três ou mais definem uma área. Entre elas vê-se a cota alvo e as zonas a cortar ou a encher. O nivelamento automático pode seguir essa cota. A estaca é um objeto físico: pode ser derrubada ou enterrada. A mecânica é inspirada no género; desenho, nomes e textos são nossos. Fazer junto com o nivelamento automático.
- [ ] **Som "pim, pim, pim" ao acelerar.** Causa provável: som das sapatas das lagartas em TerraVehicleSound.cpp (dois tons puros, 640 e 1728 Hz, um toque por sapata, ritmo igual à velocidade). Trocar por um som metálico grave e irregular, com ruído, mais baixo em terra mole e com variação entre toques; ouvir em todas as velocidades.
- [x] (na próxima build) **As sombras do sol saltam.** Causa: TerraEnvironment.cpp (Apply) só roda o sol em passos de 0,3 graus, um a cada 2,4 s (dia de 48 min), porque cada mudança de direção redesenha todas as sombras guardadas (cerca de 10 ms de GPU). Medir a 1440p as alternativas: rotação contínua com sombras distantes mais baratas, passos muito menores, ou dia mais longo. Aceitar só se as sombras se moverem sem saltos visíveis e o tempo por imagem ficar abaixo de 16,7 ms; confirmar com vídeo ou sequência de imagens.
- [ ] **À noite, os faróis do buldózer são fortes demais e o resto está escuro demais.** Rever intensidade, abertura, queda com a distância e exposição da câmara à noite, em todas as máquinas: o chão perto da máquina não pode ficar branco e tem de se ver a textura da terra. Fotografias de noite na cabine e por fora, antes e depois.
- [ ] **As animações do personagem não agradam (dito duas vezes).** Rever andar, correr, parar, rodar, saltar, entrar e sair das máquinas, com peso e sem pés a deslizar.
- [ ] **PRIORIDADE NA CABINE (repetido pelo utilizador):** painel em primeira pessoa com a elevação da pá e o estado da máquina, e mãos nos comandos verdadeiros.
- [ ] **PRIORIDADE (fluidez): o jogo fica muito lento sobretudo quando o buldózer enfia a lâmina depressa na terra.** Caso de teste próprio: entrada a toda a velocidade em terreno plano e num monte. Limites: média abaixo de 16,7 ms e nenhuma imagem acima de 33 ms a 1440p.
- [ ] **Máquina comprada difícil de encontrar.** Marca no ecrã com nome e distância: feita e fotografada; entra na próxima build.
- [ ] **Mapa atual é de testes.** Mapa final depois da física, das máquinas e do personagem.

## Já conhecido, por acabar

- [ ] Terra a cair do balde: último grupo de testes, fluidez a 1440p, fotografias finais.
- [ ] Paredes a pique que desabam: baixar o custo e ligar ao Unreal.
- [ ] Área de teste volumétrica: uma bola rápida pode atravessar o chão; correção por testar por completo.
- [ ] Máquinas podem sair do mapa.
- [ ] Jogo a 50-55 imagens por segundo a 1440p na noite do teste (também na build anterior): causa por confirmar.

## Referência do interior (28/12, 18:08)

Fotografia enviada pelo utilizador (cabine de escavadora noutro jogo): "assim deveria ser". Serve de guia para a disposição e a clareza; não copiar o desenho.

- [ ] Ecrã pequeno e ao alto, encostado ao montante direito, sem tapar a vista nem ficar cortado.
- [ ] Só três valores grandes: profundidade ou altura, distância à cota (com seta para cima ou para baixo) e alcance. O resto fica pequeno ou noutra página.
- [ ] Desenho simples da máquina com o terreno por baixo.
- [ ] Câmara mais recuada e aberta: vêem-se as duas mãos nos manípulos, as pernas inteiras e os pés, sem olhar para baixo.
- [ ] Escavadora: pés junto aos pedais, com as duas alavancas altas das lagartas à frente.
- [ ] Vista livre para o balde; consolas dos lados e chão da cabine com relevo.

## Missão Estrada de Transporte (28/12, por voz)

- [ ] O jogador não percebe porque não chega a 100 %: dizer no ecrã o que falha em cada troço (compactação, inclinação, largura desigual, água) e quantos metros, e pintar os troços maus. As cores das estacas só mostram a cota.
- [ ] Dizer na descrição que são precisos 60 % de compactação e o cilindro, e avisar que os extremos podem ficar até 25 m do jazigo e da britadeira.
- [ ] Provar com um teste que a missão se consegue acabar com as máquinas e o dinheiro disponíveis.

## Aspeto (28/12, por voz)

- [x] Britadeira muito feia, "parece um quadrado sem textura": modelo novo entregue (28/12, 20:50).
- [ ] Tapete e bomba com modelos a sério; pó da britadeira mais visível; lagartas a flutuar em encostas.

## Mapa (28/12, por voz)

- [ ] Não gostou do mapa: a estrada já feita e a área redonda no meio ficam estranhas. Tirar os círculos perfeitos e a estrada pronta; lugares com forma natural.
- Decisão (28/12): ainda não começar o mapa novo. Proposta guardada: quase sem estrada feita, estaleiro pequeno e irregular numa encosta, britadeira ao pé da pedreira, jazigo no alto, relevo em todo o lado; vista aérea para aprovar antes de construir; tentar que os jogos antigos continuem a abrir.

## Personagem (28/12, 20:15)

- [x] Andar, parar, rodar, saltar: entregue pelo agente; falta a verificação na build.
- [x] Subir para a máquina: um pé por degrau, mãos nos varões (28/12, buldózer e pá vistos).
- [ ] Subida, o que falta: a porta aberta e os corrimãos cruzam-se (na pá o braço da frente atravessa a porta para agarrar o corrimão; ao abrir, a porta passa pelo corrimão de trás no buldózer e na pá, a confirmar no cilindro): afastar os corrimãos da folha da porta ou mudar o lado da dobradiça; saltar a subida com tecla e vista da cabine por testar. Feito a 28/12: mãos no ar, braço na anca, pernas na lagarta, apoios do camião; as cinco máquinas vistas em imagens.
- [ ] Triângulos escuros na manga esquerda com o braço esticado.
- [ ] Peito dos homens na T-shirt, cinta dos pesados, colete visto na primeira pessoa. (Salto visto: 3,2 m/s, cerca de 0,5 m de altura, realista; não mudar.)
- [ ] Medir três vezes o custo por pessoa (0,69 para 1,45 ms numa só medição).

## Mota e mãos (28/12, por voz)

- [ ] Mota: modelo mais realista (pedido por voz, 28/12, 21:35). Tem de ser uma MOTOCROSS (dito por quem joga): alta, estreita, guarda-lamas dianteiro alto, placas de número, banco comprido e plano, muito curso de suspensão, pneu dianteiro grande e fino; proporções verdadeiras, sem marca real: quadro, motor com aletas e tampas, escape, forquilha com foles, amortecedor traseiro, corrente e cremalheira, raios, discos de travão, pneus de tacos, depósito e plásticos curvos, banco, guiador com manetes e cabos; condutor bem sentado, mãos nos punhos e pés nos poisa-pés. A física corrigida não muda.
- [x] Mota: vira, escorrega, balança; depois da água patina e não sobe. Corrigido (Tests\test_bike.cpp, 0 falhas), na build das 20:42.
- [x] A mão treme ao segurar o joystick: os dedos viravam em cada imagem; corrigido, medido na escavadora.
- [ ] Mota em montes de terra com grãos: o condutor ainda cai em alguns casos (test grain_vehicle).
- [x] Buldózer: cabine nova e varões dos dois lados da escada (28/12, 21:00; ainda não está em ue_main).
- [x] Cabines do cilindro e da pá carregadora (28/12); na pá, T mantém o ângulo do balde.
- [ ] Cabine do camião.
- [ ] Ver se as nuvens mostram pontos brancos durante o jogo (vistos numa fotografia).

## Água e terra molhada (28/12, objetivo dado por quem joga)

Referência: https://www.instagram.com/reel/Dhd0RMHNrFm/ (escavadora abre um canal num dique de terra). Igualar o comportamento, nunca copiar arte nem nomes.

**Ordem (28/12, 21:55, quem joga):** acabar primeiro os personagens, só depois a água.

- [x] Medido sem desenho (Tests\test_water.cpp, 7 falhas de propósito até haver erosão): a água passa pelo corte a cerca de 5 m/s, mas o corte fica igual (0,80 m fundo, 1,2 m largo) durante 60 s; nenhuma terra é levada. Com areia e cascalho o lado baixo não alaga, a água infiltra-se: ver se é razoável. Erro de água até 0,06 m3 a esclarecer. 0,13 ms por imagem.
- [ ] Plano da erosão: transporte de fundo (Meyer-Peter e Müller) com a tensão da corrente; limiar por solo e compactação; o fundo intacto do mapa fica protegido para os rios não se escavarem sozinhos; a terra passa para a célula a jusante, por isso a massa conserva-se; as margens caem pelo Collapse que já existe. O material M_Water já tem espuma por velocidade (FoamSpeed 1,6): ver como fica.
- [ ] Fotografar um canal aberto no jogo: antes, durante e depois.
- [ ] A água passa pelo corte, cai e enche o lado baixo até ao mesmo nível, sem criar nem perder volume.
- [ ] A corrente arranca terra solta, alarga o corte e deposita-a mais abaixo (não existe hoje; massa conservada por material).
- [ ] Água rápida ou em queda fica branca, com espuma à volta de pedras e margens; água parada fica escura e transparente, com ondas pequenas.
- [ ] Água castanha onde a terra cai ou é arrastada, a clarear com o tempo.
- [ ] Terra molhada escura e brilhante na margem, a secar devagar; balde a pingar ao sair da água; salpicos quando a terra cai na água.
- [ ] Terra despejada na água assenta em pedaços e pode voltar a tapar o canal.
- [ ] Dentro de 16,7 ms a 1440p, medido antes e depois.

## Estacas (28/12, 22:40, por escrito)

- [x] Uma estaca nova entra no caminho pelo sítio onde está (o que alonga menos a linha), não pela ordem; curva sem voltas nem covas quando há estacas perto e longe. Verificado no TERRA_SMOKE.
- [x] Verdadeira área (pedida por quem joga): 3 ou mais estacas a menos de 35 m umas das outras, sem estarem em fila, marcam o terreno entre elas e 3 m à volta; a ordem não conta. Estacas com inclinação lateral ficam só para estradas. TERRA_SMOKE verifica 24 ordens.
- [x] Porta da máquina: abre ao entrar e ao sair (peça com dobradiça nas cinco máquinas com cabine). Vista em imagens no buldózer e na escavadora; instalada no jogo a 28/12.
