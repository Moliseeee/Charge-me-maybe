import copy
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from simulation import Engine, Scenario, fair_share, requests, simulate


def tiny_case(units=1):
    return {'sites':[{'id':'s','label':'S','units':units,'unit_kw':150.,'connectors':['CCS2','GB/T'],
                     'grid':'g','daily_dc_kwh':80.,'origins':[['o',1.]]}],
        'origins':{'o':{'options':[['s',0.]]}},'unassigned':[],
        'grids':{'g':{'allowed_mva':1.,'power_factor':.9}},
        'private_energy_share':.5,'profile':[1.]*24}


def car(ident,connector='CCS2',energy=40.,depart=0.,deadline=180.):
    return {'id':ident,'category':'taxi','connector':connector,'origin':'o','primary':'s',
        'base_kwh':energy,'depart':depart,'primary_arrival':depart,'deadline':deadline,'patience':60.,
        'capacity_kwh':100.,'origin_battery_kwh':10.,'target_battery_kwh':10.+energy*.95,
        'travel_kwh_min':0.,'max_kw':150.,'plug_min':0.,'hold_min':0.}


class PhysicsTests(unittest.TestCase):
    def test_water_filling_uses_spare_power(self):
        self.assertEqual(fair_share([30.,150.],150.),[30.,120.])

    def test_one_car_gets_full_cabinet(self):
        r=simulate(tiny_case(),generated=[car('a')])
        c=r['vehicles'][0]
        self.assertAlmostEqual(c['finished'],16.,places=5)
        self.assertAlmostEqual(c['delivered_kwh'],40.,places=6)

    def test_two_cars_share_total_not_each_150(self):
        r=simulate(tiny_case(),generated=[car('a'),car('b','GB/T')])
        for c in r['vehicles']:self.assertAlmostEqual(c['finished'],32.,places=5)
        self.assertTrue(r['checks']['passed'])

    def test_compatible_fifo_and_deadline_energy(self):
        r=simulate(tiny_case(),generated=[car('a'),car('b',deadline=10.)])
        a,b=r['vehicles']
        self.assertEqual(b['outcome'],'deadline')
        self.assertEqual(b['delivered_kwh'],0.)
        self.assertEqual(a['outcome'],'completed')
        self.assertAlmostEqual(r['summary']['unserved_kwh'],40.)

    def test_finished_car_keeps_port(self):
        a=car('a');a['hold_min']=5
        r=simulate(tiny_case(),generated=[a,car('b')])
        self.assertAlmostEqual(r['vehicles'][1]['wait_min'],21.,places=5)

    def test_grid_limit_reduces_charging_power(self):
        case=tiny_case();case['grids']['g']['allowed_mva']=.05
        r=simulate(case,generated=[car('a')])
        self.assertAlmostEqual(r['vehicles'][0]['finished'],40./((45-2)*.96)*60,places=5)
        self.assertLessEqual(r['sites'][0]['peak_import_kw'],45.+1e-7)

    def test_battery_taper_has_exact_boundary(self):
        a=car('a',energy=40.);a['origin_battery_kwh']=70.;a['target_battery_kwh']=108.
        a['capacity_kwh']=120.
        r=simulate(tiny_case(),generated=[a])
        expected=(96-70)/.95/150*60+(108-96)/.95/75*60
        self.assertAlmostEqual(r['vehicles'][0]['finished'],expected,places=5)

    def test_fault_pauses_charging_and_preserves_remaining_energy(self):
        a=car('a',depart=475.,deadline=700.)
        r=simulate(tiny_case(),Scenario(closed='s'),generated=[a])
        self.assertAlmostEqual(r['vehicles'][0]['finished'],671.,places=5)
        self.assertAlmostEqual(r['vehicles'][0]['delivered_kwh'],40.,places=6)

    def test_unassigned_demand_is_not_dropped(self):
        a=car('a');a['primary']=''
        r=simulate(tiny_case(),generated=[a])
        self.assertEqual(r['summary']['requests'],1)
        self.assertEqual(r['summary']['outcomes']['planning_unassigned'],1)
        self.assertEqual(r['summary']['unserved_kwh'],40.)

    def test_same_seed_policy_pair_has_same_requests(self):
        case=tiny_case()
        a=requests(case,17,2.,True);b=requests(case,17,2.,True)
        self.assertEqual(a,b)
        self.assertAlmostEqual(sum(x['base_kwh'] for x in a),160.)

    def test_balancing_does_not_clone_requests(self):
        case=tiny_case();other=copy.deepcopy(case['sites'][0]);other['id']='b';case['sites'].append(other)
        case['origins']['o']['options'].append(['b',2.])
        generated=[car('a'),car('b'),car('c')]
        r=simulate(case,Scenario(balanced=True),generated=generated)
        self.assertEqual(r['summary']['requests'],3)
        self.assertEqual(len({v['id'] for v in r['vehicles']}),3)
        self.assertGreater(r['summary']['diverted'],0)
        self.assertTrue(r['checks']['passed'])

    def test_calendar_energy_separate_from_drained_cohort(self):
        a=car('a',depart=1430.,deadline=1550.)
        r=simulate(tiny_case(),generated=[a])
        self.assertAlmostEqual(r['summary']['delivered_dc_kwh'],40.)
        self.assertAlmostEqual(r['sites'][0]['calendar_dc_kwh'],25.)


if __name__=='__main__':unittest.main()
