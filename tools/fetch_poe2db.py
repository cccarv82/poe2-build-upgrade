"""Builds data/poe2db.json from poe2db.tw.

    python tools/fetch_poe2db.py [--refresh] [--pob-gems PATH]

Pages are cached in tools/cache/ (one request per second; --refresh fetches
them again). --pob-gems points to Path of Building's gem list as POEFixer's
BuildPlanner plugin ships it (Plugins/BuildPlanner/data/gems.json): it maps
the game's internal skill ids to gem names and lists the active gems whose own
pages are read. Output:
  gems     gem name -> tags            ("Spark": ["Spell", "Projectile", ...])
  skills   normalized skill id -> gem  ("sparkplayer": "Spark"), from
           BuildPlanner's PoB gem list when present
  bases    base type -> class, weapon damage / crit / attack speed, defences
  uniques  unique name -> base type
"""
import html
import json
import os
import re
import sys
import time
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
CACHE = os.path.join(HERE, "cache")
OUT = os.path.join(ROOT, "data", "poe2db.json")


def arg_value(name):
    if name in sys.argv:
        i = sys.argv.index(name)
        if i + 1 < len(sys.argv):
            return sys.argv[i + 1]
    return None


BP_GEMS = arg_value("--pob-gems") or ""

# poe2db page -> item class as the host's mod catalog spells it
CLASS_PAGES = {
    "Body_Armours": "Body Armours", "Helmets": "Helmets", "Gloves": "Gloves", "Boots": "Boots",
    "Belts": "Belts", "Amulets": "Amulets", "Rings": "Rings", "Bucklers": "Bucklers", "Targes": "Targes",
    "Crest_Shields": "Crest Shields", "Tower_Shields": "Tower Shields",
    "Foci": "Foci", "Quivers": "Quivers", "Wands": "Wands", "Sceptres": "Sceptres", "Staves": "Staves",
    "Bows": "Bows", "Crossbows": "Crossbows", "Quarterstaves": "Quarterstaves", "Spears": "Spears",
    "Flails": "Flails", "Daggers": "Daggers", "Claws": "Claws", "Talismans": "Talismans",
    "Two_Hand_Axes": "Two Hand Axes", "Two_Hand_Maces": "Two Hand Maces", "Two_Hand_Swords": "Two Hand Swords",
    "One_Hand_Axes": "One Hand Axes", "One_Hand_Maces": "One Hand Maces", "One_Hand_Swords": "One Hand Swords",
    "Traps": "Traps",
}


def fetch(page, refresh):
    os.makedirs(CACHE, exist_ok=True)
    path = os.path.join(CACHE, page + ".html")
    if not refresh and os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            return f.read()
    req = urllib.request.Request("https://poe2db.tw/us/" + page, headers={"User-Agent": "Mozilla/5.0 (BuildUpgrade data tool)"})
    with urllib.request.urlopen(req, timeout=60) as r:
        text = r.read().decode("utf-8", "replace")
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    time.sleep(1.0)
    return text


def text_of(fragment):
    t = re.sub(r"<[^>]+>", " ", fragment)
    return re.sub(r"\s+", " ", html.unescape(t)).strip()


def parse_gems(page):
    gems = {}
    rx = re.compile(r'<a class="gem_\w+"[^>]*href="/us/[^"]+">([^<]+)</a></div><div class="default">(.*?)</div>', re.S)
    for name, tags_html in rx.findall(page):
        name = html.unescape(name).strip()
        tags = [t.strip() for t in text_of(tags_html).split(",") if t.strip()]
        if not tags or "Support" in tags or name in gems:
            continue
        gems[name] = tags
    return gems


def num(s):
    try:
        return float(s)
    except ValueError:
        return 0.0


def parse_gem_page(page):
    """Tags of one gem's own page: its type line (Spell, Attack, Mark...) and its tag list."""
    tags = []
    if m := re.search(r'<div class="itemName typeLine">(.*?)</div>', page, re.S):
        tags += [t.strip() for t in text_of(m.group(1)).split(",") if t.strip()]
    if m := re.search(r'<div class="Stats">\s*<div class="property">(.*?)</div>', page, re.S):
        tags += [t.strip() for t in text_of(m.group(1)).split(",") if t.strip()]
    out = []
    for t in tags:
        if t not in out and len(t) < 30:
            out.append(t)
    return out


