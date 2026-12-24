import sys, csv, time, os
from pathlib import Path
from datetime import datetime
from tkinter import Tk, StringVar, ttk, messagebox
BASE=Path(__file__).resolve().parent
sys.path.insert(0,str(BASE/'vendor'))
import serial
from serial.tools import list_ports
from metrics import evaluate

TASKS={'B2':'按 60 BPM 敲指定次数，最后一击后点结束。','B3':'挥手、走动、放下槌，不主动敲击。满 60 秒自动结束。',
       **{'B4'+s:'用被测槌以相同力度敲 10 次后结束。轻、中、重分别采集。' for s in '轻中重'},
       'B5':'单槌连续快敲，建议持续 5 秒以上。','B6':'双槌同时敲 10 组，每组间隔约 1 秒，然后结束。'}
TITLES=['检出率','误触发','力度分级','滚奏速度','双槌同步']
def stamp():return datetime.now().strftime('%Y%m%d_%H%M%S_%f')
def write(path,rows):
    with path.open('w',encoding='utf-8-sig',newline='') as f:csv.writer(f).writerows(rows)

class App:
    def __init__(self,r):
        self.r=r
        r.title('空气鼓  |  B8 验收')
        r.configure(bg='#f2f6fa')
        st=ttk.Style()
        st.theme_use('clam')
        st.configure('.',font=('Microsoft YaHei UI',10),background='#f2f6fa',foreground='#153249')
        st.configure('TButton',padding=(9,6))
        st.configure('Run.TButton',background='#07675f',foreground='white')
        st.map('Run.TButton',background=[('active','#12544e')])
        st.configure('Treeview',rowheight=34,fieldbackground='white',background='white')
        st.configure('Treeview.Heading',background='#dce7ef',padding=5)
        body=ttk.Frame(r,padding=18);body.pack(fill='both',expand=True)
        def row():
            w=ttk.Frame(body);w.pack(fill='x',pady=4);return w
        def combo(parent,opts,width):
            w=ttk.Combobox(parent,state='readonly',width=width,values=opts)
            if opts:w.current(0)
            w.pack(side='left',padx=4);return w
        def button(parent,label,fn,style='TButton'):
            w=ttk.Button(parent,text=label,command=fn,style=style)
            w.pack(side='left',padx=3);return w
        ttk.Label(row(),text='双槌空气鼓    /    B8 验收',font=('Microsoft YaHei UI',16,'bold')).pack(side='left')
        a=row()
        ttk.Label(a,text='主机端口').pack(side='left')
        self.port=combo(a,[],10)
        button(a,'刷新',self.refresh);self.refresh()
        self.connect=button(a,'连接',self.toggle)
        self.status=StringVar(value='先关闭 Arduino 串口监视器')
        ttk.Label(a,textvariable=self.status).pack(side='left',padx=6)
        a=row()
        ttk.Label(a,text='被测槌').pack(side='left')
        self.hand=combo(a,['L 主槌','R 从槌'],8)
        ttk.Label(a,text='B2 击数').pack(side='left')
        self.n=combo(a,['50','20'],4)
        self.task=combo(a,list(TASKS),7)
        self.task.bind('<<ComboboxSelected>>',lambda e:self.hint.set(TASKS[self.task.get()]))
        button(a,'开始',self.start,'Run.TButton');button(a,'结束',self.stop)
        button(a,'新一轮',self.reset)
        self.hint=StringVar(value=TASKS['B2'])
        ttk.Label(row(),textvariable=self.hint,foreground='#07675f').pack(anchor='w')
        self.live=StringVar(value='等待采集')
        ttk.Label(row(),textvariable=self.live,font=('Microsoft YaHei UI',11,'bold')).pack(anchor='w')
        self.table=ttk.Treeview(body,columns=('k','v','s'),show='headings',height=5)
        for key,title,width in zip('kvs',['指标','本轮结果','判定'],[150,390,90]):
            self.table.heading(key,text=title);self.table.column(key,width=width,anchor='center')
        self.table.pack(fill='x',pady=8)
        a=row();button(a,'导出 CSV',self.export);button(a,'打开记录目录',self.openfolder)
        ttk.Label(a,text='每项结束自动保存，切换被测槌请先点“新一轮”').pack(side='left',padx=6)
        self.ser=None;self.state='idle';self.buf=b''
        self.reset()
        r.protocol('WM_DELETE_WINDOW',self.close)
        r.after(25,self.tick)
    def refresh(self):
        ports=sorted(list_ports.comports(),key=lambda p:(p.vid!=0x303a,p.device))
        self.port['values']=[p.device for p in ports]
        self.port.set(ports[0].device if ports else '')
    def reset(self):
        if self.state!='idle':return
        self.records={};self.files={};self.folder=BASE/'records'/stamp()
        self.hand.configure(state='readonly');self.n.configure(state='readonly')
        self.live.set('等待采集');self.render()
    def render(self):
        scores=evaluate(self.records,self.hand.get()[0],int(self.n.get()))
        self.table.delete(*self.table.get_children())
        rows=[]
        for i,name in enumerate(TITLES,2):
            k=f'B{i}';v,s=scores.get(k,('—','待测'))
            rows.append([k+'  '+name,v,s]);self.table.insert('','end',values=rows[-1])
        return rows
    def openfolder(self):
        self.folder.mkdir(parents=True,exist_ok=True);os.startfile(self.folder)
    def export(self,auto=False):
        self.folder.mkdir(parents=True,exist_ok=True)
        rows=self.render()
        name='summary.csv' if auto else 'report_'+stamp()+'.csv'
        write(self.folder/name,[['被测槌','B2计划击数','指标','结果','判定']]+[[self.hand.get()[0],self.n.get(),*r] for r in rows]+[[],['项目','对应原始日志'],*self.files.items()])
        if not auto:self.openfolder()
    def toggle(self):
        if self.ser:self.disconnect('已断开');return
        try:
            if not self.port.get():raise ValueError('请插入主机并刷新端口')
            self.ser=serial.Serial(self.port.get(),115200,timeout=0,write_timeout=.5)
            self.buf=b'';self.ser.write(b'\nverify off\nlink\n')
            self.connect.configure(text='断开');self.status.set('串口已连接，等待主机状态')
        except Exception as e:self.disconnect(str(e)[:50])
    def disconnect(self,msg):
        if self.ser:
            try:self.ser.write(b'verify off\n')
            except OSError:pass
            self.ser.close()
        self.ser=None;self.state='idle';self.status.set(msg);self.connect.configure(text='连接')
        self.task.configure(state='readonly')
    def close(self):
        self.disconnect('');self.r.destroy()
    def start(self):
        if self.state!='idle':return
        if not self.ser:self.status.set('请先连接主机串口');return
        self.key=self.task.get()
        self.rows=[];self.state='begin';self.clock=time.monotonic()
        self.task.configure(state='disabled')
        self.hand.configure(state='disabled');self.n.configure(state='disabled')
        self.live.set('等待主机确认…')
        try:self.ser.write(b'verify start\n')
        except OSError:self.disconnect('串口写入失败，本次无效')
    def stop(self):
        if self.state!='run':return
        self.state='end';self.clock=time.monotonic()
        try:self.ser.write(b'verify end\n')
        except OSError:self.disconnect('串口写入失败，本次无效')
    def consume(self,line):
        f=line.split(',')
        if line.startswith('ROLE=') and self.state=='idle':
            self.status.set('从机端口，请换主机' if 'SLAVE' in line else
                ('双槌在线' if 'ONLINE' in line else '从槌未连接')+'  /  '+('蓝牙就绪' if 'BLE=READY' in line else '蓝牙等待')+('  /  需校准' if 'heading_valid=0' in line else ''))
        if self.state=='begin' and f[0]=='BEGIN':
            self.origin=int(f[1]);self.state='run';self.clock=time.monotonic()
            if f[2:]!=['1','1']:self.stop()
        elif self.state in ('run','end') and f[0]=='HIT':
            _,hand,t,v,name=f
            if hand not in ('L','R') or not 0<=int(v)<=127 or not name:raise ValueError()
            self.rows.append((hand,(int(t)-self.origin)%2**32,int(v),name))
        elif self.state=='end' and f[0]=='END':
            self.state='idle';self.task.configure(state='readonly')
            if f[2:]!=['1','1']:
                self.live.set('本次无效。检查主机姿态、蓝牙与从槌连接后再测。');return
            duration=(int(f[1])-self.origin)%2**32
            if self.key=='B3':
                if duration<60000:self.live.set('未满 60 秒，本次 B3 无效。');return
                self.rows=[r for r in self.rows if r[1]<60000]
            self.folder.mkdir(parents=True,exist_ok=True)
            file=self.key+'_'+stamp()+'.csv'
            write(self.folder/file,[['HIT',h,(t+self.origin)%2**32,v,name] for h,t,v,name in self.rows])
            self.files[self.key]=file;self.records[self.key]=self.rows
            self.export(True);self.live.set(f'{self.key} 已保存   ·   {len(self.rows)} 条   ·   {duration/1000:.1f} 秒')
        elif self.state in ('run','end') and line:raise ValueError()
    def tick(self):
        try:
            if self.ser:
                self.buf+=self.ser.read(self.ser.in_waiting)
                while b'\n' in self.buf:
                    line,self.buf=self.buf.split(b'\n',1)
                    self.consume(line.decode(errors='replace').strip())
                if self.state!='idle':
                    elapsed=time.monotonic()-self.clock
                    if self.state=='run':
                        left=sum(r[0]=='L' for r in self.rows)
                        last=self.rows[-1] if self.rows else None
                        tail=f'{last[0]}  {last[3]}  力度 {last[2]}' if last else ''
                        self.live.set(f'{self.key}  {elapsed:.1f} 秒    左 {left}   右 {len(self.rows)-left}     {tail}')
                        if self.key=='B3' and elapsed>=60.05:self.stop()
                    elif elapsed>4:self.disconnect('主机未确认，请检查端口与 B8 固件')
        except (OSError,ValueError,IndexError,serial.SerialException) as e:
            self.disconnect('采集或保存异常，请检查串口与目录')
            self.live.set('本次无效  '+str(e)[:55])
        finally:self.r.after(25,self.tick)

if __name__=='__main__':
    root=Tk();app=App(root);root.mainloop()
