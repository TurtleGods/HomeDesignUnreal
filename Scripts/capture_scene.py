"""Editor render verification before the game module is built."""
import time
from pathlib import Path
import unreal as u

u.EditorPythonScripting.set_keep_python_script_alive(True)
u.EditorLevelLibrary.set_level_viewport_camera_info(u.Vector(-100, 390, 165), u.Rotator(pitch=5, yaw=-125, roll=0))
u.SystemLibrary.execute_console_command(u.EditorLevelLibrary.get_editor_world(), "r.HighResScreenshotDelay 32")
started = time.monotonic()
task = None
handle = None


def tick(delta):
    global task
    if task is None and time.monotonic() - started > 25:
        output = str(Path(u.Paths.project_saved_dir()) / "Screenshots" / "editor-cove.png")
        Path(output).parent.mkdir(parents=True, exist_ok=True)
        task = u.AutomationLibrary.take_high_res_screenshot(1440, 900, output)
    if task is not None and task.is_task_done():
        u.log("B09_EDITOR_CAPTURE_OK")
        u.unregister_slate_post_tick_callback(handle)
        u.EditorPythonScripting.set_keep_python_script_alive(False)


handle = u.register_slate_post_tick_callback(tick)
