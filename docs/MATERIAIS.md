# Motor de materiais

Simula os materiais da mineração e da terraplanagem. Fica em `Source/TerraCore/Soil` (C++ sem Unreal) e é configurado por Data Assets em `/Game/Terra/Soils`.

## Os oito materiais

| Material | No motor |
|---|---|
| Terra seca | Terra com pouca humidade |
| Terra húmida | A mesma terra, a partir da humidade `WetFrom` |
| Terra compactada | A mesma terra, a partir da compactação `PackedFrom` |
| Argila, areia, cascalho, lama | Um material cada |
| Rocha fragmentada | `Rubble`, o que resulta de partir rocha |

A terra é um só material com três estados. A chuva, a secagem e os rolos levam-na de um estado ao outro sem trocar de material, e por isso a massa conserva-se.
A rocha inteira, o carvão e os três minérios usam as mesmas propriedades.

## Configurar

`DA_Soils` lista os materiais, os limites dos estados e as regras gerais. Cada material tem o seu asset (`DA_Earth`, `DA_Sand`, `DA_Clay`, `DA_Rubble`...), com os valores por grupos: densidade e volume, resistência ao cisalhamento, ângulo de repouso, humidade, compactação, resistência à penetração, rodas, quebra e montes.

- Os valores são lidos quando o mundo é criado. Uma alteração vale no próximo jogo iniciado.
- Um valor impossível (densidade negativa, um material em falta) é recusado: o registo diz a razão e ficam os valores de origem.
- `Tools/Editor/build_soils.py` cria os assets que faltam e não altera os que foram editados. Com `SOILS_RESET=1` repõe os valores de origem.
- Os valores de origem estão todos em `SoilDefaults.cpp`.

## Fórmulas

- Resistência ao cisalhamento = coesão + pressão x tan(atrito interno). A coesão e o atrito dependem da humidade e da compactação.
- Resistência à penetração = (Nc x coesão + Nq x peso x profundidade) x (1 + K x compactação²) + esmagamento.
- Compactação = 1 - exp(-pressão / `PackPressure`), menor com o material saturado.
- Volume: do intacto ao solto multiplica por `Swell`; com compactação total, por `Shrink`. A massa não muda.

`EvaluateSoil` (em `SoilModel.h`) dá a resposta de um material num estado, para o terreno por colunas, para o volumétrico e para as máquinas.

## Testes

- `Tools\test_core.ps1 -Test soil -Dirs Terrain,Physics`: cada material quanto a massa, volume, repouso, compactação, resistência e água; também camadas, mistura e a borda do mapa.
- `TerraBruta.Soil.Assets`, no Unreal: os assets existem, são válidos, chegam à simulação e recusam valores impossíveis.

## Limites

- A conservação é aproximada: contas em precisão simples. Os testes admitem uma diferença pequena.
- O teste de sulcos em terra muito molhada usa a média de três humidades (0,88, 0,90 e 0,92), porque 2 % de água mudam o resultado tanto como a margem do teste.
- Mudar os valores não altera as camadas de um mapa já guardado.