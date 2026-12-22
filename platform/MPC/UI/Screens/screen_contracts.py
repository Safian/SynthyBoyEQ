"""Shared screen binding reader and native layout composition."""
import json
from pathlib import Path
import re

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
TABS = ("EQ", "DYNAMIC", "ANALYZER", "STEREO", "OUTPUT")

def contracts(page):
    directory = HERE / page
    rows = re.findall(r'^\| \x60([^\x60]+)\x60 \| \[([^]]+)\]\([^)]+\) \| \[parameters\]\(([^)]+)\)', (directory / "bindings.md").read_text(), re.M)
    result, cache = {}, {}
    for key, owner, relative in rows:
        path = (directory / relative).resolve()
        expected = (ROOT / "modules" / owner / "parameters.json").resolve()
        if path != expected:
            raise ValueError(f"Incorrect owner: {owner}/{key}")
        if path not in cache:
            cache[path] = json.loads(path.read_text())
        data = cache[path]
        if key not in data or (owner, key) in result:
            raise ValueError(f"Invalid contract: {owner}/{key}")
        result[owner, key] = {"path": relative, "status": data[key]["status"]}
    return result

def extent(definition):
    right = bottom = 0
    for part in definition["componentsData"]:
        bounds = part["bounds"]
        if bounds["boundsType"] != "Absolute":
            raise ValueError("Non-absolute fragment bounds")
        x, y, w, h = map(int, bounds["bounds"].split())
        if min(x, y) < 0 or min(w, h) <= 0:
            raise ValueError("Invalid fragment geometry")
        right, bottom = max(right, x+w), max(bottom, y+h)
    if not right or not bottom:
        raise ValueError("Empty fragment")
    return right, bottom

def layout(page, fragments, rows, plot_layers, canvas=(1280,628), gap=12):
    width,height=canvas
    known=contracts(page)
    controls=[]
    row_heights=[max(extent(fragments[kind])[1] for _,kind,_,_ in row) for row in rows]
    plot_height=height-sum(row_heights)-gap*(len(rows)+2)
    if plot_height<height/3:
        raise ValueError(f"Plot area too small: {page}")
    y=plot_height+2*gap
    for row,hrow in zip(rows,row_heights):
        x=gap
        for label,kind,owner,key in row:
            w,h=extent(fragments[kind])
            if x+w>width-gap or y+h>height-gap:
                raise ValueError(f"Control exceeds {page}: {label}")
            controls.append({"label":label,"fragment":kind,"owner":owner,"key":key,
                "rect":[x,y,w,h],"contract":known[owner,key],"hostHandle":None,
                "availability":{"TBD":"unresolved","deferred":"deferred"}.get(known[owner,key]["status"],"unbound")})
            x+=w+gap
        y+=hrow+gap
    return {"canvas":list(canvas),"plot":{"rect":[gap,gap,width-2*gap,plot_height],
        "layers":plot_layers},"controls":controls}

def export_layout(compose, description):
    import argparse
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("fragments", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    result = compose(json.loads(args.fragments.read_text()))
    with args.output.open("x") as stream:
        json.dump(result, stream, indent=2)
        stream.write("\n")
