"""Verify native bilingual UI, real map-icon picking and packaged typefaces."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
from fontTools.ttLib import TTFont

from verify_ue_native import read, power


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('captures', type=Path)
    p.add_argument('data', type=Path)
    p.add_argument('exe', type=Path)
    p.add_argument('--width', type=int, required=True)
    p.add_argument('--height', type=int, required=True)
    p.add_argument('--report', type=Path, required=True)
    a = p.parse_args()
    names = ['zh-city', 'zh-icon-hover', 'icon-click', 'zh-station',
             'en-station', 'en-charger', 'en-vehicle', 'en-city', 'en-layers',
             'en-camera', 'en-plans', 'en-experiment', 'zh-return', 'en-persist',
             'restarted']
    views = {}
    observations = []
    glyphs = set()
    for name in names:
        f = a.captures / f'ui-{name}.json'
        v = views[name] = read(f)
        assert v['build_id'] in ('moscow-bilingual-20261016', 'moscow-energyfix-20261016'), name
        image = f.with_suffix('.png').read_bytes()
        assert struct.unpack('>II', image[16:24]) == (a.width, a.height)
        layout = v['layout']
        english = name.startswith('en-') or name == 'restarted'
        assert layout['language'] == ('en' if english else 'zh'), name
        assert layout['font_family'] == 'MiSans'
        assert layout['layout_variant'] == 'permanent-perimeter'
        assert layout['surface_material'] == 'liquid-lens-custom'
        assert layout['directory_open'] and layout['inspector_visible']
        left, top, right, bottom = layout['map']
        assert right-left >= 600 and bottom-top >= 400
        assert layout['directory'][2] < left and layout['inspector'][0] > right
        assert layout['player'][1] > bottom
        texts = layout['rendered_text']
        for text in texts:
            glyphs.update(ord(c) for c in text if not c.isspace())
        assert len(texts) > 12, name
        if english:
            missing = [s for s in texts if s != '中文' and re.search(r'[\u3400-\u9fff]', s)]
            assert not missing, (name, 'untranslated rendered text', missing)
            assert 'INSPECTOR' in texts and 'Scene' in texts, (name, texts)
        result = read(a.data / f'replay_{v["plan"]}_root.json')
        assert len(v['stations']) == 199
        for sid, station in result['station_pack']['stations'].items():
            assert abs(v['stations'][sid]['ev']-sum(power(r, v['minute']) for r in station['vehicles'])) < .01
            assert v['stations'][sid]['waiting'] == sum(r['arrival_min'] <= v['minute'] < r['enter_min'] for r in station['vehicles'])
        if name.endswith('city'):
            assert layout['label_variant'] == 'charging-pictogram'
            icons = layout['station_icons']
            assert len(icons) >= 10
            for icon in icons:
                assert icon['style'] == 'charging-pictogram'
                x, y, r, b = icon['rect']
                assert abs(r-x-28) < .001 and abs(b-y-32) < .001
                assert left <= x < r <= right and top <= y < b <= bottom
            for i, icon in enumerate(icons):
                l1, t1, r1, b1 = icon['rect']
                for other in icons[i+1:]:
                    l2, t2, r2, b2 = other['rect']
                    assert min(r1, r2) <= max(l1, l2) or min(b1, b2) <= max(t1, t2), (name, icon, other)
        observations.append(dict(view=name, language=layout['language'], rendered_text_count=len(texts), screenshot_sha256=hashlib.sha256(image).hexdigest()))
    hover = views['zh-icon-hover']
    assert hover['ui_hover']['dispatched'] and hover['ui_hover']['key'].startswith('map:')
    assert hover['layout']['hover_tooltip_caption'].startswith('MOS ')
    assert hover['layout']['hover_tooltip_rect'][2] > hover['layout']['hover_tooltip_rect'][0]
    clicked = views['icon-click']
    assert clicked['ui_click']['dispatched'] and clicked['ui_click']['key'] == hover['ui_hover']['key']
    assert clicked['station_interior'] and clicked['selected_site'] == clicked['ui_click']['key'][4:]
    zh, en = views['zh-station'], views['en-station']
    assert en['ui_click']['dispatched'] and en['ui_click']['key'] == 'ui:language'
    for key in ['selected_site', 'minute', 'plan', 'station_interior', 'stations', 'interior_metrics']:
        assert zh[key] == en[key], ('language changed simulation state', key)
    assert views['en-charger']['ui_click']['dispatched'] and views['en-charger']['interior_selection'] == 's23_u1_p1'
    assert views['en-vehicle']['pick_evidence']['success'] and views['en-vehicle']['ui_click']['key'].startswith('model:interior:vehicle:')
    assert views['zh-return']['ui_click']['key'] == 'ui:language' and views['zh-return']['ui_click']['dispatched']
    package = a.exe.parents[3]
    fonts = package / 'HarbinCharge/Content/Fonts'
    font_hashes = {name: sha(fonts / name) for name in ['MiSans-Regular.ttf', 'MiSans-Medium.ttf', 'MiSans-license.pdf', 'MiSans-NOTICE.txt']}
    for name in ['MiSans-Regular.ttf', 'MiSans-Medium.ttf']:
        cmap = TTFont(fonts / name).getBestCmap()
        missing = sorted(glyphs-set(cmap))
        assert not missing, (name, 'missing rendered glyphs', [hex(x) for x in missing])
    catalog = package / 'HarbinCharge/Content/Localization/en.json'
    assert len(read(catalog)) > 300
    report = dict(passed=True, dimensions=[a.width, a.height], views=observations,
                  real_icon_hover_and_click=True, real_charger_and_vehicle_click=True,
                  language_switch_preserves_simulation=True, language_persists_after_restart=True,
                  all_199_station_values_match_events=True, packaged_font_sha256=font_hashes,
                  all_rendered_glyphs_present_in_both_weights=True,
                  translation_catalog_sha256=sha(catalog), native_executable_sha256=sha(a.exe))
    a.report.parent.mkdir(parents=True, exist_ok=True)
    a.report.write_text(json.dumps(report, ensure_ascii=False, indent=2), 'utf-8')
    print(f'Bilingual native UI verified: {len(names)} views, both languages, real icon picking, restart and packaged fonts')


if __name__ == '__main__':
    main()
