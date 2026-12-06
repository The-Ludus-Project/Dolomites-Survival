"""Copy the authored trail and move its spare obstruction onto the landing."""

import argparse
import json
from pathlib import Path
import shutil
import subprocess


# Offsets from the authored ledge origin. The thin blocker clears the raised
# traverse but obstructs the landing box at the ledge's authored surface.
LANDING_OFFSET_METRES = (0, 0.611, -0.561)
BLOCKER_SCALE = [0.45, 0.018, 0.35]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("--test", type=Path)
    arguments = parser.parse_args()
    source = arguments.source.resolve()
    fixture = arguments.fixture.resolve()
    if fixture == source:
        parser.error("use a separate directory for the edited World")
    for directory in ("authoring", "assets"):
        shutil.copytree(source / directory, fixture / directory, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns(".scene-writer.lock"))
    shutil.copy2(source / "ludus.project.json", fixture)

    world_path = fixture / "authoring" / "trail.world.json"
    world = json.loads(world_path.read_text())
    bindings = json.loads((world_path.parent / "trail.runtime.json").read_text())
    entities = {entity["id"]: entity for entity in world["entities"]}
    ledge = entities[bindings["ledge"]]
    obstruction = entities[bindings["chapter"]["alcove_obstruction"]]
    if "staticCollider" not in obstruction["components"]:
        raise SystemExit("Restore Static Collider on the authored obstruction first.")
    obstruction["scene"]["position"] = [
        value + offset for value, offset in zip(ledge["scene"]["position"], LANDING_OFFSET_METRES, strict=True)
    ]
    obstruction["scene"]["scale"] = BLOCKER_SCALE
    world_path.write_text(json.dumps(world, ensure_ascii=False, indent=2) + "\n")
    if arguments.test is not None:
        subprocess.run([arguments.test.resolve(), "--ledge-preview", source, fixture], check=True)


if __name__ == "__main__":
    main()
