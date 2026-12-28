# Usar um MetaHuman no Terra Bruta (opcional)

O jogo funciona sem isto: tem uma personagem própria, gerada por código. Se existir um MetaHuman em
`Content/MetaHumans`, passa a ser usado para o corpo e a cara.

> Estes passos ainda não foram experimentados neste projeto. Os nomes dos menus podem diferir um
> pouco na tua versão do Unreal 5.9.

## Passos

1. Abre o projeto no editor. Em **Edit > Plugins**, ativa **MetaHuman Creator** e **MetaHuman SDK**
   (estão incluídos no motor, em `Engine\Plugins\MetaHuman`). Reinicia o editor.
   Se o editor pedir os dados do MetaHuman Creator, instala-os no Epic Games Launcher
   (Biblioteca > motor 5.9 > Opções).
2. No Content Browser, cria a pasta `Content/MetaHumans`.
3. Botão direito > **MetaHuman > MetaHuman Character**. Dá-lhe um nome, por exemplo `Ana`.
4. Abre-o e define a cara, o corpo, o cabelo, a barba e a roupa.
5. Cria o rig completo e descarrega as texturas (pede sessão na tua conta Epic).
6. Em **Assembly**, escolhe o pipeline otimizado (**UE Optimized**) e a pasta `/Game/MetaHumans`.
   Tem de ficar `Content/MetaHumans/Ana/BP_Ana.uasset` (pasta e Blueprint com o mesmo nome).
7. Para ter dois tipos de corpo, cria um segundo MetaHuman. Por ordem alfabética, o primeiro é o
   "Tipo A" e o segundo o "Tipo B".
8. Em **Project Settings > Packaging > Additional Asset Directories to Cook**, adiciona
   `MetaHumans`. Sem isto a versão empacotada não os inclui.
9. Mantém ativos os plugins que o Blueprint usar (por exemplo, o dos grooms, **Groom / HairStrands**).

Para voltar à personagem própria, escreve `terra.MetaHuman 0` na consola e muda qualquer opção de
forma no editor de personagem (ou recomeça o jogo).

## O que o editor de personagem altera num MetaHuman

| Opção | Efeito |
|---|---|
| Tipo de corpo | escolhe o primeiro ou o segundo MetaHuman |
| Altura, Constituição | escala o MetaHuman |
| Cabelo | só mostra ou esconde (os estilos vêm do MetaHuman); escondido com capacete |
| Cor do cabelo | tenta ajustar a melanina do material do groom (pode não ter efeito) |
| Barba | só mostra ou esconde |
| Capacete e cor, Óculos | peças próprias do jogo colocadas na cabeça (podem precisar de ajuste) |
| Tom de pele, Cor dos olhos, Roupa, Calças, Luvas e cores | **sem efeito**: define-os no MetaHuman Creator |

Para teres todas as opções do editor a funcionar, usa a personagem própria do jogo.
