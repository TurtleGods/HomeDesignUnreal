import runpy
from pathlib import Path

scripts = Path(__file__).resolve().parent
runpy.run_path(str(scripts / "build_scene.py"), run_name="__main__")
runpy.run_path(str(scripts / "capture_scene.py"), run_name="__main__")
