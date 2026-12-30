"""Agent checks using only the versioned B09 fixtures. No personal saves or API."""
import json
import tempfile
import unittest
import struct
from pathlib import Path

from design_agent import CASES, audit, brief, case_seed, inspect, requested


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

    def test_blank_b09_only(self):
        job = dict(self.job, prompt='請使用現有家具及材質庫，以北歐風格設計客廳、玄關、餐廳及廚房。整體採用淺橡木、奶油白與鼠尾草綠，兼顧美感、收納及生活動線。', scene=dict(Room=dict(Height=3.3), Items=self.case['original']))
        for model in job['catalog']:
            item = self.case['result'][int(model['ref'][1:])]
            model['size'] = [item[k]*100 for k in ('Width','Depth','Height')]
            if model['id'].endswith(('/reference-wall-tv-65','/espresso-machine-steel-23',
                                     '/silver-side-by-side-fridge-912','/kettle-white-23')):
                model['id'] = model['id'].replace('homeform-lounge/','homeform-appliances/')
        actions = case_seed(job)['actions']
        self.assertEqual([a['target'] for a in actions if a['op']=='remove'], ['I73'])
        self.assertEqual(len([a for a in actions if a['op']=='add']), 50)
        items = self.case['result'][:72]
        for action in actions:
            if action['op']!='add':
                continue
            item = dict(self.case['result'][71+int(action['target'][1:])])
            for field in action['changes']:
                if field['field'] in ('X','Y','Z','Width','Depth','Height'):
                    item[field['field']] = float(field['value'])/100
            items.append(item)
        checks = audit(dict(job,scene=dict(Items=items)))
        self.assertEqual(checks['advice']+checks['blockers'], [])
        self.assertIn('sink',checks['coverage']['kitchen'])
        self.assertIn('pendant',checks['coverage']['dining'])
        self.assertIn('tv',checks['coverage']['living'])
        self.assertIn('storage',checks['coverage']['entry'])
        for change in [dict(followup=True),dict(references=1),dict(catalog=[]),dict(prompt=job['prompt']+'請保留廚房')]:
            self.assertIsNone(case_seed(dict(job, **change)))
        job['scene']['Items'][-1]['X'] += .1
        self.assertIsNone(case_seed(job))

    def test_retrieve_and_remap(self):
        result = {}
        brief(self.job,result)
        self.assertEqual(set(result['case']['zones']),{'living','dining','entry','kitchen'})
        self.assertEqual(result['case']['zones']['living']['finish'],'T917')
        self.assertEqual(len(self.case['photos']),7)
        self.assertTrue(result['styleBoard'])
        self.assertNotIn('AssetPath',json.dumps(self.case))
        self.job['prompt']='設計工業風客廳'
        brief(self.job,result)
        self.assertFalse(result['case'])

    def test_cooked_material_without_disk_image(self):
        self.job['materials'].append(dict(key='paint',ref='T1',label='white'))
        self.job['inspect']=['T1']
        self.assertEqual(inspect(self.job)['details']['T1'],'white')
        result={'suggestedFinishes':[['T1','white']]}
        brief(self.job,result)
        self.assertTrue(result['styleBoard'])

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
