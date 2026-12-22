"""Mux UE PNG capture packets to APNG, preserving their compressed image data."""
from pathlib import Path
from struct import pack,unpack
from zlib import crc32
root=Path(__file__).resolve().parent
def chunks(data):
    pos=8
    while pos<len(data):
        size,kind=unpack('>I4s',data[pos:pos+8])
        body=data[pos+8:pos+8+size]
        pos+=12+size
        assert crc32(kind+body)==unpack('>I',data[pos-4:pos])[0]
        yield kind,body
        if kind==b'IEND':break
def packet(kind,data):
    return pack('>I',len(data))+kind+data+pack('>I',crc32(kind+data))
for label in ['Hit','Retro','Success','SuccessRetro']:
    seq=0
    timeline=sorted((int(f.stem.split('_')[1]),f) for f in (root/'FramesManual').glob(label+'_*.png'))
    assert len(timeline)>=19
    timeline=timeline[1:] # begin at 10 ms; skip blendable initialization frame
    for i,(time,f) in enumerate(timeline):
        data=f.read_bytes()
        parts=list(chunks(data))
        if i==0:
            head=parts[0][1]
            out=data[:8]+packet(b'IHDR',head)+packet(b'acTL',pack('>II',len(timeline),0))
        assert parts[0][1]==head
        dt=timeline[i+1][0]-time if i+1<len(timeline) else 350
        out+=packet(b'fcTL',pack('>IIIIIHHBB',seq,512,384,0,0,dt,1000,0,0))
        seq+=1
        for kind,body in parts:
            if kind==b'IDAT':
                if i==0:out+=packet(kind,body)
                else:
                    out+=packet(b'fdAT',pack('>I',seq)+body)
                    seq+=1
    out+=packet(b'IEND',b'')
    assert sum(k==b'fcTL' for k,b in chunks(out))==len(timeline)
    (root/(label+'.apng')).write_bytes(out)


