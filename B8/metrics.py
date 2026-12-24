"""B8. Each input tuple contains stick, milliseconds since BEGIN, velocity, name."""
from statistics import mean

def evaluate(records, hand, n):
    out = {}
    def report(k, detail, ok=None):
        out[k] = (detail, '待测' if ok is None else ('通过' if ok else '未通过'))
    def select(k):
        return sorted((r for r in records.get(k,[]) if r[0]==hand),key=lambda r:r[1])
    a = select('B2')
    dt = [y[1]-x[1] for x,y in zip(a,a[1:])]
    dup = sum(t<300 for t in dt)
    miss = sum(max(0,(t+500)//1000-1) for t in dt)
    if 'B2' in records:
        rate = max(0,(n-miss)/n)
        detail = f'{len(a)} 条，间隔漏 {miss}，重复 {dup}'
        if len(a)-dup+miss != n:
            report('B2',detail+'，总数不符，请复测')
        else:
            report('B2',f'{rate:.1%}  ·  '+detail, rate>=.9)
    if 'B3' in records:
        count = len(records['B3'])
        report('B3', f'60 秒 {count} 次 + B2 重复 {dup} 次' if a else f'60 秒 {count} 次，待 B2',
               count+dup<=3 if out.get('B2',('','待测'))[1]!='待测' else None)
    levels=[select('B4'+c) for c in '轻中重']
    if any('B4'+c in records for c in '轻中重'):
        if all(len(v)==10 for v in levels):
            x,y,z=[mean(r[2] for r in v) for v in levels]
            report('B4',f'均值  轻 {x:.1f}  中 {y:.1f}  重 {z:.1f}',x<y<z)
        else:
            report('B4','  '.join(f'{c} {len(v)}/10' for c,v in zip('轻中重',levels))+'  各需 10 条')
    a=select('B5')
    if 'B5' in records:
        if len(a)>1 and a[-1][1]>a[0][1]:
            hz=(len(a)-1)*1000/(a[-1][1]-a[0][1])
            report('B5',f'{hz:.2f} 次/秒  ·  {len(a)} 击',hz>=4)
        else: report('B5','有效时间间隔不足')
    if 'B6' in records:
        left,right=[sorted(r[1] for r in records['B6'] if r[0]==h) for h in 'LR']
        i=j=pairs=0
        while i<len(left) and j<len(right):
            diff=left[i]-right[j]
            if abs(diff)<=50:
                pairs+=1
                i+=1
                j+=1
            elif diff<0:i+=1
            else:j+=1
        detail=f'{pairs}/10 对  ·  左 {len(left)}  右 {len(right)}'
        if max(len(left),len(right))>10: report('B6',detail+'，超出 10 击，请复测')
        else: report('B6',detail,pairs>=8)
    return out
