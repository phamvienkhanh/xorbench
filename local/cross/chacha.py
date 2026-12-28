import subprocess,random,itertools
from concurrent.futures import ThreadPoolExecutor
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
cnt=itertools.count(2*10**7)
def f(b): p=f'work/{next(cnt)}'; open(p,'wb').write(b); return p
def node(n,*i): return subprocess.run(['./drive',n,'--',*map(f,i)],capture_output=True,text=True).stdout.split('\n')
def one(i):
    r=random.Random(i); d,k,n,a=r.randbytes(r.randint(0,3000)),r.randbytes(32),r.randbytes(12),r.randbytes(r.randint(0,100))
    z=ChaCha20Poly1305(k).encrypt(n,d,a); e=node('ChaCha20 Encrypt',d,k,n,a); g=node('ChaCha20 Decrypt',z[:-16],k,n,a,z[-16:])
    return e[0]+e[1]==z.hex() and g[0]==d.hex()
with ThreadPoolExecutor(4) as ex: r=list(ex.map(one,range(200)))
print('chacha',len(r),'ok',sum(r))
