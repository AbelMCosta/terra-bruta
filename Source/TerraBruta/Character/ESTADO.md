# Estado do agente de personagem (LOD + rosto)

- [x] LOD (3 niveis, grupos por material), taxa de skinning por distancia: compila no motor.
- [x] Rosto estilizado novo (TerraHumanShape.cpp), build_character.py atualizado. MATERIALS.md atualizado.
- [x] "Antes" medido (build editor, 1440p): pessoa 3.7-7.3 ms/frame, sempre. Fotos: %TEMP%\terra\char_shots\before
- [ ] Rondas de capturas (r1, r2, r3) e medidas "depois".

Ferramentas (scratchpad da sessao): charshots\chara.ps1 (-Build -Mats -Shots -Tag x), ZCharShots.cpp; espelho %TEMP%\terra\ue_chara.- [x] r1, r2: LOD medido (terceira pessoa 1.0-1.35 ms, vale 0.02 ms). Rosto novo visto no motor. Fotos em char_shots\r1, r2.
- [ ] r3 (bainhas, bone, cabelo), folha final, teste core, relatorio.
- [x] r3-r5: bainha do colete limpa (LOD nao junta superficies diferentes), normais nas bordas. r6 = aba do bone; depois folha final, teste core, relatorio.
- [x] Concluido: folha final %TEMP%\terra\char_shots\final_personagem.jpg; teste core 0 falhas. Fraco ainda: aba do bone, mechas do cabelo feminino, rostos M/F parecidos.

## Segunda revisao (coordenador): 1 bone/capacete, 2 cabelo, 3 rostos M/F, 4 pele clara/marcas, 5 LOD em movimento
- [x] s1/s2: capacete e bone em cascas fechadas, cabelo longo em camadas, rostos M/F distintos, sem marcas, nivel medio com o rosto identico ao de perto. Sequencia de camara 1-20 m feita.
- [ ] s3: ajustes finais (queixada, boca feminina, vertices do nivel medio), folha final, teste core.
- [x] s3/s4 concluido: folhas %TEMP%\terra\char_shots\final2_*.jpg; terceira pessoa ~0.9 ms; teste core 0 falhas.

## Ultima passagem (coordenador): labios femininos, covinha na tempora, mancha no pescoco, sobrancelhas M, cabelo sob o capacete, bordas no nivel medio
- [x] t1/t2: labios, tempora, pescoco, sobrancelhas, cabelo sob capacete; palpebras novas limpas em 0/25/50/75/100.
- [ ] t3: linha na base do pescoco, folhas finais, teste core.
- [x] t4: tudo visto; custo subiu (nivel medio 32-48k, 1,8 ms) por preservar bordas demais. t5: reduzir.
- [x] t7: bordas do tronco com celula fina (nivel medio 23-30k, 0,9 ms). Folhas final3_*.jpg. Personagem concluido por agora.

## Personagem nova (base MetaHuman offline), 2026-12-25
- [x] corpo e cabeca base (homem/mulher) gerados offline pelo editor; medidas dentro do alvo (scripts no scratchpad mh\).
- [x] pele pintada na UV, olhos, pestanas, sobrancelhas, cabelo em cartoes (TerraHeadHair.*). Folha: char_shots\mh6\faces_new.jpg.
- [ ] 20:20 retomado: defeitos mh6 (brilho vermelho, fenda na gola, linha do cabelo, patilha, iris/expressao, diferenciar homem/mulher); depois corpo, barba, cabelos, roupa, integracao.
  - 21:10 correcoes mh6 gravadas (mats.py, base.py, paint.ps1, TerraHeadHair.cpp, ZMhShots.cpp); ronda unica em scratchpad mh\round.ps1 -Tag mh8 -Faces (BelowNormal). Falta ver as imagens. Tempos por medir: custo do cabelo/personagem (PC ocupado).
  - [x] rosto: folha char_shots\mh9\faces.jpg enviada (brilho vermelho e fenda resolvidos). Falta: pontos na linha do cabelo do homem, franja reta, cabelo longo chapado, sorriso leve.
  - [ ] agora: corpo inteiro, barba/cabelos, roupa, integracao. Cabelo com 40k/71k triangulos: reduzir antes de integrar.

