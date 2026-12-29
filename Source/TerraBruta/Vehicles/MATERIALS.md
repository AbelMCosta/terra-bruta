# Materiais dos veiculos

Pasta: `/Game/Terra/Vehicles`. O C++ (`TerraVehicleActor.cpp`) carrega os materiais por estes nomes e cria uma instancia dinamica de cada um por maquina.
Se um faltar, usa `/Engine/BasicShapes/BasicShapeMaterial` com o vetor `Color` e escreve um aviso no log. As malhas sao ProceduralMeshComponent
(uso normal, sem Nanite; sem distance fields). Todas as faces tem tangentes. Convencao de normal map: DirectX.

## Direcao visual (decisao do utilizador)

Estilizado e bonito, nao fotografico: cores limpas e saturadas numa paleta quente comum, luz nas arestas, separacao nitida entre tinta, aco escuro, borracha e vidro.
Desgaste e sujidade em manchas grandes e legiveis (0,1 a 0,5 m), sobretudo na parte baixa e nas ferramentas. Dispensar riscos, poros e grao finos: onde esta tabela pede detalhe de 1 a 3 mm, basta uma variacao suave.

## Dados da malha (todos os materiais M_Veh*, menos Soil e Smoke)

| Canal | Significado |
|---|---|
| UV0 | metros: 1 unidade = 1 m em todas as pecas (textura de 0,5 m = UV x 2) |
| Cor R | desgaste de aresta, 0 no meio das faces, 1 nas arestas e chanfros |
| Cor G | sujidade: altura ao chao + cavidades, 0 limpo, 1 muito sujo |
| Cor B | oclusao ambiente, 1 aberto, 0 fechado: ligar a Ambient Occlusion e multiplicar um pouco a cor (0,6..1) |
| Cor A | valor aleatorio por peca (0..1): variar tom +-4 %, rugosidade +-0,05 e deslocar UV |

As cores de vertice sao lineares (dados, sem sRGB).

## Parametros

| Nome | Tipo | Gama | Onde | Significado |
|---|---|---|---|---|
| Paint | vetor (cor linear) | 0..1 | M_VehPaint | cor escolhida pelo jogador |
| Dirt | escalar | 0..1 | todos menos Soil e Smoke | terra seca acumulada enquanto trabalha |
| Wet | escalar | 0..1 | todos menos Smoke | chuva ou agua |
| Glow | escalar | 0..1 | M_VehLamp, M_VehBrakeLamp | luz acesa |

Mascara de terra pedida em todos: `saturate((Dirt * 1.6 - 1 + G * 1.2 + ruido(0,15 m e 0,02 m) * 0.5) * 3)`. Com Dirt = 0 deve restar so po fino nas cavidades.
Terra: cor linear (0,16 0,11 0,07), rugosidade 0,95, normal propria com grao de 2 a 10 mm. Com `Wet`, a terra escurece x0,45 e a rugosidade desce para 0,35.

## Materiais

