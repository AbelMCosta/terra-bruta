# Como ajudar

Obrigado pelo interesse. Podes escrever em português ou inglês. *You can write in Portuguese or English.*

## Por onde começar

1. Vê a lista de trabalho em `docs/LISTA_DO_TESTE.md` e a arquitetura em `docs/ARQUITETURA.md`.
2. Abre um *issue* a dizer em que queres mexer, para duas pessoas não fazerem o mesmo.
3. Faz um *fork*, trabalha num ramo teu e envia um *pull request* pequeno, com um só assunto.

Onde a ajuda faz mais falta:

- **Água:** a corrente ainda não arranca terra (`Tests/test_water.cpp` falha de propósito até isso existir).
- **Lâmina do buldózer:** `Tests/test_blade.cpp` tem falhas conhecidas.
- **Fluidez:** objetivo de 60 imagens por segundo a 1440p numa RTX 3060 Ti.
- **Modelos:** mota de motocross, cabine do camião, tapete e bomba.
- **Traduções:** revisão de inglês, francês e espanhol em `Data`.

## Testar a simulação (sem o Unreal)

Windows com o Visual Studio e as ferramentas de C++:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test terrain
```

Outros testes: `vehicle`, `grains`, `soil`, `areas`, `roller`, `bike`, `passes`, `character`, `water`, `blade`, `grain_vehicle`.

## Compilar o jogo

1. Instala o Unreal Engine 5.9 e o Visual Studio com C++ para jogos.
2. Põe o projeto numa pasta de caminho curto, por exemplo `C:\terra`. O Windows limita o tamanho dos caminhos.
3. Abre `TerraBruta.uproject` e aceita compilar.
4. Cria os materiais com os programas de `Tools/Editor`, por esta ordem: `tex_import`, `build_props`, `build_terrain`, `build_vehicles`, `build_character`, `build_soils`, `build_world`, `build_map`. O comando está no início de cada ficheiro.

Estes passos ainda não foram experimentados num computador limpo. Se algum falhar, abre um *issue* com a mensagem de erro.

## Regras

- A simulação fica em `TerraCore`, em metros e quilos, sem depender do Unreal.
- A massa de terra e de água nunca se cria nem se perde. Quem mexe na física junta um teste.
- Nada de marcas verdadeiras nem de arte, nomes, mapas ou textos de outros jogos.
- Só entram texturas, sons e modelos com licença que permita publicá-los; indica a origem em `Assets/FONTES.md`.
- Não envies conteúdo da Epic Games (MetaHuman, manequim, Fab).