def parse_bases(page, item_class):
    bases = {}
    # Each base: <a class="whiteitem ..." href="X">Name</a><div> ...properties... up to the next card.
    for m in re.finditer(r'<a class="whiteitem[^"]*"[^>]*>([^<]+)</a>(.*?)(?=<div class="col"|</main>|$)', page, re.S):
        name = html.unescape(m.group(1)).strip()
        if name in bases:
            continue
        t = text_of(m.group(2))
        b = {"class": item_class}
        if mm := re.search(r"Physical Damage: (\d+)-(\d+)", t):
            b["pmin"], b["pmax"] = int(mm.group(1)), int(mm.group(2))
        for ele in ("Fire", "Cold", "Lightning", "Chaos"):
            if mm := re.search(ele + r" Damage: (\d+)-(\d+)", t):
                b[ele.lower()] = [int(mm.group(1)), int(mm.group(2))]
        if mm := re.search(r"Critical Hit Chance: ([\d.]+)%", t):
            b["crit"] = num(mm.group(1))
        if mm := re.search(r"Attacks per Second: ([\d.]+)", t):
            b["aps"] = num(mm.group(1))
        if mm := re.search(r"Armour : (\d+)", t) or re.search(r"Armour: (\d+)", t):
            b["ar"] = int(mm.group(1))
        if mm := re.search(r"Evasion Rating : (\d+)", t) or re.search(r"Evasion Rating: (\d+)", t):
            b["ev"] = int(mm.group(1))
        if mm := re.search(r"Energy Shield : (\d+)", t) or re.search(r"Energy Shield: (\d+)", t):
            b["es"] = int(mm.group(1))
        if mm := re.search(r"Block chance: (\d+)%", t, re.I):
            b["block"] = int(mm.group(1))
        if mm := re.search(r"Requires: Level (\d+)", t):
            b["lvl"] = int(mm.group(1))
        bases[name] = b
    return bases


def parse_uniques(page):
    out = {}
    for name, base in re.findall(r'<span class="uniqueName">([^<]+)</span> <span class="uniqueTypeLine">([^<]+)</span>', page):
        out.setdefault(html.unescape(name).strip(), html.unescape(base).strip())
    return out


def norm(s):
    return re.sub(r"[^a-z0-9]", "", s.lower())


def main():
    refresh = "--refresh" in sys.argv
    gems = parse_gems(fetch("Gems", refresh))
    bases, uniques = {}, {}
    for page, cls in CLASS_PAGES.items():
        p = fetch(page, refresh)
        for k, v in parse_bases(p, cls).items():
            bases.setdefault(k, v)
        uniques.update(parse_uniques(p))

    # Active gems the overview page leaves out: read their own pages.
    bp = []
    if BP_GEMS and os.path.exists(BP_GEMS):
        with open(BP_GEMS, encoding="utf-8") as f:
            bp = json.load(f).get("gems", [])
    elif BP_GEMS:
        print("warning: --pob-gems file not found:", BP_GEMS)
    for g in bp:
        name = g.get("name", "")
        if not name or g.get("support") or name in gems:
            continue
        try:
            tags = parse_gem_page(fetch(name.replace(" ", "_").replace("'", "%27"), refresh))
        except Exception as e:
            print("skip", name, e)
            continue
        if tags and "Support" not in tags:
            gems[name] = tags

    skills = {}
    for name in gems:
        skills[norm(name)] = name
    if bp:
        for g in bp:
                name = g.get("name", "")
                if name not in gems:
                    continue
                for key in (g.get("skill", ""), g.get("variant", "")):
                    if key:
                        skills.setdefault(norm(key), name)
                        if norm(key).endswith("player"):
                            skills.setdefault(norm(key)[:-6], name)

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    data = {"source": "https://poe2db.tw", "generated": time.strftime("%Y-%m-%d"),
            "gems": gems, "skills": skills, "bases": bases, "uniques": uniques}
    with open(OUT, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, separators=(",", ":"))
    weapons = sum(1 for b in bases.values() if "aps" in b)
    print(f"gems={len(gems)} skills={len(skills)} bases={len(bases)} (weapons={weapons}) uniques={len(uniques)} -> {OUT}")


if __name__ == "__main__":
    main()
