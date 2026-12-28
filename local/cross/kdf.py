import subprocess,os,hashlib,hmac,itertools,base64,random,time
from concurrent.futures import ThreadPoolExecutor
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from cryptography.hazmat.primitives.kdf.argon2 import Argon2id
W='work'; cnt=itertools.count(10**7); bad=[]; n=[0]
def f(b):
    if b is None: return '-'
    p=f'{W}/{next(cnt)}'; open(p,'wb').write(b if isinstance(b,bytes) else str(b).encode()); return p
def node(name,ch,*ins):
    r=subprocess.run(['./drive',name,*ch,'--',*[f(x) for x in ins]],capture_output=True,text=True)
    return 'ERR '+r.stdout+r.stderr if r.stdout.startswith('ERR') or r.returncode else bytes.fromhex(r.stdout.split('\n')[0])
def ck(c,w):
    n[0]+=1
    if not c: bad.append(w)
def kdf(alg,h,secret,salt,info=None,it=None,N=None,r=None,p=None,passes=None,mem=None,lanes=None,length=32):
    return node('KDF',['Algorithm='+alg,'Hash='+h],secret,salt,info,it,N,r,p,passes,mem,lanes,length)
H={'SHA-1 (legacy)':('sha1',hashes.SHA1),'SHA-256':('sha256',hashes.SHA256),'SHA-384':('sha384',hashes.SHA384),'SHA-512':('sha512',hashes.SHA512)}
x=bytes.fromhex
def rfc():
    ck(kdf('HKDF','SHA-256',b'\x0b'*22,x('000102030405060708090a0b0c'),x('f0f1f2f3f4f5f6f7f8f9'),length=42)==x('3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865'),'rfc5869-1')
    ck(kdf('PBKDF2','SHA-256',b'passwd',b'salt',it=1,length=64)==hashlib.pbkdf2_hmac('sha256',b'passwd',b'salt',1,64),'rfc7914 pbkdf2')
    ck(kdf('PBKDF2','SHA-1 (legacy)',b'password',b'salt',it=4096,length=20)==x('4b007901b765489abead49d926f721d065a429c1'),'rfc6070')
    ck(kdf('scrypt','SHA-256',b'password',b'NaCl',N=1024,r=8,p=16,length=64)==x('fdbabe1c9d3472007856e7190d01e9fe7c6ad7cbc8237830e77376634b3731622eaf30d92e22a3886ff109279d9830dac727afb94a83ee6d8360cbdfa2cc0640'),'rfc7914 scrypt')
    ck(kdf('Argon2id','SHA-256',b'password',b'somesalt',passes=2,mem=65536,lanes=1,length=32)==x('09316115d5cf24ed5a15a31a3ba326e5cf32edc24702987c02b6566f61913cf7'),'phc argon2id')
def rnd(i):
    r=random.Random(i); b=lambda lo,hi:r.randbytes(r.randint(lo,hi)); hn=r.choice(list(H)); hl,hc=H[hn]; L=r.randint(1,200)
    s,t,inf=b(0,90),b(0,70),b(0,60)
    if s or t:
        ck(kdf('HKDF',hn,s,t,inf,length=L)==HKDF(hc(),L,t,inf).derive(s),f'hkdf {i}')
        k=r.randint(1,3000); ck(kdf('PBKDF2',hn,s,t,it=k,length=L)==hashlib.pbkdf2_hmac(hl,s,t,k,L),f'pbkdf2 {i}')
        N,R,P=2**r.randint(1,12),r.randint(1,10),r.randint(1,4)
        if N<2**(16*R): ck(kdf('scrypt',hn,s,t,N=N,r=R,p=P,length=L)==hashlib.scrypt(s,salt=t,n=N,r=R,p=P,dklen=L,maxmem=2**30),f'scrypt {i} {N,R,P}')
    la=r.randint(1,4); m=r.randint(8*la,3000); pa=r.randint(1,4); t=b(8,40); L=max(L,4)
    ck(kdf('Argon2id',hn,s,t,passes=pa,mem=m,lanes=la,length=L)==Argon2id(salt=t,length=L,iterations=pa,lanes=la,memory_cost=m).derive(s),f'argon {i}')
def enc(i):
    r=random.Random(i); d=r.randbytes(r.randint(0,5000))
    for fm,e in (('Base64',base64.b64encode(d)),('Base64URL',base64.urlsafe_b64encode(d).rstrip(b'=')),('Hex',d.hex().encode())):
        ck(node('Encode',['Format='+fm],d)==e,f'enc {fm} {i}'); ck(node('Decode',['Format='+fm],e)==d,f'dec {fm} {i}')
with ThreadPoolExecutor(8) as ex: fs=[ex.submit(rfc)]+[ex.submit(rnd,i) for i in range(150)]+[ex.submit(enc,i) for i in range(60)]
for q in fs:
    if q.exception(): bad.append(repr(q.exception()))
print('checks',n[0],'bad',len(bad),bad[:12])
