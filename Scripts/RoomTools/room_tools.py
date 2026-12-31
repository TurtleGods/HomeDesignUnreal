"""Offline worker. Only returns measurements and coordinate suggestions, never actions."""
import base64
import json
import math
import sys
from pathlib import Path


def measure(encoded):
    import cv2
    import numpy as np
    image = cv2.imdecode(np.frombuffer(base64.b64decode(encoded), np.uint8), cv2.IMREAD_COLOR)
    if image is None:
        raise ValueError("invalid JPEG")
    h, w = image.shape[:2]
    image = cv2.resize(image, (160, max(1, min(320, round(160*h/w)))), interpolation=cv2.INTER_AREA)
    gray = cv2.cvtColor(image, cv2.COLOR_BGR2GRAY)
    pixels = image.reshape(-1, 3).astype(np.float32)
    cv2.setRNGSeed(17)
    _, labels, colors = cv2.kmeans(pixels, 6, None, (3, 18, .5), 2, cv2.KMEANS_PP_CENTERS)
    palette = []
    for index, count in sorted(enumerate(np.bincount(labels.ravel())), key=lambda t: -t[1]):
        color = '#%02x%02x%02x' % tuple(colors[index][::-1].round().astype(int))
        palette.append(f"{color} {count/len(pixels):.0%}")
    # Small saturated accents can disappear into large neutral clusters.
    hue, sat, value = cv2.split(cv2.cvtColor(image, cv2.COLOR_BGR2HSV))
    mask = (sat >= 105) & (value >= 55)
    bins = hue // 10
    counts = np.bincount(bins[mask], minlength=18)
    accents = []
    for i in counts.argsort()[::-1][:3]:
        if counts[i] < image.shape[0]*image.shape[1]*.003:
            break
        rgb = np.median(image[mask & (bins == i)], axis=0)[::-1].astype(int)
        accents.append('#%02x%02x%02x' % tuple(rgb))
    return dict(palette=palette, small_accents=accents, median_luma=int(np.median(gray)),
                contrast=round(float(gray.std())), edge_percent=round(float(100*cv2.Canny(gray, 60, 140).mean()/255), 1))


def solve(scene):
    solution = _solve(scene, 400)
    if solution['status'] == 'blocked':
        # Only widen the search if the original neighbourhood is provably infeasible.
        solution = _solve(scene, 800)
    return solution


def _solve(scene, radius):
    from ortools.sat.python import cp_model
    model = cp_model.CpModel()
    xs, zs, costs, pieces = [], [], [], []
    for index, obj in enumerate(scene['pieces']):
        x, z, width, depth = obj['box']
        # Millimetres, with conservative outward rounding of half extents.
        x, z = round(x*10), round(z*10)
        w, d = math.ceil(width*5), math.ceil(depth*5)
        if not (0 < w <= 20000 and 0 < d <= 20000):
            return dict(status='invalid')
        left, top, right, bottom = (round(v*10) for v in obj['room'])
        bounds = [(max(left+w,x-radius),min(right-w,x+radius)), (max(top+d,z-radius),min(bottom-d,z+radius))]
        if any(lo > hi for lo, hi in bounds):
            return dict(status='blocked')
        a, b = (model.new_int_var(lo, hi, f'p{index}_{i}') for i, (lo,hi) in enumerate(bounds))
        for axis, origin in ((a,x),(b,z)):
            cost = model.new_int_var(0,radius,'delta')
            model.add_abs_equality(cost,axis-origin)
            costs.append(cost)
        xs.append(model.new_fixed_size_interval_var(a-w,2*w,'width'))
        zs.append(model.new_fixed_size_interval_var(b-d,2*d,'depth'))
        for rect in scene['fixed']:
            l,t,r,u = (round(v*10) for v in rect)
            if x+w+radius <= l or x-w-radius >= r or z+d+radius <= t or z-d-radius >= u:
                continue
            sides = [model.new_bool_var('clear') for _ in range(4)]
            for constraint, side in zip((a+w<=l, a-w>=r, b+d<=t, b-d>=u), sides):
                model.add(constraint).only_enforce_if(side)
            model.add_bool_or(sides)
        pieces.append((obj['index'],a,b,x,z))
    if not pieces:
        return dict(status='none')
    model.add_no_overlap_2d(xs,zs)
    model.minimize(sum(costs))
    solver = cp_model.CpSolver()
    solver.parameters.max_time_in_seconds = 1.5
    solver.parameters.num_search_workers = 1
    status = solver.solve(model)
    if status not in (cp_model.OPTIMAL, cp_model.FEASIBLE):
        return dict(status='blocked' if status == cp_model.INFEASIBLE else 'timeout')
    return dict(status='ok', moves=[dict(index=i,x=solver.value(a)/10,z=solver.value(b)/10)
                for i,a,b,x,z in pieces if (solver.value(a),solver.value(b)) != (x,z)])


def run(job):
    script = Path(__file__).resolve()
    if 'scene' in job:
        sys.path.insert(0,str(script.parent))
        import design_agent
        if 'place' in job:
            # Relations in, coordinates out. The scene is only read.
            import placement
            ask = job['place']
            area = placement.space(job['scene']['Items'], ask['floors'], ask.get('movable', ()))
            if 'pieces' not in ask:
                return dict(space=placement.describe(area))
            result = placement.place(area, ask['pieces'])
            return dict(space=placement.describe(area), result=result, changes=placement.changes(result))
        if 'compile' in job:
            import zone_design
            return zone_design.compile_zone(job)
        if 'inspect' in job:
            return design_agent.inspect(job)
        if 'original' in job:
            return design_agent.audit(job)
    if 'images' in job or 'catalog' in job:
        result = {'measurements':[measure(im) for im in job.get('images', [])]}
        if 'catalog' in job:
            try:
                # UE starts this file with -I, so only add the project's script folder.
                script = Path(__file__).resolve()
                sys.path.insert(0, str(script.parent))
                from visual_library import library
                result.update(library(job,script.parents[2]/'Saved'))
            except Exception as error:
                result['libraryError'] = type(error).__name__
        if 'scene' in job:
            design_agent.brief(job,result)
            # Removing, moving or changing a piece is not a zone design: it goes to the single request that answers with actions.
            if job.get('design') and not result.get('edit'):
                import zone_design
                result['design'] = zone_design.context(dict(job,candidates=result.get('candidates',[]),pieces=result.get('pieces',[])))
        return result
    return solve(job)


if __name__ == '__main__':
    request = Path(sys.argv[1])
    result = run(json.loads(request.read_text(encoding='utf-8-sig')))
    request.with_suffix('.out').write_text(json.dumps(result), encoding='utf8')
