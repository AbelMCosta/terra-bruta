# Multiplayer local: estado (EM PAUSA desde 25/12/2026, retomar no fim)

Só existe esta nota. Não há código de rede escrito, nem em R nem no espelho, e nenhum texto foi acrescentado a `Data\lang`.

Marcas: **[lido]** visto no código; **[medido]** resultado de um comando; **[suposto]** ainda por provar.

## O que se quer
Um jogador cria a partida, um amigo na mesma rede encontra-a ou escreve o endereço e entra. O PC do anfitrião manda em tudo; o convidado envia comandos e pedidos. Os dois têm de ver o mesmo chão escavado. Só rede local. Testar 2 jogadores, sem impedir 4. Jogar sozinho tem de ficar igual e sem custo.

## Desenho escolhido

**Transporte próprio por UDP, em vez da rede do Unreal.** Uma só porta para descoberta e jogo; pacotes até 1200 bytes; um canal fiável e ordenado (reenvio, janela) e mensagens soltas para posições. Razões:
- O jogo não tem nada replicado e o convidado não teria GameMode, que é quem arranca a simulação [lido]. Com UDP próprio, o convidado abre o mesmo mapa pelo caminho normal e só muda de modo.
- Menos superfície para pacotes maus: nenhum nome de classe ou caminho vem da rede.
- A lógica fica em C++ puro (`Source\TerraCore\Net\`), testável com `test_core.ps1`.
- Preço: escrever a fiabilidade, e simular atraso e perda no nosso transporte (`PktLag`/`PktLoss` do motor não se aplicam).
- Alternativa verificada: o IpNetDriver do motor está disponível (OnlineSubsystemUtils ativo por omissão) e `UWorld::Listen` existe; limite de 512 mensagens fiáveis por canal, `MaxClientRate` 100000 [lido].

**Entrada.** Aperto de mão com desafio, código opcional, versão, resumo de `Data\game.json` e `Mods\*\game.json` (mensagem clara se diferirem). Só endereços privados.

**Terreno (o mais importante).**
- Quadrados de 8x8 células com resumo (hash) do conteúdo. O anfitrião relê os blocos cuja `soilVersion` mudou e envia os quadrados diferentes, primeiro os próximos dos jogadores.
- Colunas e compactação vão com os **bits exatos**, comprimidos, não arredondadas: só assim volume e hash coincidem.
- Ao entrar, o convidado gera o vale, envia os seus hashes e recebe só o que difere. O mesmo mecanismo serve para reentrar, corrigir desvios e depois de o anfitrião carregar um jogo.
- Relva, marcas e parte da compactação mudam sem `Changed()` nem `touched` [lido em `Compact`, `Shear`, `WearGrass`]: é preciso uma auditoria lenta de todos os blocos.
- O convidado não simula desabamentos nem torrões. Água e humidade correm nos dois lados, com correções por bloco.

**Grãos.** O anfitrião envia os grãos que se mexem (cerca de 11 bytes cada, 15 vezes/s) e avisa quais assentaram. O convidado só os desenha, com um `GrainField` próprio que nunca toca no terreno. É melhor que criá-los no convidado: os dois veem o mesmo monte e poupa-se o cálculo.

**Máquinas.** Simuladas só no anfitrião; no convidado são fantoches colocados a partir de estados enviados. Máquinas alheias: interpolação. A própria: estado extrapolado até ao presente, com as alavancas locais já aplicadas às juntas e correção suave. Simular a máquina a sério no convidado foi rejeitado: escavaria todos os frames o mesmo chão ainda não confirmado e contaria a carga em dobro.

**Pessoas.** Cada um simula a sua e envia-a; o anfitrião confere velocidade e alcance. A outra pessoa é um `ATerraCharacter` normal cujo `CharState` vem da rede, o que reaproveita toda a animação.

**Dinheiro, missões, loja, corrente, estacas, equipamento.** Partilhados. No convidado, as funções de `UTerraGameSubsystem` tornam-se pedidos. Só o anfitrião grava. Avisos vão como texto traduzível, com tamanho limitado e sem referências a tabelas.

**Árvores, rochas, arbustos.** Anfitrião manda; o convidado mantém só os corpos parados para colisão.

**Pausa.** `ATerraHUD::ShowTop` chama `SetGamePaused` [lido]: não pode acontecer com alguém ligado.

## Ganchos necessários
Nada foi aplicado. Reconfirmar cada um ao retomar, porque estes ficheiros estão a mudar.

| Ficheiro | Função | Gancho e razão |
|---|---|---|
| `TerraCore\Terrain\TerrainImpl.h` | `class Terrain` | `friend struct NetTerrain;` e `bool mirror = false;`: ler e escrever células exatas |
| `TerraCore\Terrain\TerrainCore.cpp` | `Terrain::Step` | com `mirror`, saltar `StepClods`, `Collapse` e grãos próprios |
| `TerraCore\Vehicle\VehicleSim.h` | `class Machine` | `friend struct NetVehicle;`: ler e repor o estado completo |
| `TerraBruta\TerraWorldSubsystem.{h,cpp}` | `Tick` | `TFunction<void(float)> Drive`, que substitui `Physics->Tick` se existir: rede antes e depois da simulação |
| `TerraBruta\Vehicles\TerraVehicleActor.{h,cpp}` | novo `SetRemoteDriver` | condutor sem `Controller`; `Enter` exige um |
| `TerraBruta\Character\TerraCharacter.{h,cpp}` | `TickOnFoot`, `TickSeated`, `TickCamera` | usar um `CharState` e um olhar vindos da rede; `TickSeated` usa a câmara do primeiro jogador para qualquer condutor |
| `TerraBruta\Terrain\TerraGrains.cpp` | `Start` | no convidado, usar o campo de grãos da rede |
| `TerraBruta\Physics\TerraPropsActor.{h,cpp}` | `OnSimulated`, `GatherAgents` | modo sem simulação no convidado; contar convidados como pessoas próximas; `friend` para a rede |
| `TerraBruta\Game\TerraMissions.cpp` | `TickMissions` | mota e salto só olham para o primeiro jogador: passar a qualquer condutor |
| `TerraBruta\Game\TerraGameMode.cpp`, `TerraGameSubsystem.*`, `TerraSave.cpp`, `TerraPlaceables.*` | arranque, pedidos, gravação, `Animate` | modo convidado |
| `TerraBruta\UI\TerraHUD.*`, `STerraMenu.*`, `Game\TerraUiShots.cpp` | `ShowTop`, páginas | não pausar; páginas Criar e Entrar |
| `TerraBruta\TerraBruta.Build.cs` | módulos | `Sockets`, `Networking` |

## Riscos
1. Débito ao empurrar terra com lâmina ou lagartas. Estimativa de 200 a 400 KB/s para terreno e outro tanto para grãos [suposto].
2. O vale gerado pode diferir em bits entre processadores. O envio por hash corrige sempre, mas a entrada demoraria mais [suposto; não se prova num só PC].
3. Conduzir com atraso alto: a extrapolação deve bastar em rede local [suposto]; medir a 60 e 150 ms.
4. Pergunta da firewall do Windows no PC do anfitrião e redes que bloqueiam difusão: só se vê com dois PCs. O campo de endereço é a alternativa.
5. Os ganchos tocam em ficheiros de quatro agentes.

## O que os outros agentes devem evitar
- Mudar colunas do terreno fora de `Terrain`, ou sem passar por `Refresh`/`Changed`/`MarkDirty`.
- Guardar estado importante de uma máquina fora de `Machine`, ou decidir algo da simulação no ator Unreal.
- Usar `GetFirstPlayerController()` ou `GetPawn()` para regras do jogo (para câmara e desenho está bem). Usar `Vehicle->Driver()`.
- Reordenar ou apagar entradas de `Trees`, `Bushes` e `Rocks` durante o jogo; acrescentar no fim está bem.
- Alterar dinheiro, missões ou equipamento fora de `UTerraGameSubsystem`.
- Dar trabalho real a `Animate`, a efeitos ou ao desenho dos grãos: no convidado só se desenha.
- Fazer a simulação depender de o jogo estar em pausa.

## Espelho `%TEMP%\terra\ue_net`
- Cópia de `ue_main` mais `Source`, `Data` e `Config` de R às 16:15 de 25/12/2026. Sem código de rede. `%TEMP%\terra\net_base` guarda `Source` e `Data` desse momento, para comparar.
- **Não se sabe se o espelho compila.** O pedido de compilação terminou bem em 164 s [medido], mas compilou e escreveu em `ue_main`, não em `ue_net`.
- Causa: copiei também `Intermediate`, e o `Makefile.bin` lá dentro tem caminhos absolutos para `ue_main` [medido].
- Efeito: entre as 16:15 e as 16:18 os binários e intermédios de `ue_main` foram refeitos a partir do código que já lá estava. Nenhum ficheiro de `ue_main\Source` foi alterado [medido]. Não foi verificado se esses binários correm.
- Antes de voltar a compilar aqui: apagar `ue_net\Intermediate` e `ue_net\Binaries`, compilar de raiz e confirmar no `build.log` que nenhum caminho diz `ue_main`.

## Próximos passos exatos
1. Refazer `ue_net` a partir de R como acima, sem `Intermediate` nem `Binaries`; compilação de base.
2. Voltar a ler os ficheiros dos ganchos e corrigir a tabela.
3. `TerraCore\Net\`: `NetPack.h` (leitura com limites), `NetLink` (canal fiável), `NetTerrain`, `NetVehicle`, `NetGrains`; `Tests\test_net.cpp` com perda, pacotes maus e igualdade exata do terreno.
4. `TerraBruta\Net\`: `UTerraNet` (GameInstanceSubsystem com soquete, sessão e descoberta); criar e entrar, duas pessoas a andar. Imagem dos dois lados.
5. Terreno e máquinas, depois grãos, árvores e rochas; números e imagens.
6. Dinheiro, missões, loja, menus, código, textos pt/en/fr/es e `check_lang.ps1`.
7. Cenário automático com dois processos em 127.0.0.1 a 0, 60 e 150 ms com 2 % de perda: escavar, carregar, sair, reentrar, anfitrião sair. Medir débito, entrada, correções e custo por frame; confirmar que sozinho nada mudou.
8. `docs\MULTIPLAYER.md`. Dois processos num PC não substituem um teste com dois PCs.
