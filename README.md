# AirDrum Dual · 双槌空气鼓

两根 ESP32-S3 鼓槌各自检测姿态、下挥动作和力度。从槌通过 ESP-NOW 向主槌发送鼓位和力度，主槌用蓝牙 MIDI 连接库乐队。手机只需连接一个设备。

## 烧录

使用 Arduino IDE，开发板包为 ESP32 Arduino 3.3.10-cn。已用 ESP32S3 Dev Module 编译，板型 N16R8，Flash 16 MB，PSRAM OPI，USB CDC On Boot Enabled。保留已保存的校准和音色时关闭 Erase All Flash Before Sketch Upload。

| 鼓槌 | 工程 | 作用 |
| --- | --- | --- |
| 左手 | [AirDrum_Master](AirDrum_Master/AirDrum_Master.ino) | 处理两槌敲击，广播 AirDrum-Dual |
| 右手 | [AirDrum_Slave](AirDrum_Slave/AirDrum_Slave.ino) | 发送敲击事件 |

每块板连接一只 MPU6050 或 MPU6500，SDA 为 GPIO8，SCL 为 GPIO9，地址为 0x68。分别打开对应目录的 .ino 上传，保留同目录的头文件。两板使用 ESP-NOW 信道 6，不需要路由器。多组同场使用时，各组应在两份 DrumLink.h 中设置组内相同、组间不同的 group。组号仅用于过滤，通信未加密。

## 连接和校准

1. 两槌水平朝前静止开机。在库乐队选择中国打击乐，连接蓝牙 MIDI 设备 AirDrum-Dual。
2. 串口选 115200 和换行。发 `link` 查看 ESP-NOW=ONLINE 和 BLE=READY。在从槌分两行发 `slot 14` 和 `test` 试听大鼓。
3. 每根槌分别水平朝前静止发 `c`。抬高约 30° 停稳发 `up`，压低约 30° 停稳发 `down`。上下校准保存后可复用。偏航漂移或姿态失效时回正发 `c`。
4. 左右五列分别朝左 90°、左 45°、正前、右 45°、右 90°。先稳定指向约 0.1 秒，再向下挥动。上抬用于选择音区。默认下挥至少 3°，并满足制动条件才触发。

| 层 | 左 | 左前 | 中 | 右前 | 右 |
| --- | --- | --- | --- | --- | --- |
| 上 | 木鱼 1 | 木鱼 2 | 木鱼 3 | 木鱼 4 | 木鱼 5 |
| 中 | 大锣 | 小锣 | 大鼓 | 大钹 | 小钹 |
| 下 | 鼓 1 | 鼓 2 | 鼓 3 | 鼓 4 | 鼓 5 |

主槌用 `list` 查看音符映射。主槌串口发送 `verify on` 可仅输出标准敲击记录，发送 `verify off` 恢复调试。记录示例为 `HIT,R,12592,120,RIGHT_CYMBAL`。时间取自主槌毫秒时钟，含从槌无线传输耗时。记录表示已提交 MIDI，实际出声需另行确认。


## B8 验收软件

本目录保留实验时使用的 Python 脚本和 Windows 启动文件。运行环境为 Windows、Python 3.12（含 Tk）和 pySerial 3.5。在仓库根目录安装依赖并启动程序。

```powershell
python -m pip install -r B8/requirements.txt
python -B B8/verify.py
```

也可以在安装依赖后双击 B8/启动验收.cmd。将两槌水平放稳，主机用 USB 接电脑，关闭 Arduino 串口监视器，选择主机端口并连接。确认蓝牙 MIDI 与从机均已就绪。测试中保持两槌通电。软件自动发送 verify start 和 verify end，等待主机确认后再开始动作。

| 项目 | 采集方法 | 统计方法 |
| --- | --- | --- |
| B2 | 60 BPM 单槌，按所选 20 或 50 击完成，不补敲 | 按相邻间隔推算漏击，总数核对不符提示复测 |
| B3 | 不主动敲击，挥手、走动、放下，60 秒自动停止 | 两槌记录数加同轮 B2 的重复次数 |
| B4 | 轻、中、重分别采集，每档 10 击 | 比较三档 velocity 均值 |
| B5 | 单槌连续快速敲击 | 用首末时间差计算每秒击数 |
| B6 | 双手齐敲 10 组 | 两槌时间差不超过 50 ms，每条只配对一次 |

除 B3 外，完成后手动点结束。本轮被测槌固定，换手前先导出再点新一轮。每项结束自动写入 B8/records/ 下的本轮目录。导出 CSV 会另存汇总，逐击数据见同目录各项原始 CSV。B3 零事件时对应原始文件为空。测试软件曾出现主机确认超时，未确认的项目需重新连接后复测。日志无法直接测量 B7 实际发声延迟。
