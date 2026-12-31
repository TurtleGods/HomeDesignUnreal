"""Agent checks using only the versioned B09 fixtures. No personal saves or API.

The B09 case is test data only. Generation must never read it."""
import json
import tempfile
import unittest
import struct
from pathlib import Path

from design_agent import ROOT, audit, brief, edits, inspect, requested

CASES = ROOT / 'Content/Homeform/Data/DesignCases'


class DesignAgentTest(unittest.TestCase):
    def setUp(self):
        self.case = json.loads((CASES/'B09-NordicDaylight/case.json').read_text(encoding='utf-8'))
        for group in ('original','result'):
            for n,i in enumerate(self.case[group]):
                i['Id'] = str(n)
        self.job = dict(prompt='請設計北歐風客餐廳、玄關和廚房，要有四人餐桌、吊燈和電視',
                        original=dict(Items=self.case['original']),scene=dict(Items=self.case['result']),
                        catalog=[dict(id=i['ModelId'],ref=f'M{n}') for n,i in enumerate(self.case['result']) if 'ModelId' in i],
                        materials=[dict(key='homeform-nordic@1.0.0/grey_oak_planks',ref='T917')])

    def test_an_edit_is_not_a_design(self):
        for text in ('把沙發移到窗邊','移除餐桌','把電視櫃換成比較矮的','沙發旋轉 90 度','Remove the armchair'):
            self.assertTrue(edits(text),text)
        for text in ('北歐風設計客廳','請佈置客廳和餐廳','重新設計客廳，移除舊沙發','客廳換成北歐風格','全屋'):
            self.assertFalse(edits(text),text)

    def test_an_edit_gets_no_zones(self):
        import room_tools
        scene = json.loads((ROOT/'Content/Homeform/Data/B9.homeform.json').read_text(encoding='utf-8-sig'))
        asked = lambda prompt: room_tools.run(dict(prompt=prompt,scene=scene,design=True,catalog=[],materials=[],height=280))
        self.assertNotIn('design',asked('把客廳的沙發移到窗邊'))
        self.assertTrue(asked('設計客廳').get('design'))

    def test_brief_never_carries_a_case(self):
        result = {}
        brief(self.job,result)
        self.assertEqual(set(result['zones']),{'living','dining','entry','kitchen'})
        self.assertNotIn('case',result)
        self.assertFalse(result['styleBoard'])
        text = json.dumps(result,ensure_ascii=False)
        self.assertNotIn(self.case['title'],text)
        for lesson in self.case['lessons'].values():
            self.assertNotIn(lesson,text)
        self.assertNotIn('AssetPath',json.dumps(self.case))

    def test_cooked_material_without_disk_image(self):
        self.job['materials'].append(dict(key='paint',ref='T1',label='white'))
        self.job['inspect']=['T1']
        self.assertEqual(inspect(self.job)['details']['T1'],'white')
        result={'suggestedFinishes':[['T1','white']]}
        brief(self.job,result)
        # A finish with no image on disk yields no board, and must not fail.
        self.assertEqual(result['styleBoard'],'')

    def test_requirements(self):
        self.assertFalse(audit(self.job)['blockers'])
        items=self.job['scene']['Items']
        items[:]=[i for i in items if '壁掛電視' not in i['Name'] and '吊燈' not in i['Name']]
        result = audit(self.job)
        self.assertIn('缺少電視',result['blockers'])
        self.assertIn('缺少吊燈',result['blockers'])
        self.assertNotIn('tv',result['coverage']['living'])
        self.assertNotIn('kitchen',requested('北歐風客餐廳，不動廚房')[0])

    def test_close_coffee_table(self):
        table = next(i for i in self.case['result'] if '茶几' in i['Name'])
        table['Z'] += .3
        self.assertTrue(any('沙發與茶几' in message for message in audit(self.job)['advice']))

    def test_empty_kitchen_and_blocked_entry(self):
        self.job['scene']['Items']=[i for i in self.job['scene']['Items'] if '冰箱' not in i['Name']]
        chair=dict(Kind='chair',Id='new',Name='座椅',Width=.5,Depth=.5,Height=.75,X=4.05,Z=4.4)
        self.job['scene']['Items'].append(chair)
        issues=' '.join(audit(self.job)['blockers'])
        self.assertIn('冰箱',issues)
        self.assertIn('大門',issues)

    def test_inspect_only_known_ids(self):
        with tempfile.TemporaryDirectory() as directory:
            file=Path(directory)/'model.glb'
            data=json.dumps(dict(meshes=[dict(primitives=[dict(attributes=dict(POSITION=0),material=0)])],
                                 materials=[dict(name='sink')],accessors=[dict(min=[-.5,0,-.2],max=[.5,1,.2])])).encode()
            file.write_bytes(struct.pack('<4sIIII',b'glTF',2,len(data)+20,len(data),0x4e4f534a)+data)
            self.job.update(inspect=['M7','I10','../../other'],catalog=[dict(ref='M7',name='櫥櫃',glb=str(file),size=[100,40,100],png='absent.png')])
            result=inspect(self.job)
            self.assertEqual(set(result['details']),{'M7','I10'})
            self.assertNotIn(directory,str(result))
            self.assertEqual(result['details']['M7'][2][0][1:],['sink',-50,0,-20,50,100,20])
