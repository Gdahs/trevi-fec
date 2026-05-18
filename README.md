# Trevi-FEC（IVCL）

本项目基于[trevi框架](https://github.com/MonadicLabs/trevi)修改

由福州大学物信学院IVCL实验室提供

本项目为基于RLNC等各类码型的实时纠删视频传输系统，支持功能：

1. 本地模拟传输的性能测试（时间单位为时隙）
2. 实时视频采集的传输测试（底层通过UDPsocket，因此可在不同主机间通信，wifi/5G等均可）

相关论文：

[[1] 面向高突发的交织RLNC编译码研究[J]. 电子学报, 2025](https://www.ejournal.org.cn/zh/article/doi/10.12263/DZXB.20250080/)

[[2] 面向卫星高突发信道的低时延QUIC-FEC研究
[J]. 电子学报, 2026](面向卫星高突发信道的低时延QUIC-FEC研究.pdf)

[[3] 基于加权优先级与数据包到达时间的MP-QUIC调度算法[J]. 电子学报, 2026](https://www.ejournal.org.cn/zh/article/doi/10.12263/DZXB.20251104/)

目前**支持的码型**有：

**1、FW_RLNC**，固定窗口的RLNC编码

[Caterpillar RLNC (CRLNC): A Practical Finite Sliding Window RLNC Approach](https://ieeexplore.ieee.org/document/8052109)

[Block or Convolutional AL-FEC Codes? A Performance Comparison for Robust Low-Latency Communications](https://hal.science/hal-01395937)

**2、IW_RLNC**，不限窗口长度的RLNC编码（靠反馈更新窗口）

[Design of FEC for Low Delay in 5G](https://ieeexplore.ieee.org/document/7981470)

[On Streaming Coding for Low-Latency Packet Transmissions Over Highly Lossy Links](https://ieeexplore.ieee.org/document/9075270)

**3、RS**，里德-所罗门码

**编码策略示意图：**
<img src="./images/IMG_20260518_121250.png">
**解码策略示意图：**
<img src="./images/IMG_20260518_113210.jpg">
### 配置环境

目前该项目仅支持在linux系统下编译运行（已验证在Ubuntu20.04上运行没有问题）

**环境配置**：主要是安装gcc、camke和gstreamer

```shell
sudo apt update
sudo apt upgrade
sudo apt install build-essential
sudo apt install cmake
sudo apt-get install libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev libgstreamer-plugins-bad1.0-dev gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly gstreamer1.0-libav gstreamer1.0-tools gstreamer1.0-x gstreamer1.0-alsa gstreamer1.0-gl gstreamer1.0-gtk3 gstreamer1.0-qt5 gstreamer1.0-pulseaudio
```

### 编译

在项目文件的目录下：

```shell
mkdir build
cd build
cmake ..
make
```

## 代码运行

编译好的程序位于build目录下的example文件夹内

1. bench进行本地模拟传输的性能测试（时间单位为时隙）
2. tx、rx进行实时视频采集的传输测试（底层通过UDPsocket，因此可在不同主机间通信）

### 本地测试（bench运行）

**使用范例**：

```shell
./examples/bench/trevi_bench -n 100000 -p 0.2 -s 2
```

**具体用法**（可用参数介绍）：

```shell
usage: ./trevi_bench [options] ... 
options:
  -T, --type                     FEC codec types: FW_RLNC = 1, IW_RLNC = 2, RS = 3 (int [=1])
  -e, --encoding_window_size     Encoding window size (int [=32])
  -d, --decoding_window_size     Decoding window size (int [=48])
  -s, --nsrc_blocks              Number of source block after which we send code blocks (int [=1])
  -c, --ncode_blocks             Number of coded blocks to send after processing nsrc_blocks (int [=1])
  -p, --loss_proba               Simulated packet loss probability (float [=0])
  -b, --expected_burst_length    Simulated loss - expected sojourn time in the bad state (ie. error burst length) (float [=0])
  -k, --sticky_pktsize           Minimum size of sticky packet (int [=0])
  -v, --interleaving_size        Interleaving size (int [=1])
  -n, --snum                     Total number of source packets needed to be sent (int [=1000])
  -t, --T_P                      Transportation Delay(slot) (int [=10])
  -?, --help                     print this message
```

### 实时视频传输测试

**使用范例**：建议先运行trevi_rx开启接收端。再运行trevi_tx开启发送端进行测试

```shell
./examples/rx/trevi_rx
```

```shell
./examples/tx/trevi_tx -p 0.2 -s 2
```

> **注意事项**：使用RS码时，接收端需要设置decoding_window_size与发送端的nsrc_blocks一致才能正常使用

**具体用法**（可用参数介绍）：

```shell
usage: ./trevi_rx [options] ... 
options:
  -T, --type                    FEC codec types: FW_RLNC = 1, IW_RLNC = 2, RS = 3 (int [=1])
  -i, --input_port              UDP port for encoded input data (int [=5101])
  -d, --decoding_window_size    Decoding window size (int [=48])
  -m, --mcast_addr              Multicast address for encoded input data (string [=])
  -I, --mcast_iface             Multicast interface for encoded input data (string [=])
  -v, --interleaving_size       Interleaving size (int [=1])
  -h, --output_host             address of destination host for feedback (string [=127.0.0.1])
  -o, --output_port             UDP port for feedback (int [=5102])
  -?, --help                    print this message
```

```shell
usage: ./trevi_tx [options] ... 
options:
  -T, --type                     FEC codec types: FW_RLNC = 1, IW_RLNC = 2, RS = 3 (int [=1])
  -h, --output_host              address of destination host for encoded data (string [=127.0.0.1])
  -o, --output_port              UDP port for encoded output data (int [=5101])
  -e, --encoding_window_size     Encoding window size (int [=32])
  -s, --nsrc_blocks              Number of source block after which we send code blocks (int [=1])
  -c, --ncode_blocks             Number of coded blocks to send after processing nsrc_blocks (int [=1])
  -p, --loss_proba               Simulated packet loss probability (float [=0])
  -b, --expected_burst_length    Simulated loss - expected sojourn time in the bad state (ie. error burst length) (float [=0])
  -I, --mcast_iface              Multicast interface for encoded output data (string [=])
  -k, --sticky_pktsize           Minimum size of sticky packet(Not sticky by default) (int [=0])
  -v, --interleaving_size        Interleaving size (int [=1])
  -i, --input_port               UDP port for encoded input data (int [=5102])
  -?, --help                     print this message
```
