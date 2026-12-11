#!/usr/bin/env python3
"""Friendly names for the people in data/peds.txt (PureKerosene, 2026-12-10).

The game's model names read like a_m_x_aa_tweaker_mixed_low_00. This writes a readable name into each line's
fourth field (name=...), which is what the menu shows everywhere a ped's model is named (Peds lists, Current
Model, NPC Inspector, ESP labels). Lines that already have a name= (the animals) are left alone.

  a_m_x_aa_tweaker_mixed_low_00              -> Tweaker (Man)
  a_m_m_aa_bigshot_nightlife_mixed_high_01   -> Big Shot (Man, Nightlife) 2
  s_f_x_aa_banktellerlow_00                  -> Bank Teller (Woman)
  g_m_m_cmp_chop_grd_00                      -> Chop Shop Guard (Man)
  cs_abe_gonzales                            -> Abe Gonzales
  ie_atmcr_f_00                              -> Mission Woman (ATMCR)

usage: python3 tools/gen_ped_names.py [--write]     (without --write: prints a sample)
needs: pip install wordsegment
"""
import re
import sys

import wordsegment

wordsegment.load()

PATH = "data/peds.txt"

# Names and brands the segmenter can't know, matched inside a word before it is split (longest first).
FRAGMENTS = {
    "genpop": "local", "nine1nine": "919", "cellerica": "Cellerica", "burgershot": "Burger Shot", "pollodiablo": "Pollo Diablo",
    "ammunation": "Ammu-Nation", "fleeca": "Fleeca", "sprunk": "Sprunk", "rydeme": "RydeMe", "hankswaffles": "Hank's Waffles",
    "frankswaffles": "Frank's Waffles", "peewees": "Pee Wee's", "chaceys": "Chacey's", "alderneyjoes": "Alderney Joe's",
    "milkking": "Milk King", "tacobomb": "Taco Bomb", "homeslice": "Homeslice", "crosstowncutz": "Crosstown Cutz",
    "kurtsbarber": "Kurt's Barber", "pearlhouse": "Pearl House", "sarasunisex": "Sara's Unisex", "salonparez": "Salon Parez",
    "salonperez": "Salon Perez", "salonbelle": "Salon Belle", "barnaclebeauties": "Barnacle Beauties", "thevault": "The Vault",
    "racewayambrosia": "Ambrosia Raceway", "griffithranch": "Griffith Ranch", "daltonisland": "Dalton Island",
    "gabrielwexler": "Gabriel Wexler", "lplsecurity": "LPL Security", "emt": "EMT", "dj": "DJ", "rv": "RV", "swat": "SWAT",
    "highvis": "Hi-Vis", "hiphop": "Hip-Hop", "bigshot": "Big Shot", "sugardaddy": "Sugar Daddy", "sugarbaby": "Sugar Baby",
    "hypebeast": "Hypebeast", "newager": "New Ager", "househusbands": "House Husband", "internationalbros": "International Bro",
    "scooterbros": "Scooter Bro", "swampfolk": "Swamp Folk", "gladesmen": "Glades Man", "flushers": "Flusher", "cooks": "Cook",
    "partyredneck": "Party Redneck", "snowbird": "Snowbird", "towners": "Towner", "patriots": "Patriot", "daywear": "Daywear",
    "activewear": "Activewear", "skatewear": "Skatewear", "streetwear": "Streetwear", "beachwear": "Beachwear",
    "beachpop": "Beach", "boatpop": "Boater", "mudpark": "Mud Park", "motocross": "Motocross", "carwash": "Car Wash",
    "ccart": "Contraband", "chop": "Chop Shop", "cmush": "Mushroom Lab", "drgkp": "Drug House", "ectsy": "Ecstasy Lab",
    "grlab": "Grow Lab", "indwg": "Weed Grow", "narbr": "Narco Boat", "wpnex": "Weapons Deal", "ldr": "Leader",
    "grd": "Guard", "ltf": "Lieutenant", "exotc": "Exotic", "gasme": "Gas Me", "zookeeper": "Zookeeper", "frontdesk": "Front Desk",
    "unstable": "Unstable", "tactical": "Tactical", "thrift": "Thrift", "oceanarium": "Oceanarium", "fastfood": "Fast Food",
    "marbles": "Marbles", "dispatch": "Dispatch", "housekeeper": "Housekeeper", "caretaker": "Caretaker",
    "twerk": "Twerk", "yhotel": "Hotel", "glam": "Glam", "protestors": "Protester",
}
GANGS = {
    "cashcity": "Cash City", "fap": "FAP", "finalchapter": "Final Chapter", "guardia": "Guardia", "kingfishers": "Kingfishers",
    "koltandassoc": "Kolt & Associates", "m7mara": "M7 Mara", "polillanegra": "Polilla Negra", "san4san": "San 4 San",
    "cmp": "", "coa": "", "fro": "", "mafia": "Mafia", "cartel": "Cartel",
}
STYLES = {"casual": "Casual", "swim": "Swimwear", "nightlife": "Nightlife", "formal": "Formal", "sport": "Sport", "sports": "Sport",
          "nude": "Nude", "beach": "Beach", "party": "Party", "work": "Work", "winter": "Winter"}
