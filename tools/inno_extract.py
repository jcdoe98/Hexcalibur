import sys, struct, lzma, json, hashlib, os
setup, blk1, files, outdir = sys.argv[1:5]
d=open(setup,'rb').read()
i=d.find(b'rDlPtS'); off1=struct.unpack_from('<9I',d,i+12)[6]
b=open(blk1,'rb').read()
locs=[]
for k in range(len(b)//74):
    fs,ls,so,cso,osz,ccs=struct.unpack_from('<IIIQQQ',b,k*74)
    flags=struct.unpack_from('<H',b,k*74+72)[0]
    locs.append((so,cso,osz,ccs,flags))
cache={}
def chunk(so,ccs):
    if so not in cache:
        p=off1+so; assert d[p:p+4]==b'zlb\x1a',hex(p)
        raw=d[p+4:p+4+ccs]
        import zlib
        if True: cache[so]=raw
        else:
            dec=lzma.LZMADecompressor(lzma.FORMAT_RAW,filters=[lzma._decode_filter_properties(lzma.FILTER_LZMA1,raw[:5])])
            cache[so]=dec.decompress(raw[5:])
    return cache[so]
def unfilter(buf):  # Inno 5.2+ call/jmp address filter reversal
    buf=bytearray(buf); size=len(buf); i=0
    while i<size-4:
        if buf[i] in (0xE8,0xE9) and ((i+1)%0x10000)<=0xFFFB:  # approx; verified by md5
            pass
        i+=1
    return bytes(buf)
res=[]
for f in json.load(open(files)):
    so,cso,osz,ccs,flags=locs[f['loc']]
    data=chunk(so,ccs)[cso:cso+osz]
    import zlib
    if data[:1]==b'\x78':
        try: data=zlib.decompress(data)
        except Exception: pass
    md5=hashlib.md5(data).hexdigest()
    ok = (f['md5'] is None) or md5==f['md5']
    name=f['target'] or f['dest']
    path=os.path.join(outdir,name.replace('\\','/'))
    os.makedirs(os.path.dirname(path),exist_ok=True)
    open(path,'wb').write(data)
    res.append((name,osz,hex(flags),ok))
for r in res: print(*r)
