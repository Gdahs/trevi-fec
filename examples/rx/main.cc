#include <iostream>
#include <pthread.h> // 线程函数库
#include <unistd.h>
#include "trevi.h"
#include "udpreceiver.h"
#include "udptransmitter.h"
#include "Timer.h"
#include "cmdline.h"
#include "gst_trevi_receive.h" // gstreamer 接收端代码

using namespace std;

struct fb_main_args
{
    trevi_decoder *decoder;
    int udpOutputPort;
    string udpOutputHost;
};

void *fb_main(void *arg)
{
    fb_main_args* fb_args = (fb_main_args*)arg;
    UDPTransmitter udpt(fb_args->udpOutputPort, fb_args->udpOutputHost);  // 用于发送feedback给发送端
    for (;;)
    {
        /* 获取feedback */
        int feedback = trevi_decoder_get_feedback(fb_args->decoder, 0);
        udpt.send((uint8_t *)&feedback, 4);
        // sleep(1);
    }
}

int main(int argc, char **argv)
{
    cmdline::parser a;

    a.add<int>("type", 'T', "FEC codec types: FW_RLNC = 1, IW_RLNC = 2, RS = 3", false, FW_RLNC);
    a.add<int>("input_port", 'i', "UDP port for encoded input data", false, 5101);
    a.add<int>("decoding_window_size", 'd', "Decoding window size", false, 48);
    a.add<string>("mcast_addr", 'm', "Multicast address for encoded input data", false, "");
    a.add<string>("mcast_iface", 'I', "Multicast interface for encoded input data", false, "");
    a.add<int>("interleaving_size", 'v', "Interleaving size", false, 1);
    a.add<string>("output_host", 'h', "address of destination host for feedback", false, "127.0.0.1");
    a.add<int>("output_port", 'o', "UDP port for feedback", false, 5102);

    a.parse_check(argc, argv);

    int code_type = a.get<int>("type");
    int udpInputPort = a.get<int>("input_port");
    int decodingWindowSize = a.get<int>("decoding_window_size");
    string multicastAddr = a.get<string>("mcast_addr");
    string multicastIface = a.get<string>("mcast_iface");
    int InterleavingSize = a.get<int>("interleaving_size");
    string udpOutputHost = a.get<string>("output_host");
    int udpOutputPort = a.get<int>("output_port");

    cout << "Starting Trevi UDP decoder: " << endl;
    cout << "UDP input port for encoded data: \t\t\t" << udpInputPort << endl;
    sleep(2);

    UDPReceiver udpr(udpInputPort, multicastIface, multicastAddr);

    int dsize = 0;
    unsigned int pktIdx;

    uint8_t buffer[2048];

    trevi_decoder *decoder = trevi_create_decoder();

    // Initialize different streamdecoder according to code_type
    switch (code_type)
    {
        case FW_RLNC:
        {
            trevi_dec_param codec_param;
            codec_param.codetype = FW_RLNC;
            codec_param.param.fwrlnc = {
                .decodingWindowSize = decodingWindowSize,
                .interleavingSize = InterleavingSize
            };
            trevi_decoder_add_stream(decoder, 0, codec_param);
            break;
        }
        case IW_RLNC:
        {
            trevi_dec_param codec_param;
            codec_param.codetype = IW_RLNC;
            codec_param.param.iwrlnc = {};
            trevi_decoder_add_stream(decoder, 0, codec_param);

            /* 创建feedback发送线程 */
            static fb_main_args fb_args = {
                .decoder = decoder,
                .udpOutputPort = udpOutputPort,
                .udpOutputHost = udpOutputHost
            };
            pthread_t fb;
            pthread_create(&fb, NULL, fb_main, (void *)&fb_args);

            break;
        }
        case RS:
        {
            trevi_dec_param codec_param;
            codec_param.codetype = RS;
            codec_param.param.rs = {
                .decodingWindowSize = decodingWindowSize,
            };
            trevi_decoder_add_stream(decoder, 0, codec_param);
            break;
        }
        default:
        {
            cout << "This code type is not yet supported." << endl;
            break;
        }
    }

    // int fec_type = 0;
    double t_sum = 0.0;
    int iterCpt = 0;
    Timer t;

    /* 新加内容 */
    GstAppSrc *src = NULL;
    buffer_info dec_info = {&src, NULL, 0};

    /* 创建新线程 */
    pthread_t gst; // 添加子线程
    pthread_create(&gst, NULL, gst_main, (void *)&dec_info);

    for (;;)
    {
        int rsize = udpr.receive(buffer, 2048);
        if (rsize > 0)
        {
            // fec_type = trevi_get_codetype(buffer);  // 用于获取码型
            // cout << "fec_type: " << fec_type << endl;
            t.start();
            trevi_decode(decoder, buffer, rsize);
            t.stop();
            t_sum += t.getElapsedTimeInMicroSec();
            iterCpt++;
            if (iterCpt % 1000 == 0)
            {
                double t_decode = t_sum / (double)iterCpt;
                cout << "Average decode processing time = " << t_decode << " us." << endl;
            }

            while (true)
            {
                dsize = trevi_decoder_get_decoded_data(decoder, buffer, &pktIdx);
                if (dsize < 0)
                {
                    break;
                }
                else
                {

                    /* 新加内容 */
                    dec_info.buffer_ptr = buffer;
                    dec_info.buffer_size = dsize;

                    /* 将buffer中的数据传给appsrc */
                    gst_push_data_to_appsrc(&dec_info);
                }
            }
        }
    }

    return 0;
}
