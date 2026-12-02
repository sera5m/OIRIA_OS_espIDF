#!/usr/bin/env python3
"""Convert a minimal SVG (rects) to msvg CBOR and back.
Full path support is a follow-up; this handles the common icon case.
"""
import sys, cbor2, xml.etree.ElementTree as ET

def svg_to_msvg(svg_path, out_path):
    tree = ET.parse(svg_path)
    root = tree.getroot()
    ns = {"svg": "http://www.w3.org/2000/svg"}
    w = float(root.get("width", "100").rstrip("px"))
    h = float(root.get("height", "100").rstrip("px"))
    ops = []
    for el in root.iter():
        tag = el.tag.split("}")[-1]
        if tag == "rect":
            ops.append({
                "c": 5,
                "x": float(el.get("x", 0)),
                "y": float(el.get("y", 0)),
                "w": float(el.get("width", 0)),
                "h": float(el.get("height", 0)),
                "f": int(el.get("fill", "#000000").lstrip("#"), 16) if el.get("fill","").startswith("#") else 0,
            })
    doc = {"w": w, "h": h, "ops": ops}
    with open(out_path, "wb") as f:
        f.write(cbor2.dumps(doc))
    print(f"wrote {out_path} ({len(ops)} ops)")

if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("usage: svg_to_msvg.py in.svg out.msvg")
        sys.exit(1)
    svg_to_msvg(sys.argv[1], sys.argv[2])
