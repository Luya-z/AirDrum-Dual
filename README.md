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
