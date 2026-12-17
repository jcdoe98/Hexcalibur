import sys, struct, re, json
d=open(sys.argv[1],'rb').read()
def rs(p):
    n=struct.unpack_from('<I',d,p)[0]; return d[p+4:p+4+n].decode('utf-16le','replace'), p+4+n
out=[]
for m in re.finditer(rb'\{\x00t\x00m\x00p\x00\}\x00/\x00',d):
    p=m.start()-4
    n=struct.unpack_from('<I',d,p)[0]
    if n>400 or n%2: continue
    try:
        dest,q=rs(p); strs=[dest]
        for k in range(8): s,q=rs(q); strs.append(s)
        q+=20
        loc,attr,esz=struct.unpack_from('<iiq',d,q)
    except Exception as e: continue
    bi=strs[8]
    mm=re.search(r"before_install(?:_dependency)?\('([0-9a-f]+)', '([^']+)'",bi)
    out.append(dict(dest=dest,loc=loc,size=esz,target=mm.group(2) if mm else None,md5=mm.group(1) if mm else None))
json.dump(out,open(sys.argv[2],'w'),indent=1)
print(len(out)); 
for o in out: print(o['loc'],o['target'],o['dest'][-12:])
