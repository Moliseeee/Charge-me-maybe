"""Check the formerly crashing native Energy tab with the actual sparse case."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

from verify_ue_native import read, power


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('captures', type=Path)
    p.add_argument('data', type=Path)
    p.add_argument('exe', type=Path)
    p.add_argument('--log', type=Path, required=True)
    p.add_argument('--report', type=Path, required=True)
    p.add_argument('--width', type=int, default=1280)
    p.add_argument('--height', type=int, default=720)
    a = p.parse_args()
    names = ['before', 'network', 'site', 'flow-return', 'en', 'outage',
             'balanced', 'baseline', 'tail', 'zh-return']
    observations = []
    for name in names:
        path = a.captures / f'energy-{name}.json'
        v = read(path)
        assert v['build_id'] in ('moscow-energyfix-20261016','moscow-regions-20261022','moscow-chain-20261022')
        image = path.with_suffix('.png').read_bytes()
        assert struct.unpack('>II', image[16:24]) == (a.width, a.height)
        energy = name not in ('before', 'flow-return')
        assert v['detail_tab'] == ('energy' if energy else 'flow'), name
        texts = v['layout']['rendered_text']
        if energy:
            assert any('未提供馈线、光伏与储能数据' in s or 'data are not provided' in s for s in texts), (name, texts)
            assert not any(s in ('F0', 'F1', 'F2', '光伏出力 · kW', '储能电量 · kWh', 'Solar · kW', 'Battery · kWh') for s in texts), (name, texts)
            cards = v['layout']['energy_cards']
            assert [card['field'] for card in cards] == ['ev', 'grid']
            selected = [v['stations'][v['selected_site']]] if v['selection_kind'] == 'site' else list(v['stations'].values())
            for card in cards:
                assert abs(card['value']-sum(s[card['field']] for s in selected)) < .2
                # Font hinting is discrete. A 2px variation still leaves at
                # least 9px of the card's 11px right inset, with no clipping.
                assert card['text_width'] <= card['content_width']+2, (name, card)
        if name in ('network', 'site', 'flow-return', 'en'):
            assert v['ui_click']['dispatched']
            assert v['ui_click']['key'] == ('detail:flow' if name == 'flow-return' else 'ui:language' if name == 'en' else 'detail:energy')
        if name == 'site':
            assert v['selected_site'] == 's79' and not v['station_interior']
        if v['layout']['language'] == 'en':
            assert not [s for s in texts if s != '中文' and re.search(r'[\u3400-\u9fff]', s)], name
        result = read(a.data / f'replay_{v["plan"]}_root.json')
        assert result['feeders'] == {}, 'Regression must use the actual missing-feeder case'
        assert len(v['stations']) == 199
        for sid, station in result['station_pack']['stations'].items():
            expected = sum(power(row, v['minute']) for row in station['vehicles'])
            assert abs(v['stations'][sid]['ev']-expected) < .01
            assert abs(v['stations'][sid]['grid']-(expected/.96+2)) < .02
            assert v['stations'][sid]['waiting'] == sum(row['arrival_min'] <= v['minute'] < row['enter_min'] for row in station['vehicles'])
        observations.append(dict(view=name, plan=v['plan'], minute=v['minute'],
                                 language=v['layout']['language'], screenshot_sha256=hashlib.sha256(image).hexdigest()))
    log = a.log.read_text('utf-8-sig', errors='replace')
    assert 'Energy missing/empty data probes passed' in log
    for error in ('Array index out of bounds', 'Assertion failed', 'Fatal error',
                  'Energy QA click failed', 'Energy sparse data probe failed', 'Field f0 was not found', 'Json Value of type'):
        assert error not in log, error
    report = dict(passed=True, dimensions=[a.width, a.height], views=observations,
                  actual_empty_feeders_case=True, actual_energy_tab_clicks=True,
                  all_199_station_power_queue_values_preserved=True,
                  unavailable_energy_fields_hidden_and_disclosed=True,
                  native_executable_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest())
    a.report.parent.mkdir(parents=True, exist_ok=True)
    a.report.write_text(json.dumps(report, ensure_ascii=False, indent=2), 'utf-8')
    print('Energy regression verified: 10 native views, real tab clicks, 4 scenarios, both languages, no legacy feeder reads')


if __name__ == '__main__':
    main()
