import re,collections,sys
sys.setrecursionlimit(10000)
def load(p):
    fr={};calls=collections.defaultdict(set);ind=set();f=None;names={}
    for l in open(p,errors='replace'):
        m=re.match(r'^([0-9a-f]{8}) <(.+)>:$',l)
        if m: f=int(m[1],16); names[f]=m[2]; fr[f]=0; continue
        if f is None: continue
        c=l.rstrip('\n').split('\t')
        if len(c)<3: continue
        op=c[2].strip(); a=c[3].strip() if len(c)>3 else ''
        if op.startswith('push') or op.startswith('stmdb') and a.startswith('sp!'):
            r=a[a.index('{')+1:a.index('}')]; n=0
            for x in r.split(','):
                x=x.strip()
                if '-' in x: p1,p2=x.split('-'); n+=int(p2[1:])-int(p1[1:])+1
                else: n+=1
            fr[f]+=4*n
        elif op=='vpush': fr[f]+=8*max(1,a.count('d'))
        elif op in('sub','subw','sub.w') and a.startswith('sp,'):
            m=re.search(r'sp, (?:sp, )?#(\d+)',a)
            if m: fr[f]+=int(m[1])
        elif ', #-' in a and '[sp' in a and ']!' in a: fr[f]+=int(re.search(r'#-(\d+)',a)[1])
        m=re.match(r'([0-9a-f]{8}) <([^>]+)>',a)
        if m and re.match(r'(bl|b(\.[wn])?|b(eq|ne|cc|cs|hi|ls|lt|gt|le|ge|mi|pl)(\.[wn])?|cb)',op):
            t=int(m[1],16)
            if '+' not in m[2] and t!=f: calls[f].add((t,op=='bl'))
        if op=='blx' or op=='bx' and a!='lr': ind.add(f)
        if op=='ldr.w' and a.startswith('pc, [pc'): calls[f].add(('ven',f))
        if op=='.word' and ('ven',f) in calls[f]:
            calls[f].discard(('ven',f)); calls[f].add((int(a.split()[0],16)&~1,False))
    return names,fr,calls,ind
def analyse(v):
    names,fr,calls,ind=load(f'build/{v}/letni-pc.dis')
    memo={}
    def d(f,seen=()):
        if f in memo: return memo[f]
        if f in seen: return (0,['(rec)'])
        best=(0,[])
        for t,_ in calls.get(f,()):
            if t in fr:
                x=d(t,seen+(f,))
                if x[0]>best[0]: best=x
        r=(fr[f]+best[0],[f'{names[f]}:{fr[f]}'+('*' if f in ind else '')]+best[1]); memo[f]=r; return r
    by=collections.defaultdict(list)
    for a,n in names.items(): by[n].append(a)
    print('==',v)
    for n in ['main','letnipc_run','pc_run','cpui386_step','cpu_exec1','ide_ioport_write','ide_data_readw','ide_data_readl','ide_data_read','pc_disk_read','drives_read','drives_write','f_read','f_write','f_lseek','disk_read','sd_read_blocks','tuh_task_ext','tuh_int_handler','hcd_int_handler','dma_irq','isr_nmi','shell_poll','usbkbd_poll','system_poll','video_update','draw_status','letnipc_start','stage_hold','snprintf','vsnprintf','_vsnprintf','usbmsc_poll','audio_irq','hidmouse_parse']:
        for a in by.get(n,[]): x=d(a); print(f'{n:18}{x[0]:6}  '+' > '.join(x[1])[:330])
analyse(sys.argv[1])
