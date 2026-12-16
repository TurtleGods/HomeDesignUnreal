"""Dedicated review map for life-size corgi and modular wall storage."""
import json
import runpy
import time
from pathlib import Path
import unreal as u

ROOT = Path(__file__).resolve().parents[1]
# Refresh changed source hashes and catalogue before reviewing the assets.
if '-SkipModelImport' not in u.SystemLibrary.get_command_line():
    runpy.run_path(str(ROOT/'Scripts/import_catalog.py'),run_name='__main__')
DATA = json.loads((ROOT / 'Content/Homeform/Data/catalog.json').read_text(encoding='utf8'))
ENTRIES = {m['id'].split('/')[-1]: m for m in DATA['models']}
LEVEL = u.get_editor_subsystem(u.LevelEditorSubsystem)
ACTORS = u.get_editor_subsystem(u.EditorActorSubsystem)
MAP='/Game/Homeform/Maps/WallStoragePreview'
if u.EditorAssetLibrary.does_asset_exist(MAP):
    assert LEVEL.load_level(MAP)
    ACTORS.destroy_actors([a for a in ACTORS.get_all_level_actors()
                           if isinstance(a,(u.StaticMeshActor,u.RectLight,u.PostProcessVolume))])
else:
    assert LEVEL.new_level(MAP)

def add(label, mesh, pos, scale=(1, 1, 1), material=None):
    a = ACTORS.spawn_actor_from_class(u.StaticMeshActor, u.Vector(*pos))
    a.set_actor_label(label)
    a.static_mesh_component.set_static_mesh(u.load_asset(mesh))
    assert a.static_mesh_component.static_mesh
    a.set_actor_scale3d(u.Vector(*scale))
    if material:
        a.static_mesh_component.set_material(0, u.load_asset(material))
    return a

def item(key, pos):
    e = ENTRIES[key]
    mesh = u.load_asset(e['mesh'])
    assert mesh
    bounds = mesh.get_bounding_box()
    size = bounds.max - bounds.min
    expected = [e['dimensions_m'][i]*100 for i in (0, 2, 1)]
    assert all(abs(a-b)<.1 for a,b in zip((size.x,size.y,size.z),expected)), (key, size, expected)
    u.log('WALL_STORAGE_VERIFIED ' + key)
    a=add(e['name'], e['mesh'], pos)
    # The OBJ static mesh importer presents the GLB front toward UE +Y.
    a.set_actor_rotation(u.Rotator(pitch=0,yaw=180,roll=0),False)
    return a

cube = '/Engine/BasicShapes/Cube.Cube'
add('Floor',cube,(0,0,-3),(6,5,.06),'/Game/B09/Materials/M_Floor')
add('Wall',cube,(0,20,140),(6,.1,3),'/Game/B09/Materials/M_Wall')
item('wall-storage-complete-120',(-65,0,40))
item('corgi-sitting-adult',(45,-48,0))
# Separate modules on the right demonstrate their actual geometry and scale.
item('wall-storage-drawer-double-60',(95,0,45))
item('wall-storage-drawer-single-60',(95,0,80))
item('white-three-drawer-80',(-180,-8.5,0))
item('wall-storage-shelf-57',(95,0,125))
item('wall-storage-steel-frame-120',(230,13,40))
item('metal-wall-shelf-bracket-120',(-65,0,190))

for pos,rot,power,size in [((-130,-160,240),(-36,58,0),4500,160),((170,-100,230),(-45,140,0),3500,130),((0,0,275),(-80,-90,0),2000,100)]:
    a=ACTORS.spawn_actor_from_class(u.RectLight,u.Vector(*pos),u.Rotator(pitch=rot[0],yaw=rot[1],roll=rot[2]))
    c=a.get_component_by_class(u.RectLightComponent)
    for k,v in dict(intensity_units=u.LightUnits.LUMENS,intensity=power,attenuation_radius=1000,source_width=size,source_height=size,use_temperature=True,temperature=4500).items():
        c.set_editor_property(k,v)
post=ACTORS.spawn_actor_from_class(u.PostProcessVolume,u.Vector())
post.set_editor_property('unbound',True)
s=post.get_editor_property('settings')
s.set_editor_property('override_auto_exposure_method',True)
s.set_editor_property('auto_exposure_method',u.AutoExposureMethod.AEM_MANUAL)
s.set_editor_property('override_auto_exposure_bias',True)
s.set_editor_property('auto_exposure_bias',2.5)
post.set_editor_property('settings',s)
assert LEVEL.save_current_level()
camera=u.Vector(235,-460,215)
aim=u.MathLibrary.find_look_at_rotation(camera,u.Vector(0,0,85))
u.EditorLevelLibrary.set_level_viewport_camera_info(camera,aim)
u.SystemLibrary.execute_console_command(LEVEL.get_current_level().get_outer(),'r.HighResScreenshotDelay 32')
u.EditorPythonScripting.set_keep_python_script_alive(True)
started=time.monotonic()
task=None
handle=None
stage=0
stage_started=started
def tick(delta):
    global task,stage,stage_started
    if task is None and time.monotonic()-stage_started>15:
        filename=['lounge-1.12.0.png','corgi-sitting-adult.png','white-three-drawer-80.png'][stage]
        output=ROOT/'Saved/Screenshots'/filename
        output.parent.mkdir(parents=True,exist_ok=True)
        task=u.AutomationLibrary.take_high_res_screenshot(1600,1000,str(output))
    if task is not None and task.is_task_done():
        stage+=1
        if stage==3:
            u.log('WALL_STORAGE_PREVIEW_OK')
            u.unregister_slate_post_tick_callback(handle)
            u.EditorPythonScripting.set_keep_python_script_alive(False)
        else:
            camera,target=[(u.Vector(72,-110,39),u.Vector(45,-48,24)),(u.Vector(-122,-116,77),u.Vector(-180,-8,39))][stage-1]
            u.EditorLevelLibrary.set_level_viewport_camera_info(camera,u.MathLibrary.find_look_at_rotation(camera,target))
            task=None
            stage_started=time.monotonic()
handle=u.register_slate_post_tick_callback(tick)
