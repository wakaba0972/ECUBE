#!/usr/bin/env python3
"""Compare current raster against an unpacked phase1-r2 project (host only)."""
import argparse, os, pathlib, subprocess, tempfile
p=argparse.ArgumentParser();p.add_argument('baseline',type=pathlib.Path,help='Unpacked R2 ECUBE directory');a=p.parse_args()
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='ecube-raster-') as t:
    tmp=pathlib.Path(t);old=tmp/'raster_before';old.mkdir()
    for name in ('LuaRender.h','RasterNoise.h'):
        source=(a.baseline/'ECUBE_Engine'/name).read_text()
        (old/name).write_text(source.replace('#pragma once\n','',1))
    exe=tmp/'raster_equivalence'
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++11','-O2','-I',str(root/'ECUBE_Engine'),'-I',str(tmp),str(root/'tests/host/raster_equivalence.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
