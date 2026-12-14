"""Zombie Evolution (mode 54, CSOGameRulesZombi5): writes tables/resource/zombi5/*_Dedi.csv, the five tables its rules load
when the map starts. Nexon kept them on its dedicated servers: no .nar has them, and the game closed while the map
loaded (issue #10: mp.dll+0x79ec59, address 4). The rules' loader (0x1079ec90) makes each table (g_CSO +0x1f0 vfunc
0x228) and loads it (table vfunc 0x4), hw.dll's .csv loader that botassist serves from botassist_tables (table
overrides); with no rows the virus level getter 0x1079ec50 reads [table + level * 8 + 4] from a null table.

- VirusFactorReq: the virus points each evolution level needs (level, value).
- ZombiVirusBonus: what each level gives a zombie (health, armor, knockback, speed, damage taken, double jump, reach...).
- HumanAbilityData / HumanAbilityProbData: the humans' abilities, their numbers and which ones are on.
- SpecialZombieProb: which zombie classes can come as the special zombie (column 2: 1 on; the loader 0x1079ef27 puts the
  rows with 0 in one set and the ones with 1 in another).

The rows are Nexon's, from JusicP/Launcher_CSNZ (GPL-3.0, https://github.com/JusicP/Launcher_CSNZ, DediCsv.h). Their
special zombies are Tyrant (Brutus), Arachne and Draugr (classes 18-20). They were off here at first (NO_CLASS), thought
missing; with them off an evolution gave a normal zombie (#187). The client has them: models/player/zombi_meatwall,
zombi_spider and zombi_deathknight (and _trans), their bombs and sounds, all precached by mp.dll (0x11438bf0), and
mp.dll has their own code (the spider's web 0x107f7500, the meatwall's egg 0x107f8cc0, the Draugr's shield and
charge sprites). mp.dll's G-key skill table 0x1093da60 has no entry for 18-20 (their skills are those other functions),
so they are on again (2026-12-14; untested in game: if an evolution closes the game, put 18-20 back in NO_CLASS).

Usage: python gen_zombie_evolution.py
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "tables", "resource", "zombi5")
NO_CLASS = set()  # zombie classes to keep off (Tyrant, Arachne, Draugr were: 18, 19, 20)

TABLES = {
    "HumanAbilityData_Dedi.csv": """\
ID,name,param1,param2,param3,param4,param5,param6,param7,param8,param9,param10,param11,param12,param13
0,Normal,12,70,6,30,,,,,,,,,
1,Speed,16,6,90,,,,,,,,,,
2,Heavy,,1000,,,,,,,,,,,
3,Voodoo,18,80,1,3,1,200,5,,,,,,
4,Stamper,16,500,500,3,1,100,5,1,,,,,
5,China,30,60,3,,,,,,,,,,
6,Revival,,60,3,,,,,,,,,,
7,Resident,,,7,2,2,950,500,0,,,,,
8,Pass,,10,1,,,,,,,,,,
9,Booster,,20,500,35,160,300,410,120,30.05,0.4,500,3,
10,Flying,25,15,,,,,,,,,,,
11,Aksha,0,250,22000,1.9,5500,0,24000,15,1200,1000,4,150,5
12,Psyco,13,80,3,0.4,120,7,300,,,,,,
13,Deimos,18,70,1600,0.7,50,4,,,,,,,
14,Deimos2,16,70,8,20,,,,,,,,,
15,Boomer,20,120,5,40,4000,2,1,,,,,,
16,Witch,18,255,255,6,10,30,400,4.5,100,,,,
""",
    "HumanAbilityProbData_Dedi.csv": """\
ID,name,"apply(0=off, 1=on)"
0,Normal,1
1,Speed,1
2,Heavy,1
3,Voodoo,1
4,Stamper,1
5,China,1
6,Revival,1
7,Resident,1
8,Pass,1
9,Booster,1
10,Flying,1
11,Aksha,1
12,Psyco,1
13,Deimos,1
14,Deimos2,1
15,Boomer,1
16,Witch,1
""",
    "SpecialZombieProb_Dedi.csv": """\
ID,name,"apply(0=off, 1=on)"
0,Normal,0
1,Speed,0
2,Heavy,0
3,Psyco,0
4,Voodoo,0
5,Deimos,0
6,Deimos2,0
7,Witch,0
8,Stamper,0
9,China,0
10,Boomer,0
11,Resident,0
12,Revival,0
13,Telleport,0
14,Booster,0
15,Pass,0
16,Flying,0
17,Aksha,0
18,Tyrant,1
19,Arachne,1
20,Draugr,1
""",
    "VirusFactorReq_Dedi.csv": """\
level,value
1,100
2,100
3,100
4,100
5,100
6,100
7,100
8,100
9,100
10,100
""",
    "ZombiVirusBonus_Dedi.csv": """\
level,health,armor,Knockback,VelocityModifier,DamageReduce,Doublejump,AttackDistance,EvolveType,SpeedAdd
0,0,0,0,0,0,0,0,0,0
1,1000,0,0,5,0,0,0,0,0
2,2000,200,5,0,0,0,0,0,10
3,2000,200,0,5,0,0,0,0,0
4,5000,600,5,0,10,1,15,1,20
5,1000,200,0,5,3,0,0,0,0
6,1000,300,10,0,3,0,0,0,0
7,1000,300,0,5,3,0,0,0,10
8,1000,500,10,0,0,0,0,0,0
9,1000,100,0,10,0,0,0,0,0
10,1000,100,10,0,0,0,0,0,0
""",
}


def special_zombies(text):
    lines = text.splitlines()
    out = [lines[0]]
    for line in lines[1:]:
        cells = line.split(",")
        if int(cells[0]) in NO_CLASS:
            cells[2] = "0"
        out.append(",".join(cells))
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for name, text in TABLES.items():
        if name == "SpecialZombieProb_Dedi.csv":
            text = special_zombies(text)
        path = os.path.join(OUT, name)
        with open(path, "w", newline="") as f:
            f.write(text)
        print(f"{path}: {len(text.splitlines()) - 1} rows")
