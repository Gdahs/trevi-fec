#include <iostream>
#include <random>
#include <chrono>
#include <pthread.h> // 线程函数库
#include <unistd.h>
#include "trevi.h"
#include "udptransmitter.h"
#include "udpreceiver.h"
#include "Timer.h"
#include "cmdline.h"
#include "gst_trevi_transmit.h" // gstreamer 发送端代码
#include "gilbertelliot.h"

using namespace std;

struct fb_main_args
{
    trevi_encoder *encoder;
    int udpInputPort;
};

/* 通过端口5101发送数据，通过端口5102接收feedback数据 */
void* fb_main(void* arg)
{
    fb_main_args* fb_args = (fb_main_args*)arg;
    int feedback_inorder = -1;
    UDPReceiver udpr_feedback(fb_args->udpInputPort);
    for (;;)
    {
        /* 接收feedback */
        udpr_feedback.receive((uint8_t*)&feedback_inorder, 4);
        /* 传入feedback_inorder的值 */
        trevi_encoder_set_feedback_peer(fb_args->encoder, 0, feedback_inorder);
    }
}

void trevi_send(float &_burstLength, GilbertElliot &_ge, UDPTransmitter &_udpt, uint8_t *_buffer, int &_esize, float &_packetLossProba)
{
    if (_burstLength)
    {
        if (_ge.sample())
        {
            _udpt.send(_buffer, _esize);
        }
        else
        {
            // LOSS !
            // std::shared_ptr<trevi::FWRLNC_Block> cb = std::make_shared<trevi::FWRLNC_Block>( _buffer, _esize );
            // std::cout << "loss: " << cb->get_win_end_idx() << std::endl;
        }
    }
    else
    {
        if (rand() % 10000000 >= _packetLossProba * 10000000)
        {
            _udpt.send(_buffer, _esize);
        }
        else
        {
            // LOSS !
            // std::shared_ptr<trevi::FWRLNC_Block> cb = std::make_shared<trevi::FWRLNC_Block>( _buffer, _esize );
            // std::cout << "loss: " << cb->get_win_end_idx() << std::endl;
        }
    }
}