MISSION = {"ie", "m", "cmp", "csc", "ex", "cti", "sws", "com", "css", "fro", "ci", "ag", "mp", "u", "ig"}
SMALL = {"and", "of", "the", "a", "on", "in", "at", "to"}
FIX = {"Gen Mech": "Mechanic", "Gen Mechanic": "Mechanic", "Gen Shopkeeper": "Shopkeeper", "Local Local": "Local"}


def words(token):
    """A run-together word, split into title-cased words: 'bartendergeneralsexy' -> 'Bartender General Sexy'."""
    out = []
    rest = token
    while rest:
        hits = [(rest.find(k), -len(k), k) for k in FRAGMENTS if rest.find(k) >= 0]
        if not hits:
            out += split_plain(rest)
            break
        i, _, k = min(hits)  # the earliest known fragment (the longest when two start together)
        if i:
            out += split_plain(rest[:i])
        out.append(FRAGMENTS[k])
        rest = rest[i + len(k):]
    s = " ".join(w if any(c.isupper() for c in w) or w.isdigit() else w.capitalize() for w in out if w)
    s = re.sub(r"\b(\w+) \1\b", r"\1", s)
    s = re.sub(r" (Low|Mid|High)$", "", s)  # the game's price tiers (bank teller low / mid / high): not part of who they are
    return FIX.get(s, s)


def split_plain(t):
    if not t:
        return []
    if t.isdigit():
        return [t]
    return [w if w not in SMALL else w for w in wordsegment.segment(t)]


def person(g, age):
    who = {"m": "Man", "f": "Woman"}.get(g, "Person")
    if age == "y":
        return "Young " + who
    if age == "o":
        return "Older " + who
    return who


def variant(n):
    return "" if n in ("", "00") or not n.isdigit() else " %d" % (int(n) + 1)


def friendly(name):
    p = name.split("_")
    last = p[-1] if p[-1].isdigit() and len(p[-1]) == 2 else ""
    core = p[:-1] if last else p
    pre = p[0]
    if pre in ("a", "s") and len(core) >= 5 and core[1] in "mfx" and core[2] in "ymox":
        role = words(core[4])
        extra = [STYLES[w] for w in core[5:] if w in STYLES and STYLES[w].lower() not in role.lower()]
        tail = person(core[1], core[2]) + (", " + extra[0] if extra else "")
        return "%s (%s)%s" % (role, tail, variant(last))
    if pre in ("a", "s") and len(core) == 4 and core[1] in "mfx" and core[2] in "ymox":  # a_f_o_beach_00, s_f_m_dirtycops_00
        return "%s (%s)%s" % (words(core[3]), person(core[1], core[2]), variant(last))
    if pre == "g" and len(core) >= 4 and core[1] in "mfx":
        parts = core[3:]
        gang = GANGS.get(parts[0], words(parts[0]))
        rest = " ".join(words(x) for x in parts[1:])
        title = " ".join(x for x in (gang, rest) if x) or "Gang Member"
        if not rest:
            title += " Member"
        return "%s (%s)%s" % (title, person(core[1], ""), variant(last))
    if pre == "player":
        return "Protagonist"
    if pre == "cs":  # story characters: their names, as written (not split further)
        return " ".join(w.capitalize() for w in p[1:])
    if pre == "shops":
        g = {"m": "Man", "f": "Woman"}.get(p[1], "")
        rest = " ".join(w.capitalize() for w in p[2:] if w not in ("m", "f"))
        return rest + (" (%s)" % g if g else "")
    m = re.match(r"ag_(\w+)_player(\d+)_([mf])$", "_".join(core))
    if m:  # the alternate protagonist kits
        return "Player %d (%s, %s)%s" % (int(m.group(2)), person(m.group(3), ""), m.group(1).upper(), variant(last))
    if pre in MISSION or any(x in ("m", "f") for x in core[1:]):  # mission and scene extras: their code, to tell them apart
        g = next((x for x in reversed(core[1:]) if x in ("m", "f")), "")
        code = " ".join(x.upper() for x in core[1:] if x not in ("m", "f"))
        return "Mission %s (%s)%s" % (person(g, "") if g else "Character", code, variant(last))
    return None


def main():
    write = "--write" in sys.argv
    text = open(PATH, encoding="utf-8", newline="").read()
    eol = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(eol)
    out, shown = [], 0
    for l in lines:
        if not l or l.startswith("#") or "|" not in l:
            out.append(l)
            continue
        f = l.split("|")
        while len(f) < 4:
            f.append("")
        if "name=" in f[3] or f[0].startswith("Animals"):
            out.append(l)
            continue
        n = friendly(f[1].strip())
        if not n:
            out.append(l)
            continue
        f[3] = "name=" + n
        out.append("|".join(f))
        if not write and shown < 80 and (shown % 1 == 0):
            print("%-55s %s" % (f[1], n))
            shown += 1
    if write:
        open(PATH, "w", encoding="utf-8", newline="").write(eol.join(out))
        print("written")


if __name__ == "__main__":
    main()
