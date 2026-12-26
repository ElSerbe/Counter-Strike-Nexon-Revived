"""Builds Metamod and AMX Mod X for Counter-Strike Nexon (see README.md).

  python -X utf8 build.py [--work <folder>] [target...]

Targets: fetch (their sources, at the commits below, with our patches), layout, metamod, core (amxmodx_mm.dll), modules or one of
them by its name, compiler, scripts, package, all (all of them, the default). Needs git, Visual Studio's C++ tools (x86) and nasm.
The sources and the output (<work>/out/addons) go to the work folder, otro/amxx unless told.
"""
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SOURCES = { # alliedmodders' repositories on GitHub, and the commit our patches are for
    "hlsdk": "a0edb7792a96998d349325bebab8ea41ec5cb239",
    "metamod-hl1": "18a10db686702e8ae9e0fcb5b5febf8881dc9c2d",
    "amxmodx": "b15db3841d5d2b68250a04f9e2d95eaa357765a7", # (with amtl inside)
}


def environment():
    """vcvars32's variables."""
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    vs = subprocess.run([str(vswhere), "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                         "-property", "installationPath"], capture_output=True, text=True, check=True).stdout.strip()
    out = subprocess.run(f'"{vs}\\VC\\Auxiliary\\Build\\vcvars32.bat" >nul && set', shell=True, capture_output=True, text=True, check=True).stdout
    return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)


class Build:
    def __init__(self, work):
        self.work = work
        self.hlsdk, self.meta, self.amxx = work / "hlsdk", work / "metamod-hl1" / "metamod", work / "amxmodx"
        self.obj, self.out = work / "obj", work / "out"
        self.env = environment()
        self.pool = concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 4))
        self.sdk = [self.hlsdk / d for d in ("common", "dlls", "engine", "game_shared", "public", "pm_shared")]
        third = self.amxx / "third_party"
        public = self.amxx / "public"
        self.common = [public, public / "sdk", public / "amtl", public / "amtl" / "amtl", public / "memtools", third, third / "hashing",
                       third / "zlib", third / "utf8rewind", self.meta, *self.sdk]
        self.defines = ["WIN32", "_WINDOWS", "NDEBUG", "_CRT_SECURE_NO_DEPRECATE", "_CRT_SECURE_NO_WARNINGS", "_CRT_NONSTDC_NO_DEPRECATE",
                        "_ITERATOR_DEBUG_LEVEL=0", "AMX_NOPROPLIST", "PAWN_CELL_SIZE=32", "AMXMODX_BUILD", "HAVE_STDINT_H"]

    def run(self, cmd, cwd):
        cmd = [shutil.which(str(cmd[0]), path=self.env.get("Path") or self.env.get("PATH")) or cmd[0], *cmd[1:]]
        r = subprocess.run([str(c) for c in cmd], cwd=str(cwd), env=self.env, capture_output=True, text=True, errors="replace")
        return r.returncode, r.stdout + r.stderr

    def compile(self, name, src, includes, defines, flags=()):
        src = Path(os.path.normpath(src))
        obj = self.obj / name / (src.parent.name + "_" + src.stem + ".obj")
        obj.parent.mkdir(parents=True, exist_ok=True)
        if src.suffix == ".asm":
            return obj, *self.run(["nasm", "-f", "win32", "-O0" if "jits" in src.name else "-O2", "-DWIN32", "-o", obj, src.name], src.parent)
        if src.suffix == ".rc":
            obj = obj.with_suffix(".res")
            return obj, *self.run(["rc", "/nologo", *["/d" + d for d in defines], *["/i" + str(i) for i in includes], "/fo", obj, src.name], src.parent)
        lang = [] if src.suffix == ".c" else ["/TP", "/EHsc", "/GR-", "/std:c++14"]
        rsp = obj.with_suffix(".rsp")
        rsp.write_text("\n".join(["/nologo /c /MT /O2 /Oy- /W3 /wd4996 /wd4005 /wd4244 /wd4267 /wd4018 /wd4577", *lang, *flags, *[f"/D{d}" for d in defines],
                                  *[f'/I"{i}"' for i in includes], f'/Fo"{obj}"', f'"{src}"']), encoding="mbcs")
        return obj, *self.run(["cl", f"@{rsp}"], src.parent)

    def link(self, name, objs, out, extra=(), kind="/DLL"):
        out.parent.mkdir(parents=True, exist_ok=True)
        rsp = self.obj / name / "link.rsp"
        rsp.write_text("\n".join(["/NOLOGO", kind, "/MACHINE:X86", "/OPT:REF", f'/MAP:"{self.obj / name / (name + ".map")}"', f'/OUT:"{out}"', f'/IMPLIB:"{self.obj / name / (name + ".lib")}"', *extra,
                                  *[f'"{o}"' for o in objs], "kernel32.lib user32.lib advapi32.lib shell32.lib ws2_32.lib legacy_stdio_definitions.lib"]), encoding="mbcs")
        return self.run(["link", f"@{rsp}"], self.work)

    def build(self, name, sources, out, includes=(), defines=(), extra=(), kind="/DLL", flags=(), base=None):
        includes = [*includes, *self.common]
        jobs = [self.pool.submit(self.compile, name, (base or self.work) / s, includes, [*self.defines, *defines], flags) for s in sources]
        objs, bad = [], []
        for j in jobs:
            obj, code, text = j.result()
            objs.append(obj)
            if code:
                bad.append(text)
        if bad:
            print(f"{name}: {len(bad)} files didn't compile")
            for b in bad[:6]:
                print("\n".join(line for line in b.splitlines() if "error" in line)[:900])
            return False
        code, text = self.link(name, objs, out, extra, kind)
        if code:
            print(f"{name}: didn't link\n{text[:2500]}")
            return False
        print(f"{name}: {out.name} {out.stat().st_size / 1024:.0f} KB")
        return True

    # ---------------------------------------------------------------- targets
    def fetch(self):
        self.work.mkdir(parents=True, exist_ok=True)
        for name, commit in SOURCES.items():
            folder = self.work / name
            if folder.exists():
                print(f"{name}: already there, left as it is")
                continue
            steps = [["git", "clone", "-q", "--filter=blob:none", "--no-checkout", f"https://github.com/alliedmodders/{name}.git", name],
                     ["git", "-C", name, "-c", "core.autocrlf=true", "checkout", "-q", commit],
                     ["git", "-C", name, "submodule", "-q", "update", "--init", "--recursive"],
                     ["git", "-C", name, "-c", "core.autocrlf=true", "apply", "--ignore-whitespace", HERE / "patches" / f"{name}.patch"]]
            for s in steps:
                code, text = self.run(s, self.work)
                if code:
                    print(f"{name}: {' '.join(str(x) for x in s[:6])}...: {text[:800]}")
                    return False
            print(f"{name}: {commit[:10]} with our patch")
        return True

    def modules(self):
        return all([self.module(m) for m in self.MODULES])

    def all(self):
        return all(getattr(self, t)() for t in ("fetch", "layout", "metamod", "core", "modules", "compiler", "scripts", "package"))

    def metamod(self):
        src = ["api_info", "commands_meta", "conf_meta", "dllapi", "engine_api", "engineinfo", "h_export", "linkplug", "log_meta", "meta_eiface",
               "metamod", "mhook", "mlist", "mplayer", "mplugin", "mqueue", "mreg", "mutil", "nx_bridge", "osdep", "reg_support", "sdk_util", "studioapi",
               "support_meta", "thread_logparse", "vdate"]
        return self.build("metamod", [f"{s}.cpp" for s in src], self.out / "addons/metamod/dlls/metamod.dll",
                          defines=["METAMOD_CORE", "_USRDLL", "METAMOD_EXPORTS", "OPT_TYPE=\\\"CSNZ\\\""], base=self.meta)


    # (not csx, the statistics: it's made for 32 weapons and for Counter-Strike 1.6's messages; nor geoip, which needs a
    # database of its own)
    MODULES = {"engine": "engine", "fakemeta": "fakemeta", "fun": "fun", "hamsandwich": "hamsandwich", "cstrike": "cstrike/cstrike",
               "nvault": "nvault", "json": "json", "regex": "regex", "sqlite": "sqlite", "sockets": "sockets"}

    def sources(self, folder, var="sources"):
        """the files an AMBuilder lists"""
        text = (folder / "AMBuilder").read_text(encoding="utf8")
        found = []
        for block in re.findall(r"\." + var + r"\s*\+?=\s*\[(.*?)\]", text, re.S):
            found += re.findall(r"^\s*'([^']+\.(?:cpp|c|cc|rc))'", block, re.M)
        return [f for f in found if "Posix" not in f]

    def static(self, name):
        """one of the libraries the core has inside; what it compiles to"""
        folder = self.amxx / "third_party" / name
        jobs = [self.pool.submit(self.compile, name, folder / s, [folder, *self.common], [*self.defines, "UTF8REWIND_STATIC"]) for s in self.sources(folder)]
        objs = []
        for j in jobs:
            obj, code, text = j.result()
            if code:
                print(f"{name}: {text[:1500]}")
                return None
            objs.append(obj)
        return objs

    def core(self):
        folder = self.amxx / "amxmodx"
        libs = [self.static(n) for n in ("zlib", "hashing", "utf8rewind")]
        if None in libs:
            return False
        asm = []
        for s in ("helpers-x86.asm", "natives-x86.asm", "amxexecn.asm", "amxjitsn.asm"):
            obj, code, text = self.compile("core", folder / s, [], [])
            if code:
                print(text[:1500])
                return False
            asm.append(f'"{obj}"')
        inside = [f'"{o}"' for lib in libs for o in lib]
        return self.build("core", [*[s for s in self.sources(folder) if not s.endswith(".rc")], "csnz.cpp"], self.out / "addons/amxmodx/dlls/amxmodx_mm.dll", [folder],
                          ["JIT", "ASM32", "UTF8REWIND_STATIC"], ["/EXPORT:GiveFnptrsToDll=_GiveFnptrsToDll@8,@1", "/SECTION:.data,RW", "/SAFESEH:NO", *asm, *inside], base=folder)

    def module(self, name):
        folder = self.amxx / "modules" / self.MODULES[name]
        includes, defines, extra = [folder, folder / "sdk"], [], []
        text = (folder / "AMBuilder").read_text(encoding="utf8")
        if "GiveFnptrsToDll" in text:
            extra += ["/EXPORT:GiveFnptrsToDll=_GiveFnptrsToDll@8,@1", "/SECTION:.data,RW"]
        if name == "json":
            includes.append(self.amxx / "third_party" / "parson")
        if name == "sqlite":
            includes += [folder / "sqlitepp", folder / "thread", self.amxx / "third_party" / "sqlite"]
            defines.append("SM_DEFAULT_THREADER")
        if name == "regex":
            defines.append("PCRE_STATIC")
            extra.append(f'"{folder / "lib_win" / "pcre.lib"}"')
        return self.build(name, [s for s in self.sources(folder) if not s.endswith(".rc")], self.out / f"addons/amxmodx/modules/{name}_amxx.dll", includes, defines, extra, base=folder)


    def layout(self):
        """every field the game describes is where the headers say (nothing is linked)"""
        obj, code, text = self.compile("layout", HERE / "layout.cpp", self.common, self.defines)
        print("layout: " + ("every field in its place" if not code else "\n".join(x for x in text.splitlines() if "error" in x)[:2000]))
        return not code

    def compiler(self):
        """amxxpc.exe and its library: turn a plugin's .sma into .amxx"""
        pc, xx = self.amxx / "compiler" / "libpc300", self.amxx / "compiler" / "amxxpc"
        out = self.out / "compiler"
        ok = self.build("amxxpc32", [s for s in self.sources(pc) if not s.endswith(".rc")], out / "amxxpc32.dll", [pc],
                        ["PAWNC_DLL", "NO_MAIN", "_GNU_SOURCE"], base=pc)
        zlib = self.static("zlib")
        return ok and bool(zlib) and self.build("amxxpc", [s for s in self.sources(xx) if not s.endswith(".rc")], out / "amxxpc.exe", [xx], ["AMX_ANSIONLY", "_MBCS"],
                                                [f'"{o}"' for o in zlib], kind="/SUBSYSTEM:CONSOLE", base=xx)


    def scripts(self):
        """the plugins, each compiled with the compiler just built"""
        out, inc = self.out / "compiler", self.amxx / "plugins" / "include"
        plugins = self.out / "addons/amxmodx/plugins"
        plugins.mkdir(parents=True, exist_ok=True)
        tries = self.out / "examples" # (the tutorial's: compiled only to know that they can be)
        tries.mkdir(parents=True, exist_ok=True)
        found = [*(self.amxx / "plugins").glob("*.sma"), *(HERE / "plugins").glob("*.sma"), *(HERE / "plugins" / "examples").glob("*.sma")]

        def one(sma):
            to = (tries if sma.parent.name == "examples" else plugins) / (sma.stem + ".amxx")
            code, text = self.run([out / "amxxpc.exe", sma, f"-i{inc}", f"-i{HERE / 'plugins' / 'include'}", f"-o{to}"], out)
            return sma.name, code or not to.exists(), text
        ok = True
        for name, bad, text in self.pool.map(one, found):
            if bad:
                ok = False
                print(f"{name}: " + "\n".join(x for x in text.splitlines() if "rror" in x)[:800])
        print(f"plugins: {len(found)} compiled" if ok else "plugins: some didn't compile")
        return ok

    def package(self):
        """out/ laid out as the game finds it: Bin/cstrike/addons/..."""
        amx = self.out / "addons" / "amxmodx"
        for d in ("configs", "data/lang", "logs", "scripting"):
            (amx / d).mkdir(parents=True, exist_ok=True)
        for f in (self.amxx / "configs").glob("*.*"):
            shutil.copyfile(f, amx / "configs" / f.name)
        for f in (self.amxx / "configs" / "cstrike").glob("*.*"): # (Counter-Strike's own versions)
            shutil.copyfile(f, amx / "configs" / f.name)
        for f in (self.amxx / "plugins" / "lang").glob("*.txt"):
            shutil.copyfile(f, amx / "data" / "lang" / f.name)
        shutil.rmtree(amx / "data" / "gamedata", ignore_errors=True)
        shutil.copytree(HERE / "gamedata", amx / "data" / "gamedata") # (not upstream's: those are for Counter-Strike 1.6)
        shutil.copytree(self.amxx / "plugins" / "include", amx / "scripting" / "include", dirs_exist_ok=True)
        shutil.copytree(HERE / "plugins" / "include", amx / "scripting" / "include", dirs_exist_ok=True)
        for f in (self.out / "compiler").glob("amxxpc*.*"):
            if f.suffix in (".exe", ".dll"):
                shutil.copyfile(f, amx / "scripting" / f.name)
        shutil.copytree(self.amxx / "public" / "licenses", amx / "licenses", dirs_exist_ok=True)
        shutil.copyfile(self.meta.parent / "GPL.txt", self.out / "addons" / "metamod" / "GPL.txt")
        shutil.copytree(HERE / "addons", self.out / "addons", dirs_exist_ok=True)
        for f in [*(HERE / "plugins").glob("*.sma"), *(HERE / "plugins" / "examples").glob("*.sma")]: # (ours, to learn from)
            shutil.copyfile(f, amx / "scripting" / f.name)
        # what the players get, with the compiler, for whoever writes a plugin
        files = sorted(f for f in (self.out / "addons").rglob("*") if f.is_file() and "logs" not in f.parts
                       and f.name not in ("csx_amxx.dll", "stats.ini", "miscstats.ini")) # (statistics: not adapted to this game)
        with zipfile.ZipFile(HERE / "amxx.zip", "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for f in files: # (always the same bytes for the same files)
                info = zipfile.ZipInfo(f.relative_to(self.out / "addons").as_posix(), (2026, 1, 1, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(info, f.read_bytes())
        print(f"package: amxx.zip, {len(files)} files, {(HERE / 'amxx.zip').stat().st_size / 1048576:.1f} MB")
        return True


def main():
    args = sys.argv[1:]
    work = ROOT / "otro" / "amxx"
    if "--work" in args:
        i = args.index("--work")
        work = Path(args[i + 1]).resolve()
        del args[i:i + 2]
    b = Build(work)
    ok = True
    for t in args or ["all"]:
        ok = (b.module(t) if t in b.MODULES else getattr(b, t)()) and ok
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
