import glob,re,shutil,sys
src,lib=sys.argv[1:3]
s=open(src,encoding='utf-8').read().replace('require("yass_art_','require("./art_')
out=[]
for l in s.split('\n'):
    out.append(l);c=l.split('--')[0].rstrip()
    if re.match(r'\s*(for|while)\b.*\bdo$',c): out.append('STEPS.n += 1')
    elif re.search(r'\bfunction\b[^"]*\)(\s*:\s*[^=]+)?$',c) and not re.search(r'\bend\b',c): out.append('STEPS.n += 2')
open('script.luau','w',encoding='utf-8').write('local STEPS = require("./steps") local vise = require("./visemock") '+'\n'.join(out)+'\nreturn nil\n')
open('steps.luau','w').write('return { n = 0 }\n')
for f in glob.glob(lib+'/yass_art_*.luau'): shutil.copy(f,f[-11:])
p='harness.luau';h=open(p).read()
if 'STEPS.n' not in h:
    h='local STEPS = require("./steps")\nlocal top, top_at, over = 0, 0, 0\n'+h
    a='    hud()\n    t = (os.clock()';assert h.count(a)==1
    h=h.replace(a,'    STEPS.n = 0\n    hud()\n    if STEPS.n > top then top, top_at = STEPS.n, i end\n    t = (os.clock()')
    h=h.replace('print("LIVE", live)','print("LIVE", live, "STEPS", top, "at frame", top_at)')
    open(p,'w').write(h)
