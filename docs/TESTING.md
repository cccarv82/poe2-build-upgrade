# Tester guide

Thanks for testing Build Upgrade! This page explains what to test and exactly how to send what you find. Everything goes through the plugin's **Tester** tab, so you never have to copy values by hand.

> Versão em português no final da página.

## Before you start

1. Install the [latest release](https://github.com/cccarv82/poe2-build-upgrade/releases) (see the README).
2. Start POEFixer, enable **Build Upgrade**, enter the game and open your inventory once.
3. Check the **My build** tab: does it describe your build (archetype, elements, skills)? If not, that is already a report.

## What to test

The Tester tab has a checklist; mark each row **Works** or **Problem** as you go. It is saved, so you can fill it over several sessions.

| Check | How |
|---|---|
| Equipped tab lists all my gear | Open **Equipped** after opening the inventory. Every worn item, none missing. |
| My build matches my build | **My build**: archetype, elements, defences, skills with tags. |
| Backpack verdicts make sense | Put a few items in the bag: obvious upgrades green, obvious junk red. |
| Overlay on the right cells | The coloured boxes sit exactly on the items. Try different resolutions / UI scales. |
| Hover panel | Hover a marked item: the comparison panel appears and is readable. |
| Stash tab | Open a stash tab with gear: its items get marked too. |
| Vendor window | Open a vendor's Buy or Sell window. |
| Weapon DPS (attack builds) | Hover a weapon: the panel shows its DPS and the worn weapon's DPS. |
| After changing area | Go through a waypoint, open the inventory: verdicts are right at once. |
| First open is fast | Right after starting POEFixer: no flash of wrong "upgrades". |
| Manual weights | Set a weight by hand in **Weights**: the verdicts change accordingly. |
| Other game language | If your client is not English: everything above still works. |

Builds we especially need: **attack builds** (bow, crossbow, spear, mace), **minion builds**, **hybrid life/ES builds**, and **non-English clients**.

## Sending a report

1. **Put the item in focus** (for item problems): hover it on the inventory overlay, or click it in **Results**. The Tester tab shows *Item in the report: …*.
2. Open **Tester** and fill in:
   - **Report type** — pick the closest one.
   - **Short title** — e.g. *Ring marked as upgrade but loses 40% resistance*.
   - **What happened** — steps to reproduce.
   - **What you expected** — and why ("my build is cold, so…").
3. Press **Report on GitHub**. The report is copied to your clipboard and the issue form opens in your browser.
4. Paste into the **Report** field (Ctrl+V), pick the same type, add a screenshot if useful, submit.

No GitHub account at hand? Press **Save to file** (or **Copy report**) and send the `.md` file from **Open reports folder** to the maintainer.

### What the report contains

Plugin and data versions, program and game language, screen size, your settings, the build profile and every weight, each worn item with its raw mods, the item in focus with its full scoring breakdown, the results list and the inventories in use.

It does **not** contain your character name, account name, memory addresses or anything outside the plugin's own data.

### Good reports

- One problem per report.
- Hover the exact item before generating the report.
- Do not edit the report: the raw values are what we debug with.
- A screenshot of the game's tooltip next to the plugin's hover panel is gold for verdict problems.

---

## Guia do tester (português)

1. Instale a última release, ative o plugin, entre no jogo e abra o inventário uma vez.
2. Na aba **Tester**, marque o checklist (**Funciona** / **Problema**) conforme testa — ele fica salvo.
3. Achou um problema com um item? **Passe o mouse em cima dele no overlay** (ou clique nele em **Resultados**) para ele entrar no relatório.
4. Preencha tipo, título, o que aconteceu e o que esperava, e aperte **Reportar no GitHub**: o relatório é copiado e o formulário abre no navegador. Cole no campo **Report** e envie.
5. Sem conta no GitHub? Use **Salvar em arquivo** e envie o `.md` da pasta de relatórios.

O relatório não contém nome de personagem, conta nem endereços de memória. Não edite o relatório: os valores brutos são o que usamos para corrigir.
