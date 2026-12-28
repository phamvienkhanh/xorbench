import pathlib
def sub(path,*pairs):
    p=pathlib.Path(path); s=p.read_text()
    for o,n in pairs:
        assert s.count(o)==1,(path,s.count(o),o); s=s.replace(o,n)
    p.write_text(s)
def spec(text):
    p=pathlib.Path("docs/SPEC"); p.write_text(p.read_text().rstrip("\n")+"\n\n"+text.strip("\n")+"\n")