int main(int argc, char **argv)
{
    cmdline::parser a;

    a.add<int>("type", 'T', "FEC codec types: FW_RLNC = 1, IW_RLNC = 2, RS = 3", false, FW_RLNC);
    a.add<std::string>("output_host", 'h', "address of destination host for encoded data", false, "127.0.0.1");
    a.add<int>("output_port", 'o', "UDP port for encoded output data", false, 5101);
    a.add<int>("encoding_window_size", 'e', "Encoding window size", false, 32);
    a.add<int>("nsrc_blocks", 's', "Number of source block after which we send code blocks", false, 1);
    a.add<int>("ncode_blocks", 'c', "Number of coded blocks to send after processing nsrc_blocks", false, 1);
    a.add<float>("loss_proba", 'p', "Simulated packet loss probability", false, 0.0f, cmdline::range(0.0, 1.0));
    a.add<float>("expected_burst_length", 'b', "Simulated loss - expected sojourn time in the bad state (ie. error burst length)", false, 0.0f);
    a.add<std::string>("mcast_iface", 'I', "Multicast interface for encoded output data", false, "");
    a.add<int>("sticky_pktsize", 'k', "Minimum size of sticky packet(Not sticky by default)", false, 0);
    a.add<int>("interleaving_size", 'v', "Interleaving size", false, 1);
    a.add<int>("input_port", 'i', "UDP port for encoded input data", false, 5102);

    a.parse_check(argc, argv);

    int code_type = a.get<int>("type");
    std::string udpOutputHost = a.get<std::string>("output_host");
    int udpOutputPort = a.get<int>("output_port");
    int encodingWindowSize = a.get<int>("encoding_window_size");
    int nSrcBlocks = a.get<int>("nsrc_blocks");
    int nCodeBlocks = a.get<int>("ncode_blocks");
    float packetLossProba = a.get<float>("loss_proba");
    float burstLength = a.get<float>("expected_burst_length");
    std::string udpOutputIface = a.get<std::string>("mcast_iface");
    int StickyPktsize = a.get<int>("sticky_pktsize");
    int InterleavingSize = a.get<int>("interleaving_size");
    int udpInputPort = a.get<int>("input_port");

    std::cout << "Starting Trevi UDP encoder: " << std::endl;
    std::cout << "UDP output for encoded data: \t\t\t" << udpOutputHost << ":" << udpOutputPort << std::endl;

    GilbertElliot ge = GilbertElliot::fromBadProbabilityAndBurstLength(packetLossProba, burstLength);

    if (burstLength)
    {
        std::cout << "Channel is: Gilbert-Elliot" << std::endl;
        std::cout << "Gilbert-Elliot beta = " << ge.beta << " gamma = " << ge.gamma << std::endl;
        std::cout << "Simulated channel loss probability = " << packetLossProba << std::endl;
    }
    else
    {
        std::cout << "Channel is: Bernoulli" << std::endl;
        std::cout << "Simulated channel loss probability = " << packetLossProba << std::endl;
    }

    sleep(2);

    // Create a Trevi encoder
    trevi_encoder *encoder = trevi_create_encoder();

    // Initialize different streamencoder according to code_type
    switch (code_type)
    {
        case FW_RLNC:
        {
            trevi_enc_param codec_param;
            codec_param.codetype = FW_RLNC;
            codec_param.param.fwrlnc = {
                .num_source_per_block = nSrcBlocks,
                .num_repair_per_block = nCodeBlocks,
                .encodingWindowSize = encodingWindowSize,
                .sticky_pktsize = StickyPktsize,
                .interleavingSize = InterleavingSize
            };
            trevi_encoder_add_stream(encoder, 0, codec_param);
            break;
        }
        case IW_RLNC:
        {
            trevi_enc_param codec_param;
            codec_param.codetype = IW_RLNC;
            codec_param.param.iwrlnc = {
                .num_source_per_block = nSrcBlocks,
                .num_repair_per_block = nCodeBlocks,
                .sticky_pktsize = StickyPktsize
            };
            trevi_encoder_add_stream(encoder, 0, codec_param);

            /* 创建feedback接收线程 */
            static fb_main_args fb_args = {
                .encoder = encoder,
                .udpInputPort = udpInputPort
            };
            pthread_t fb;
            pthread_create(&fb, NULL, fb_main, (void *)&fb_args);
            
            break;
        }
        case RS:
        {
            trevi_enc_param codec_param;
            codec_param.codetype = RS;
            codec_param.param.rs = {
                .num_source_per_block = nSrcBlocks,
                .num_repair_per_block = nCodeBlocks,
                .sticky_pktsize = StickyPktsize
            };
            trevi_encoder_add_stream(encoder, 0, codec_param);
            break;
        }
        default:
        {
            cout << "This code type is not yet supported." << endl;
            break;
        }
    }

    UDPTransmitter udpt(udpOutputPort, udpOutputHost, udpOutputIface);

    int rsize = 0;
    int esize = 0;
    uint8_t buffer[2048];

    double t_sum = 0.0;
    int iterCpt = 0;
    Timer t;

    /* 新加内容 */
    /* 新建队列，用于存储从appsink内接收到的buffer和size */
    Queue QStream;
    InitQueue(&QStream);

    /* 创建新线程 */
    pthread_t gst;
    pthread_create(&gst, NULL, gst_main, (void *)&QStream);

    for (;;)
    {
        if (QueueEmpty(&QStream))
        {
            continue;
        }
        rsize = 0;
        PopQueue(&QStream, buffer, (unsigned int *)&rsize); // 用buffer来接收数据，数据大小为rsize
        t.start();
        trevi_encode(encoder, 0, buffer, rsize, 1);
        t.stop();
        t_sum += t.getElapsedTimeInMicroSec();
        iterCpt++;
        if (iterCpt % 1000 == 0)
        {
            double t_encode = t_sum / (double)iterCpt;
            std::cout << "Average Encode processing time = " << t_encode << " us." << std::endl;
        }
        while(1)
        {
            t.start();
            esize = trevi_encoder_get_encoded_data(encoder, buffer);
            t.stop();
            t_sum += t.getElapsedTimeInMicroSec();
            if (esize > 0)
            {
                trevi_send(burstLength, ge, udpt, buffer, esize, packetLossProba);
            }
            else
            {
                break;
            }
        }   
    }
    return 0;
}
