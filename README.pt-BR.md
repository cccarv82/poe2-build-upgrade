<div align="center">

# Build Upgrade

**Saiba num relance se um item é upgrade para a *sua* build.**

Plugin do [POEFixer](https://github.com/POEFixer) para Path of Exile 2 que lê o seu personagem, entende o que a sua build valoriza e marca cada item da mochila, de uma aba do baú aberta ou de um vendedor como **upgrade** ou **downgrade** em relação ao que você está usando.

[English](README.md) · [Instalação](#instalação) · [Como funciona](#como-funciona) · [Teste com a gente](#teste-com-a-gente) · [Contribuir](CONTRIBUTING.md)

</div>

---

> [!WARNING]
> O POEFixer lê a memória do jogo. Ferramentas de terceiros que fazem isso violam os Termos de Uso da Grinding Gear Games e podem resultar em banimento da conta. Este projeto é um plugin dessa ferramenta e carrega o mesmo risco: **use por sua conta e risco**. Não é afiliado nem endossado pela Grinding Gear Games.

## Funcionalidades

- **Leitura da build totalmente automática**, sem importar nada: vida × escudo de energia, armadura/evasão/ES do equipamento, arquétipo (feitiço, ataque, lacaios, à distância) pela arma **e** pelas tags reais das habilidades da barra, e os elementos de dano pelas habilidades e pelo que o equipamento já acumula.
- **Cada atributo com peso para a sua build**: cerca de 50 grupos (resistências, +níveis de habilidade, velocidade de conjuração, crítico, lacaios…) com pesos automáticos de 0 a 10, todos ajustáveis.
- **Pontuação justa**: cada mod é medido contra o melhor valor que o jogo permite naquele tipo de item (máximo do tier 1).
- **DPS real das armas e defesa real das armaduras**, comparados com a melhor base da classe.
- **Comparações inteligentes**: anel contra o seu pior anel, arma de duas mãos contra arma + mão secundária, aljava só com arco.
- **Alerta de resistência**: itens que fariam você perder muita resistência elemental recebem um `!`.
- **Overlay na tela**: verde (upgrade), azul (slot vazio), vermelho (downgrade), com a porcentagem e um painel de comparação ao passar o mouse.
- **Mochila, abas do baú e vendedores** são analisados.
- **Feito para testers**: a aba Tester gera um relatório completo, sem dados pessoais, no formato que o rastreador de issues espera.

## Instalação

1. Baixe `BuildUpgrade-<versão>.zip` da [última release](https://github.com/cccarv82/poe2-build-upgrade/releases).
2. Feche o POEFixer.
3. Extraia o zip na pasta do POEFixer, ficando assim:
   ```text
   <POEFixer>\Plugins\BuildUpgrade\BuildUpgrade.dll
   <POEFixer>\Plugins\BuildUpgrade\lang\*.json
   <POEFixer>\Plugins\BuildUpgrade\data\poe2db.json
   ```
4. Abra o POEFixer, vá em **Plugins → Build Upgrade** e marque **Enabled**.
5. No jogo, abra o inventário. Na primeira vez, espere um ou dois segundos para ele ler cada slot de equipamento.

## Como funciona

O plugin lê o estado do personagem, transforma isso em pesos por grupo de atributo, mede cada mod contra o melhor valor possível no catálogo de mods do POEFixer e nos dados gerados a partir do [poe2db.tw](https://poe2db.tw), e compara a pontuação de cada item com a do item equipado no mesmo slot. Detalhes em [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) e [docs/SCORING.md](docs/SCORING.md).

### Limitações conhecidas

- **Runas e soul cores não entram na conta**, nem nos itens equipados nem nos candidatos: o SDK não lê sockets. A comparação é item contra item, sem runas dos dois lados.
- Os pesos são uma heurística, não uma simulação completa do PoB: use a aba **Pesos** se a sua build valoriza algo fora do comum.
- As bases são procuradas pelo nome em inglês; com o jogo em outro idioma, vale o nome usado pelo POEFixer para preços.

## Teste com a gente

Abra a aba **Tester**, descreva o que viu, marque o checklist e aperte **Reportar no GitHub**: o relatório completo vai para a área de transferência e o formulário certo abre no navegador. O guia do tester está em [docs/TESTING.md](docs/TESTING.md). O relatório **não contém** nome de personagem, conta nem endereços de memória.

## Compilar

```powershell
git clone --recurse-submodules https://github.com/cccarv82/poe2-build-upgrade.git
cd poe2-build-upgrade
.\build.ps1 -Install "C:\caminho\do\POEFixer"
```

Requer Visual Studio 2022 (ou mais novo) com **Desenvolvimento para desktop com C++** e Python 3.

## Licença

[MIT](LICENSE) © 2026 Carlos Carvalho. Path of Exile é marca registrada da Grinding Gear Games; este projeto é não oficial.
