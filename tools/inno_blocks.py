import sys, struct, lzma, zlib
d=open(sys.argv[1],'rb').read()
i=d.find(b'rDlPtS')
f=struct.unpack_from('<9I',d,i+12)
print('offset table',[hex(x) for x in f])
ver,total,offexe,usize,crcexe,off0,off1,tcrc=f[0],f[1],f[2],f[3],f[4],f[5],f[6],f[7]
print('off0',hex(off0),'off1',hex(off1))
p=off0+64
out=[]
for b in range(2):
    crc,stored,comp=struct.unpack_from('<IIB',d,p); p+=9
    raw=bytearray(); end=p+stored
    while p<end:
        n=min(4096+4,end-p); raw+=d[p+4:p+n]; p+=n
    props=raw[:5]
    dec=lzma.LZMADecompressor(lzma.FORMAT_RAW,filters=[lzma._decode_filter_properties(lzma.FILTER_LZMA1,bytes(props))])
    data=dec.decompress(bytes(raw[5:]))
    print('block',b,'stored',stored,'comp',comp,'out',len(data))
    open(sys.argv[2]+f'/block{b}.bin','wb').write(data)