## 2026-12-26 - Core Data do MetaHuman
- Tools/Editor/human: mats.py, people.py (6 pessoas de presets, pele sintetizada offline, cabelos/barbas/sobrancelhas em cards), cloth.py. Gera em /Game/Terra/Character/Human.
- TerraHumanPerson.cpp: o jogo usa essas pessoas (sem plugins); fundo de estudio no preview.
- Falta: fotos das 4 pessoas; roupa (golas/colete lisos, ombros, calcas, botas), capacete nas fotos, escolha de rosto no editor (precisa campo Face em TerraTypes), custo e tamanho.
- [x] 10 pessoas (5 por sexo), um corpo por sexo, campo Face (editor, 4 linguas, gravacao), capacete/bone/motocross/oculos gerados da forma de cada cabeca (gear.py), own.py tira toda a dependencia do plugin. Fotos: %TEMP%\terra\char_shots\p9. 233 MB.
- Gerar (editor completo, plugins MetaHumanCharacter e GeometryScripting): mats.py, people.py, cloth.py, own.py por esta ordem, com a pasta /Game/Terra/Character/Human vazia. people+cloth+own andam sempre juntos.
- Fraco ainda: motocross e botas simples, vincos nos joelhos parecem joelheiras, bone parece capacete sem crista, homem ainda largo, sem LODs nas malhas, tamanho acima de 150-200 MB.
- Medido (1440p, terceira pessoa, mostrada menos escondida): +0.52 ms de frame, +0.56 ms GPU; CPU do componente 0.38 ms. Folhas finais: %TEMP%\terra\char_shots\p9\corpos.jpg, cabecas.jpg, seat_bike.png. Nao testado: primeira pessoa e cabine fechada.

## 2026-12-27 - corpos, botas, pele (concluido)
- [x] Corpo medio a partir do personagem neutro (homem) e da Ada (mulher); magro/medio/pesado ({M,F}_Worker0..2) pelo controlo Constituicao; cada rosto traz a sua constituicao.
- [x] Botas de trabalho com sola e salto, pe rigido; calcas retas; colete cai a direito; bone e capacete motocross novos.
- [x] Pele igual a amostra escolhida em todos os rostos; preview com luz de retrato, mais proximo, foco na cabeca; corrigido o cabelo que ficava meio dentro da cabeca no preview.
- [x] Corte do pescoco (ombros das cabecas furavam a camisa); LODs 3 niveis; texturas de pele em JPEG. 240 MB (meta de 200 nao atingida).
- [x] test_character 0 falhas; check_lang 0 problemas; fotos 1a pessoa, cabine fechada e mota com o guiador todo virado: %TEMP%\terra\char_shots\final4.
- Content\Terra\Character fica no espelho %TEMP%\terra\ue_chara (o projeto partilhado nao tem Content).
- Fica por fazer: expressao mais amigavel (sobrancelhas), tamanho < 200 MB (cabecas 105 MB, grooms 50 MB, atlas 28 MB).

## Movimento capturado a pe (2026-12-28)
- [ ] TerraHumanMocap.* toca os clipes de manequim do motor (Tools\Editor\human\mocap_bake.py gera TerraHumanMocapData.inl); pes presos no mundo, terreno, entrar/sair da maquina, olhos em 1a pessoa. No espelho %TEMP%\terra\ue_chara; ainda nao aplicado na arvore partilhada. Harness de tiras: scratchpad charshots\ZMhStrip.cpp + mh\strip.ps1; tiras em %TEMP%\terra\char_shots\s8.
- Divisao com o agente de veiculos: este faz a pose a pe e a transicao; ele faz a pose sentada, maos nos comandos e camara da cabine.
- [x] 28/12 noite: APLICADO na arvore partilhada (TerraCharacter.h/.cpp, TerraHumanAnim.h, TerraHumanComponent.h/.cpp, TerraHumanPerson.cpp, TerraMetaHuman.cpp, TerraHumanMocap*, uma linha de TerraTypes.h). Pontos 1-5 e 6, 7 feitos; character 0 falhas, smoke PASS. Tiras: %TEMP%\terra\char_shots\s20 (entrega_1a4.jpg), corpos: s19\body.jpg. Os assets novos (calcas mais finas, materiais) estao so no Content do espelho %TEMP%\terra\ue_chara\Content\Terra\Character.
  - Falta: maos nos varoes do buldozer (o unico varao esta a 92 cm da escada, pedido ao agente de veiculos); salto 0,53 m (kJumpSpeed em TerraCore); peito dos homens em T-shirt marcado demais; cintura dos pesados faz refego; entrar/sair so visto no buldozer; saltar tecla nao testado.
  - Harness: scratchpad charshots\ZMhStrip.cpp + mh\strip.ps1 / cost.ps1 / smoke.ps1 (nunca deixar ZMhStrip.cpp na arvore).
