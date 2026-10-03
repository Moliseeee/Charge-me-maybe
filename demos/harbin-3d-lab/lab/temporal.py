"""Declared hourly flow scenario, preserving every original batch's count and energy.

Weights are exhibition assumptions, not fitted Harbin arrival observations. Each
child keeps the original vehicle class, dwell duration and energy per request.
"""
import math


def profile(kind):
    if kind == 'day':
        hours = range(6, 19)
        weight = lambda h: math.exp(-.5*((h-9)/2)**2)+.35*math.exp(-.5*((h-14)/2.5)**2)
    elif kind == 'night':
        hours = list(range(6))+list(range(18, 24))
        weight = lambda h: math.exp(-.5*(min(abs(h-21),24-abs(h-21))/2.8)**2)+.04
    elif kind == 'taxi':
        hours = range(6, 24)
        weight = lambda h: .12+math.exp(-.5*((h-8)/2)**2)+1.35*math.exp(-.5*((h-17)/2.5)**2)
    else:
        hours = (4, 5, 6)
        weight = lambda h: 2. if h == 5 else 1.
    weights = [(h, weight(h)) for h in hours]
    total = sum(w for _, w in weights)
    return [(h, w/total) for h, w in weights]


def spread_requests(requests):
    children = []
    for original in requests:
        kind = ('fleet' if original['g']=='fleet' else 'taxi' if original['g']=='taxi'
                else 'night' if original['id'].endswith('_night') else 'day')
        parts = profile(kind)
        remainder = original['count']
        for i, (hour, share) in enumerate(parts):
            row = dict(original)
            row['id'] = f"{original['id']}_h{hour:02d}"
            row['arr'] = original['day']*48+hour*2
            row['dep'] = row['arr']+original['dep']-original['arr']
            row['count'] = original['count']*share if i<len(parts)-1 else remainder
            remainder -= row['count']
            row['origin_batch'] = original['id']
            row['origin_batch_count'] = original['count']
            row['source'] = 'declared hourly exhibition profile; original daily counts and kWh conserved'
            children.append(row)
    return children
