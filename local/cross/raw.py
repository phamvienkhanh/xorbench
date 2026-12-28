import subprocess,os,itertools
from concurrent.futures import ThreadPoolExecutor
from cryptography.hazmat.primitives import hashes,serialization as ser,padding
from cryptography.hazmat.primitives.asymmetric import ec,utils
cnt=itertools.count(3*10**7)
def f(b): p=f'work/{next(cnt)}'; open(p,'wb').write(b); return p
def node(n,ch,*i): return bytes.fromhex(subprocess.run(['./drive',n,*ch,'--',*map(f,i)],capture_output=True,text=True).stdout.split('\n')[0])
C=[ec.SECP256R1,ec.SECP384R1,ec.SECP521R1,ec.SECP224R1,ec.SECP256K1,ec.BrainpoolP256R1,ec.BrainpoolP384R1,ec.BrainpoolP512R1]
def one(j):
    c,i=j; k=ec.generate_private_key(c()); m=os.urandom(i*7); n=(k.curve.key_size+7)//8
    pr=k.private_bytes(ser.Encoding.PEM,ser.PrivateFormat.PKCS8,ser.NoEncryption()); pu=k.public_key().public_bytes(ser.Encoding.PEM,ser.PublicFormat.SubjectPublicKeyInfo)
    s=node('ECDSA Sign',['Hash=SHA-384','Format=Raw r || s'],m,pr); k.public_key().verify(utils.encode_dss_signature(int.from_bytes(s[:n],'big'),int.from_bytes(s[n:],'big')),m,ec.ECDSA(hashes.SHA384()))
    r,t=utils.decode_dss_signature(k.sign(m,ec.ECDSA(hashes.SHA384()))); return len(s)==2*n and node('ECDSA Verify',['Hash=SHA-384','Format=Raw r || s'],m,r.to_bytes(n,'big')+t.to_bytes(n,'big'),pu)==b'\x01'
def pads(i):
    d=os.urandom(i); p=padding.PKCS7(128).padder(); return node('Pad',['Scheme=PKCS#7'],d)==p.update(d)+p.finalize()
with ThreadPoolExecutor(6) as ex: r=list(ex.map(one,[(c,i) for c in C for i in range(12)])); q=list(ex.map(pads,range(1,60)))
print('raw',sum(r),'/',len(r),'pad',sum(q),'/',len(q))
