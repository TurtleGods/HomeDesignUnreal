"""Build a separate asset review map; never modify the B09 home layout."""
import json
import time
from pathlib import Path
import unreal as u

ROOT = Path(__file__).resolve().parents[1]
DATA = json.loads((ROOT / 'Content/Homeform/Data/catalog.json').read_text(encoding='utf-8'))
ENTRIES = {m['id'].split('/')[-1]: m for m in DATA['models'] if '/reference-' in m['id']}
assert len(ENTRIES) == 7, len(ENTRIES)
assert all(m['version'] == '1.10.0' for m in ENTRIES.values())
LEVEL = u.get_editor_subsystem(u.LevelEditorSubsystem)
ACTORS = u.get_editor_subsystem(u.EditorActorSubsystem)
MAP = '/Game/Homeform/Maps/ReferenceLivingPreview'
if u.EditorAssetLibrary.does_asset_exist(MAP):
    assert LEVEL.load_level(MAP)
    # This dedicated generated review map is safe to rebuild; B09 is untouched.
    ACTORS.destroy_actors([a for a in ACTORS.get_all_level_actors()
                           if isinstance(a, (u.StaticMeshActor, u.RectLight, u.PostProcessVolume))])
else:
    assert LEVEL.new_level(MAP)

def add(label, mesh, pos, scale=(1, 1, 1), material=None):
    actor = ACTORS.spawn_actor_from_class(u.StaticMeshActor, u.Vector(*pos))
    actor.set_actor_label(label)
    c = actor.static_mesh_component
    c.set_static_mesh(u.load_asset(mesh))
    assert c.static_mesh
    actor.set_actor_scale3d(u.Vector(*scale))
    if material:
        c.set_material(0, u.load_asset(material))
    return actor

def item(key, pos):
    entry = ENTRIES[key]
    mesh = u.load_asset(entry['mesh'])
    assert mesh and len(mesh.get_editor_property('static_materials')) > 0
    bounds = mesh.get_bounding_box()
    size = bounds.max - bounds.min
    expected = [entry['dimensions_m'][i] * 100 for i in (0, 2, 1)]
    assert all(abs(a-b) < .5 for a,b in zip((size.x,size.y,size.z), expected)), key
    assert mesh.get_editor_property('body_setup')
    u.log('REFERENCE_ASSET_VERIFIED ' + key)
    return add(entry['name'], entry['mesh'], pos)

cube = '/Engine/BasicShapes/Cube.Cube'
add('Review floor', cube, (0, 0, -5), (6, 4.8, .1), '/Game/B09/Materials/M_Floor')
add('Review backdrop', cube, (0, 175, 145), (6, .1, 3), '/Game/B09/Materials/M_Wall')
for x in (-80, 0, 80):
    item('reference-floating-cabinet-white-80', (x, 148, 20))
tv = item('reference-wall-tv-65', (0, 163, 85))
tv.set_actor_rotation(u.Rotator(pitch=0, yaw=180, roll=0), False)
item('reference-coffee-table-oak-110', (-55, -10, 0))
item('reference-indoor-tree-150', (195, 110, 0))
for i, color in enumerate(('forest', 'olive', 'ivory')):
    # Review plinths display each cushion upright, without claiming a sofa exists.
    x = 90 + i * 59
    add('Cushion review plinth ' + color, cube, (x, -95, 13), (.51, .40, .26), '/Game/B09/Materials/M_Cabinet')
    item('reference-cushion-' + color + '-45', (x, -95, 26))

for location, rotation, intensity, size in [((-160,-130,240),(-38,42,0),5000,180),((230,-80,200),(-38,135,0),3500,140),((0,110,260),(-80,-90,0),2000,100)]:
    light = ACTORS.spawn_actor_from_class(u.RectLight, u.Vector(*location), u.Rotator(pitch=rotation[0], yaw=rotation[1], roll=rotation[2]))
    c = light.get_component_by_class(u.RectLightComponent)
    c.set_editor_property('intensity_units', u.LightUnits.LUMENS)
    c.set_editor_property('intensity', intensity)
    c.set_editor_property('attenuation_radius', 1000)
    c.set_editor_property('source_width', size)
    c.set_editor_property('source_height', size)
    c.set_editor_property('use_temperature', True)
    c.set_editor_property('temperature', 4000)

post = ACTORS.spawn_actor_from_class(u.PostProcessVolume, u.Vector())
post.set_editor_property('unbound', True)
settings = post.get_editor_property('settings')
settings.set_editor_property('override_auto_exposure_method', True)
settings.set_editor_property('auto_exposure_method', u.AutoExposureMethod.AEM_MANUAL)
settings.set_editor_property('override_auto_exposure_bias', True)
settings.set_editor_property('auto_exposure_bias', 5)
post.set_editor_property('settings', settings)
assert LEVEL.save_current_level()
camera = u.Vector(340, -480, 240)
aim = u.MathLibrary.find_look_at_rotation(camera, u.Vector(5, 55, 85))
u.EditorLevelLibrary.set_level_viewport_camera_info(camera, aim)
u.SystemLibrary.execute_console_command(LEVEL.get_current_level().get_outer(), 'r.HighResScreenshotDelay 32')
u.EditorPythonScripting.set_keep_python_script_alive(True)
started = time.monotonic()
task = None
handle = None

def tick(delta):
    global task
    if task is None and time.monotonic() - started > 25:
        output = ROOT / 'Saved/Screenshots/reference-living-1.10.0.png'
        output.parent.mkdir(parents=True, exist_ok=True)
        task = u.AutomationLibrary.take_high_res_screenshot(1440, 1000, str(output))
    if task is not None and task.is_task_done():
        u.log('REFERENCE_LIVING_PREVIEW_OK')
        u.unregister_slate_post_tick_callback(handle)
        u.EditorPythonScripting.set_keep_python_script_alive(False)

handle = u.register_slate_post_tick_callback(tick)
