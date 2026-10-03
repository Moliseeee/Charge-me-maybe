from collections import defaultdict
import pytest
from lab.temporal import spread_requests
from lab.common import OUT, read


def test_hourly_profile_conserves_each_batch():
    originals=[dict(id='test_'+g,node='root',zone=2,g='private' if g in ('day','night') else g,
                    day=6,arr=300,dep=318,count=.713,e=18,integer=False) for g in ('day','night','taxi','fleet')]
    rows=spread_requests(originals)
    for original in originals:
        group=[r for r in rows if r['origin_batch']==original['id']]
        assert sum(r['count'] for r in group)==pytest.approx(original['count'])
        assert sum(r['count']*r['e'] for r in group)==pytest.approx(original['count']*original['e'])
        assert all(r['dep']-r['arr']==18 and r['arr']//48==6 for r in group)
    assert len({r['arr']%48 for r in rows})==24


def test_generated_profile_conservation():
    case=read(OUT/'case.json'); groups=defaultdict(list)
    for r in case['requests']: groups[r['origin_batch']].append(r)
    assert case['temporal_profile']['observed'] is False
    for rows in groups.values():
        assert sum(r['count'] for r in rows)==pytest.approx(rows[0]['origin_batch_count'])
        assert len({r['e'] for r in rows})==1
        assert all(r['count']>=0 and not r['integer'] for r in rows)


@pytest.mark.parametrize('plan',['existing','joint','energy'])
@pytest.mark.parametrize('node',['root','y27','y28'])
def test_origin_heatmap_totals(plan,node):
    r=read(OUT/f'replay_{plan}_{node}.json')
    assert r['schema_version']==2
    zones=r['zones'].values()
    assert sum(sum(z['arrivals']) for z in zones)==pytest.approx(r['summary']['demand'])
    assert sum(sum(z['demand_kwh']) for z in zones)==pytest.approx(r['summary']['requested_kwh'])
    assert sum(sum(z['unserved_requests']) for z in zones)==pytest.approx(r['summary']['unserved'])
    for z in zones:
        for d,s,u in zip(z['arrivals'],z['served_requests'],z['unserved_requests']):
            assert d==pytest.approx(s+u)
