"""Stage only the verified single-player Origins caption pack into a fresh directory."""

import argparse
from contextlib import closing
import hashlib
import json
from pathlib import Path
import shutil
import sqlite3
import subprocess

EXE = "BatmanOrigins.exe"
DIGEST = "1c373ed6edd3f5d42b097fcb2fc592811671b6f7d54b764b043b01e47871e5c2"
PACK = "batman-origins-subtitles"
BUILD = "steam-243683"
# Persisted integer settings shared with OriginsCaptions.cpp. Append new locales at the end.
LANGUAGES = ["auto", "pt-BR", "en", "fr", "it", "de", "es-ES", "es-419", "pl", "ru", "ja", "ko"]


def write_json(path: Path, value: dict) -> None:
    """Never overwrite a user configuration or an older profile."""
    with path.open("x", encoding="utf-8") as stream:
        json.dump(value, stream, indent=2)


def bind(folder: Path, channel: int) -> dict:
    """Route the copied subtitle argument to the adapter before the GFx wrapper reads it."""
    if channel == 1:
        location = "0x008D3588"
        original = "8B7424348D4C2410"
    elif channel == 2:
        location = "0x00908D48"
        original = "8B7424308D4C2410"
    else:
        raise ValueError("Unknown subtitle interface")
    # Both wrappers load their first argument into ESI then form a local copy at ESP+16.
    # Preserve the original EAX and restore the local destination after the C call.
    prefix = bytes.fromhex(original[:8] + " 50 6A") + bytes([channel]) + bytes.fromhex("56 B8")
    bridge = prefix + bytes.fromhex("00000000 FFD0 83C408 8BF0 58 8D4C2410 E900000000")
    name = "origins-subtitle-" + str(channel)
    asset = "assets/native/" + name + ".bin"
    with (folder / asset).open("xb") as stream:
        stream.write(bridge)
    return {
        "id": name, "module": EXE, "rva": location, "expectedBytes": original,
        "action": "inline-jump-to-pack-blob", "overwriteLength": 8, "resumeOffsetFromTarget": 8,
        "blob": {"assetPath": asset, "entryOffset": 0, "relocations": [
            {"offset": len(prefix), "encoding": "abs32", "source": {
                "kind": "module-export", "module": "HelenGameHook.dll", "export": "HelenOriginsSubtitle"}},
            {"offset": len(bridge) - 4, "encoding": "rel32", "source": {"kind": "hook-resume"}},
        ]},
    }


def resolve_profile(profile: Path) -> dict:
    """Resolve only reviewed controls for the English single-player HUD and keep all outcome diagnostics."""
    module = Path(__file__).resolve().parents[2] / "tools/GameAccessibility"
    invocation = ["node", str(module / "dist/cli.js"), "resolve", str(module / "examples/games/origins.json"),
                  str(profile), "--context", str(module / "examples/contexts/origins-v4.json")]
    completed = subprocess.run(invocation, check=True, stdout=subprocess.PIPE, encoding="utf-8")
    plan = json.loads(completed.stdout)
    choices = plan["settings"]
    expected = {"origins.captionLanguage", "origins.size", "origins.names", "origins.background"}
    if choices.get("origins.names") == 1:
        expected.add("origins.colors")
    if set(choices) != expected or not plan["ready"]:
        raise ValueError("Provide language, size, background, names and colors when names are enabled")
    if any(r["outcome"] != "met" for r in plan["results"].values() if "target" in r):
        raise ValueError("Expected exact Origins controls")
    return plan


def stage(binary: Path, database: Path, destination: Path, hud: str = "auto", language: str = "auto",
          profile: Path | None = None) -> None:
    """Validate both sides of the requested language pair before creating a new pack."""
    if hud not in LANGUAGES or language not in LANGUAGES:
        raise ValueError("Unknown Origins language")
    if hud == "auto" and language != "auto":
        raise ValueError("Specify --hud for translation from the game's native subtitles")
    if binary.name != EXE or hashlib.sha256(binary.read_bytes()).hexdigest() != DIGEST:
        raise ValueError("Expected the Steam Origins single-player executable from 243683")
    if profile and (hud != "auto" or language != "auto"):
        raise ValueError("Use --profile by itself or specify the legacy language options")
    plan = resolve_profile(profile) if profile else None
    pack_id = PACK if plan is None else PACK + "-v4"
    if plan is not None:
        hud = "en"
        language = LANGUAGES[plan["settings"]["origins.captionLanguage"]]
    with closing(sqlite3.connect(database.resolve().as_uri() + "?mode=ro", uri=True)) as db:
        if db.execute("SELECT title_id,build_id FROM game").fetchall() != [("batman-arkham-origins", BUILD)]:
            raise ValueError("Wrong game or build")
        locales = {"en", "pt-BR"} if hud == "auto" else {hud, language} - {"auto"}
        for locale in sorted(locales):
            if not db.execute("SELECT 1 FROM localized_cue WHERE locale=? AND start_ms IS NOT NULL "
                              "AND end_ms IS NULL LIMIT 1", (locale,)).fetchone():
                raise ValueError("No triggered lines for " + locale)
    destination.mkdir()
    config = {"origins.hudLanguage": LANGUAGES.index(hud), "origins.captionLanguage": LANGUAGES.index(language)}
    if plan is not None:
        write_json(destination / "plan.json", plan)
        config.update(plan["settings"])
        if config["origins.names"] == 0:
            config["origins.colors"] = 0
    home = destination / "helengamehook"
    (home / "config").mkdir(parents=True)
    pack = home / "packs" / pack_id
    folder = pack / "builds" / BUILD
    (folder / "assets/native").mkdir(parents=True)
    write_json(home / "config/packs.json", {"enabledPacksByExecutable": {EXE: [pack_id]}})
    write_json(pack / "pack.json", {
        "schemaVersion": 1, "id": pack_id, "name": "Batman Arkham Origins Subtitles",
        "targets": [{"gameId": "batman-arkham-origins", "executables": [EXE]}],
        "config": [{"key": k, "type": "int", "defaultValue": v} for k, v in config.items()], "builds": [BUILD],
    })
    write_json(folder / "build.json", {
        "id": BUILD, "executable": EXE, "match": {"fileSize": binary.stat().st_size, "sha256": DIGEST},
        "startupCommands": [], "enableD3d9TextureReplacementHooks": True,
    })
    write_json(folder / "hooks.json", {
        "runtimeSlots": [], "stateObservers": [], "hooks": [bind(folder, 1), bind(folder, 2)],
    })
    shutil.copyfile(database, folder / "captions.db")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("database", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--profile", type=Path, help="Portable v4 preferences for an English HUD")
    parser.add_argument("--hud", choices=LANGUAGES, default="auto", help="Language the game submits to its HUD")
    parser.add_argument("--language", choices=LANGUAGES, default="auto", help="Caption language, auto follows the HUD")
    options = parser.parse_args()
    stage(options.binary, options.database, options.destination, options.hud, options.language, options.profile)
