"""Small deterministic ear clipping for simple OSM building footprints."""
def triangulate(points):
    if len(points)<3:return []
    cross=lambda a,b,c:(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    ids=list(range(len(points)))
    area=sum(points[i][0]*points[(i+1)%len(points)][1]-points[(i+1)%len(points)][0]*points[i][1] for i in ids)
    if area<0:ids.reverse()
    result=[]
    while len(ids)>3:
        for k,b in enumerate(ids):
            a,c=ids[k-1],ids[(k+1)%len(ids)]
            if cross(points[a],points[b],points[c])<=1e-7:continue
            if any(j not in (a,b,c) and min(cross(points[a],points[b],points[j]),cross(points[b],points[c],points[j]),cross(points[c],points[a],points[j]))>=-1e-7 for j in ids):continue
            result.extend([a,b,c]);ids.pop(k);break
        else:return []
    return result+ids
