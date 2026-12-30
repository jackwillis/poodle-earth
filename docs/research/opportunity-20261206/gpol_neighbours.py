# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# Research helper (2026-12-06 opportunity investigation): list land neighbours implied by exactly
# shared ring edges in a GPOL v1 pack. Usage: python3 -I gpol_neighbours.py data/countries.gpol [snap]
import struct, sys, collections, math
b=open(sys.argv[1],'rb').read()
magic,ver,flags,nc,nr,npt,nt,res,crc=struct.unpack_from('<4sHHIIIIII',b,0)
off=32
C=[struct.unpack_from('<4I',b,off+16*i) for i in range(nc)]; off+=16*nc
R=[struct.unpack_from('<4I',b,off+16*i) for i in range(nr)]; off+=16*nr
P=[struct.unpack_from('<2i',b,off+8*i) for i in range(npt)]; off+=8*npt
T=b[off:off+nt]
names=[T[c[2]:c[2]+c[3]].decode() for c in C]
tol=int(sys.argv[2]) if len(sys.argv)>2 else 0
def q(p): return (p[0]//tol, p[1]//tol) if tol else p
edges=collections.defaultdict(set); verts=collections.defaultdict(set)
for ci,c in enumerate(C):
  for r in range(c[0],c[0]+c[1]):
    f,n,h,par=R[r]
    for k in range(n):
      a=q(P[f+k]); bb=q(P[f+(k+1)%n])
      if a!=bb: edges[frozenset((a,bb))].add(ci)
      verts[a].add(ci)
pairs=collections.Counter()
for e,s in edges.items():
  if len(s)>1:
    for x in s:
      for y in s:
        if x<y: pairs[(x,y)]+=1
vpairs=set()
for v,s in verts.items():
  if len(s)>1:
    for x in s:
      for y in s:
        if x<y: vpairs.add((x,y))
nb=collections.defaultdict(list)
for (x,y),k in pairs.items(): nb[x].append(names[y]); nb[y].append(names[x])
print("countries",nc,"with nbrs",len(nb),"pairs",len(pairs))
vonly=[(names[x],names[y]) for x,y in vpairs if (x,y) not in pairs]
print("vertex-only pairs:",vonly)
for i in range(nc): print(f"{names[i]}|{len(nb[i])}|{', '.join(sorted(nb[i]))}")