| Material | Modo | Aspeto |
|---|---|---|
| M_VehPaint | opaco, Clear Coat opcional | tinta industrial: rugosidade 0,32 com casca de laranja de 3 mm, riscos finos, zonas baças queimadas pelo sol. Onde R > 0,55 + ruido a tinta falta: orla de primario cinzento de 2 mm e aco nu com ferrugem leve |
| M_VehAccent | opaco | tinta creme quente (0,72 0,66 0,54), rugosidade 0,4, mesmo desgaste e sujidade de M_VehPaint: tejadilhos, jantes e letras em relevo das marcas (malha, sem textura) |
| M_VehFrame | opaco | aco pintado de cinza-escuro (0,035), rugosidade 0,55, salpicos, ferrugem em pontos junto as arestas, oleo escuro nas cavidades (B baixo) |
| M_VehSteel | opaco, metal 1 | aco de desgaste: laminas, baldes, dentes, sapatas. Polido e riscado no sentido do U onde R e alto (rugosidade 0,22), oxidado castanho nas cavidades (rugosidade 0,75, metal 0,2) |
| M_VehRubber | opaco | preto-acinzentado (0,022), rugosidade 0,8, po claro nos sulcos, microfissuras; molhado: 0,25 |
| M_VehGlass | translucido, Surface ForwardShading | opacidade 0,18 com Fresnel, tom verde ligeiro, po nos cantos (G) e zona limpa do limpa-vidros se possivel; gotas com Wet |
| M_VehChrome | opaco, metal 1 | hastes dos cilindros: rugosidade 0,07, riscos muito finos ao longo de U, pelicula de oleo. Dirt limitado a 0,3: a haste limpa-se no vedante |
| M_VehInterior | opaco | plastico texturado (0,05) com grao de 1 mm, rugosidade 0,6; assento e comandos |
| M_VehLamp | opaco, emissivo | vidro claro com relevo prismatico de 8 mm; Glow 1 = emissao branca quente, cerca de 60 vezes a cor base |
| M_VehBrakeLamp | opaco, emissivo | plastico vermelho com relevo; Glow 1 = vermelho, cerca de 25 |
| M_VehSoil | opaco, duas faces | terra dentro do balde e da caixa. Cor RGB = cor do solo (linear), A = humidade 0..1 (escurece x0,5; rugosidade 0,95 -> 0,4). UV0 em metros. Grumos de 5 a 80 mm: normal forte e, se possivel, deslocamento por World Position Offset <= 2 cm |
| M_VehSmoke | translucido, unlit, duas faces | fumo do escape em cartoes. Cor RGB = tom, A = opacidade. UV0 0..1 em cada cartao: mascara redonda com ruido animado, Depth Fade 30 cm. Unico UV que nao esta em metros |

### Mota

A mota usa cinco materiais proprios em vez dos das maquinas (`UTerraVehicleMeshes::MotoMaterial`). Criam-se com `build_bike_materials.py`, nesta pasta, que reutiliza `Tools/Editor/build_vehicles.py`. Se um faltar, vale o da maquina e fica um aviso no log.

| Material | Lugar de | Aspeto |
|---|---|---|
| M_BikePlastic | Paint | plastico brilhante moldado: parametro `Paint`, verniz, riscos finos e pancadas esbranquicadas |
| M_BikeWhite | Accent | o mesmo em branco: fundos dos numeros, letras, protecoes do garfo |
| M_BikeAlloy | Frame | aluminio escovado: quadro, braco, mesas, aros |
| M_BikeCast | Steel | magnesio fundido escuro: carter e tampas, polido onde a bota toca; corrente |
| M_BikeAnodised | BrakeLamp | aluminio anodizado bronze: garfo, tampa do deposito, cremalheira |
Lama agarrada (pneus, guarda-lamas, caixa): secao de malha propria (ETerraMat::Mud) com M_VehSoil; a cor do vertice ja e a cor da lama, por isso tambem aparece com o material de recurso. Vidros laterais do camiao: duas folhas de M_VehGlass a 12 mm, para escurecer.

## Distancias

- Longe (> 40 m): manda a cor de `Paint`, a oclusao B e a diferenca entre tinta, borracha e aco. Desligar o ruido fino para nao cintilar.
- Medio (8 a 40 m): escorridos de lama na vertical, po nas superficies viradas para cima (normal Z), tinta gasta nas arestas.
- Perto (< 8 m): casca de laranja, riscos, grao da terra, ferrugem e gotas. Detalhe de 1 a 3 mm, com fade entre 6 e 10 m.

Orcamento: ate cerca de 350 instrucoes de pixel por material; os conjuntos de `/Game/Terra/Tex` podem ser reutilizados.

## Tinta por marca (valor inicial de "Paint", linear)
Pela ordem do codigo em TerraVeh::MakePaint; nenhuma imita a pintura de um fabricante real.
- cherry red: (0.34, 0.022, 0.022)
- petrol: (0.025, 0.24, 0.24)
- tangerine: (0.80, 0.20, 0.025)
- construction amber (camiao): (0.78, 0.38, 0.02)
- sky blue: (0.07, 0.22, 0.46)
- violet (mota): (0.105, 0.018, 0.30)
- forest green (reboque): (0.055, 0.17, 0.07)