- [x] (anterior) tiras antigo/novo prontas (%TEMP%\terra\char_shots\s10\*.jpg), escorregamento novo: andar/correr/parar <= 0.22 cm, rodar 4.24 cm no pior; teste character 0 falhas. Entregue para revisao do coordenador ANTES de aplicar. Falta: aplicar (fundir, nao copiar por cima: TerraHumanAnim.h, TerraCharacter.*, TerraHumanComponent.*, TerraMetaHuman.cpp; bases em scratchpad base\), smoke test, custo por pessoa, coxas/roupa/pele, 1a pessoa.

## Subir e descer da maquina (2026-12-28)
- Um membro de cada vez: um pe por degrau, alternado; o corpo sobe por cima do pe de apoio; depois a mao desse lado muda de sitio no corrimao. Descer e o mesmo ao contrario. 2,8 s em cada sentido nas maquinas com degraus; as outras ficam como antes (0,9 s).
- Causa do "flutuar": PlantMetaFeet repunha as pernas por cima de HoldControls (pes juntos e direitos).
- Verificado: fita no dozer e na carregadora; test_character 0 falhas; SMOKE, VEHCAB e VEHHOLD (dozer) PASS.
- Fraco: escavadora e rolo sem fita; a porta nao abre (o corpo atravessa-a ao entrar); uma mao fica solta quando nao ha corrimao ao alcance; salto da tecla para saltar a animacao nao testado.
## Roupa e porta (2026-12-29)
- Peito dos homens liso e a camisola cai a direito (reshape + hang em cloth.py); entre as pernas as calcas nao passam a frente das coxas; prega do cotovelo mais larga (sem triangulos).
- Primeira pessoa: o colete ve-se de frente, com fecho e faixas; a gola sobe mais.
- A porta das cabines (dozer, carregadora, cilindro, camiao) agora corre para tras 75 cm e nao atravessa os corrimaos (TerraPartsWide.cpp).
- Os Worker*, materiais e o resto de Content\Terra\Character\Human tem de ser copiados para a copia de jogo (227 ficheiros).
- Fraco: cinto/prega nos homens pesados ainda se nota; visto de cima em 1a pessoa ve-se o buraco da gola; porta nao fotografada no cilindro nem no camiao.
- Gola fechada com uma tampa de pano (close_neck em cloth.py): deixa de se ver o interior do tronco ao olhar para baixo.

- 29/12, colarinho: a pele do pescoco desce por baixo da gola a toda a volta (M_Human_Skin recorta os ombros da cabeca por uma abertura NeckF/NeckS/NeckB que o cloth.py mede e grava em MI_*_Skin); a gola alarga ate 2 cm (homem) e o colete termina abaixo dela. Por resolver: F4 com um setor curto 0.7 cm (numerico, nao visto nas fotos); 1 ponto do colete fora da gola nos homens.

## Corpo e roupa (2026-12-30)
- Relevo do tecido nos materiais (RELIEF em cloth.py): dobras, costuras, bolsos, fecho; as articulacoes vem de DressPerson (JSh, JEl, JKn, JFt).
- Buraco debaixo do queixo: a regra que corta os ombros da cabeca (mats.py, M_Human_Skin; kept em cloth.py) deixa agora a pele da frente. Visto nas 10 caras.
- Manga cosida a camisa (sew), colete e camisa sem amolgados (relax), camisa da mulher solta.
- Bainha da manga curta direita: cada ponto fica onde foi cortado ao longo do braco, fora da pele, e a dobra de dentro segue-o. Cinto sem dentes (rim 0.35). Primeira pessoa vista: bem.
- Salto (TerraHumanMocap.cpp, "jump, fall, land"): balanco 0,24 s com os bracos atras, bicos dos pes, joelhos ao subir, pernas a procurar o chao, rececao; a correr, passada aberta (Leap, Lead). Atencao: FMath::SmoothStep com os limites trocados da 1 onde devia dar 0; era isso que punha a pose de queda na subida.
- Para refazer so os corpos: exportar M1_FullBody e F1_FullBody, cloth.py, own.py.
