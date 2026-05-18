#include <iostream>
#include <unistd.h>
#include <cstring>
#include "trevi.h"
#include "Timer.h"
#include "gilbertelliot.h"
#include "cmdline.h"
#include "encoder.h"
#include "decoder.h"

using namespace std;

int main(int argc, char **argv)
{
    cmdline::parser a;

    a.add<int>("type", 'T', "FEC codec types: FW_RLNC = 1, IW_RLNC = 2, RS = 3", false, FW_RLNC);
    a.add<int>("encoding_window_size", 'e', "Encoding window size", false, 32);
    a.add<int>("decoding_window_size", 'd', "Decoding window size", false, 48);
    a.add<int>("nsrc_blocks", 's', "Number of source block after which we send code blocks", false, 1);
    a.add<int>("ncode_blocks", 'c', "Number of coded blocks to send after processing nsrc_blocks", false, 1);
    a.add<float>("loss_proba", 'p', "Simulated packet loss probability", false, 0.0f, cmdline::range(0.0, 1.0));
    a.add<float>("expected_burst_length", 'b', "Simulated loss - expected sojourn time in the bad state (ie. error burst length)", false, 0.0f);
    a.add<int>("sticky_pktsize", 'k', "Minimum size of sticky packet", false, 0);
    a.add<int>("interleaving_size", 'v', "Interleaving size", false, 1);

    // for bench
    a.add<int>("snum", 'n', "Total number of source packets needed to be sent", false, 1000);
    a.add<int>("T_P", 't', "Transportation Delay(slot)", false, 10);

    a.parse_check(argc, argv);

    int code_type = a.get<int>("type");
    int encodingWindowSize = a.get<int>("encoding_window_size");
    int decodingWindowSize = a.get<int>("decoding_window_size");
    int nSrcBlocks = a.get<int>("nsrc_blocks");
    int nCodeBlocks = a.get<int>("ncode_blocks");
    float packetLossProba = a.get<float>("loss_proba");
    float burstLength = a.get<float>("expected_burst_length");
    int StickyPktsize = a.get<int>("sticky_pktsize");
    int InterleavingSize = a.get<int>("interleaving_size");
    int snum = a.get<int>("snum");
    int T_P = a.get<int>("T_P");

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
            cout << "This code type is not yet supported." << endl;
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

    trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);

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
            cout << "This code type is not yet supported." << endl;
            break;
        }
        case RS:
        {
            trevi_dec_param codec_param;
            codec_param.codetype = RS;
            codec_param.param.rs = {
                .decodingWindowSize = nSrcBlocks, // RS的解码窗口大小需与nSrcBlocks一致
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

    trevi::Decoder *dec = reinterpret_cast<trevi::Decoder *>(decoder->decoderRef);

    int slot = -1;        // time slot
    double D = 0.0;       // Inorder delivery delay
    double Goodput = 0.0; // Goodput = 1-f;

    double t_encode_sum = 0.0;
    double t_decode_sum = 0.0;

    int esize = 0;
    int channel_para = 0;
    int pos2 = 0;

    int encodeOpsCpt = 0;
    int decodeOpsCpt = 0;
    int lossesCpt = 0; // Total simulated losses
    int lastPktIdx = -1;
    int packetLossCpt = 0; // Total packets unrecovered

    dec->bench_start(0, snum);

    unsigned char **queue = (unsigned char **)calloc(T_P + 1, sizeof(unsigned char *));
    int eqnsid = 0;
    int dataBlockSize = 400;

    int *sent_time = (int *)calloc(snum, sizeof(int)); // sending time of each source packet uncoded
    int *SA_time = (int *)calloc(snum, sizeof(int));   // The supposed arrival time sent_time + T_P
    int *deliver_time = (int *)calloc(snum, sizeof(int));

    /* 限制延迟下，能上传的包的分布概率 */
    // uint8_t *if_transmit = (uint8_t *)calloc(snum, sizeof(uint8_t)); // 记录第i个包是否被丢弃
    // int count_num = 700; // 按序时延统计的范围
    // int countArray[count_num] = {0};
    /* 限制延迟下，能上传的包的分布概率 */

    uint8_t rand_buffer[2048];
    uint8_t buffer_recv[2048];

    int esizeque[T_P + 1];

    while (true)
    {
        slot++;
        unsigned char *buffer = (unsigned char *)calloc(2048, sizeof(unsigned char));

        Timer t;
        int pos1 = slot % (T_P + 1); // where in the queue to put the packet transmitted at the current slot

        t.start();
        esize = trevi_encoder_get_encoded_data(encoder, buffer);
        t.stop();
        t_encode_sum += t.getElapsedTimeInMicroSec();

        if (esize <= 0)
        {
            if (eqnsid < snum)
            {
                t.start();
                for (int i = 0; i < 2048; i++)
                {
                    rand_buffer[i] = rand() % 256;
                }
                trevi_encode(encoder, 0, rand_buffer, dataBlockSize, 1);
                t.stop();
                encodeOpsCpt++;
                t_encode_sum += t.getElapsedTimeInMicroSec();
                sent_time[eqnsid] = slot;
                SA_time[eqnsid] = slot + T_P;
                eqnsid++;

                if (eqnsid >= snum)
                {
                    trevi_enable_continuous_repair_for_bench(encoder, 0, 1);
                }
            }

            t.start();
            esize = trevi_encoder_get_encoded_data(encoder, buffer);
            t.stop();
            t_encode_sum += t.getElapsedTimeInMicroSec();
        }

        esizeque[pos1] = esize;
        if (burstLength)
        {
            channel_para = ge.sample();
        }
        else
        {
            channel_para = (rand() % 10000000 >= packetLossProba * 10000000);
        }
        if (channel_para)
        {
            // not erased, save it in the queue, which is to be process after T_P time slots
            if (queue[pos1] != NULL)
            {
                free(queue[pos1]);
            }
            queue[pos1] = buffer;

            /* 限制延迟下，能上传的包的分布概率 */
            // std::shared_ptr<trevi::FWRLNC_Block> cb = std::make_shared<trevi::FWRLNC_Block>(buffer, esize);
            // if (cb->get_encode_win_size() == 0)
            // {
            //     if_transmit[cb->get_win_end_idx()] = 1;
            // }
            /* 限制延迟下，能上传的包的分布概率 */

            // printf("[Channel] Non-erased packet queued at pos %d of the buffer at time %d\n", pos1, slot);
        }
        else
        {
            // printf("[Channel] A packet has been erased at time %d\n", slot);
            lossesCpt++;
            if (queue[pos1] != NULL)
            {
                free(queue[pos1]);
                queue[pos1] = NULL;
            }
            esizeque[pos1] = 0;
        }

        // decode process
        pos2 = (slot - T_P) % (T_P + 1);
        if (slot >= T_P && queue[pos2] != NULL)
        {
            printf("A packet whose pos2 in %d has been process at time slot %d\n", pos2, slot);
            t.start();
            trevi_decode(decoder, queue[pos2], esizeque[pos2]);
            t.stop();
            decodeOpsCpt++;
            t_decode_sum += t.getElapsedTimeInMicroSec();
            free(queue[pos2]);
            queue[pos2] = NULL;
        }

        while (true)
        {
            unsigned int pktIdx;
            int dsize = trevi_decoder_get_decoded_data(decoder, buffer_recv, &pktIdx);
            // cout << "pktIdx = " << pktIdx << endl;
            if (dsize <= 0)
            {
                break;
            }
            else
            {
                const int pktIdxInt = static_cast<int>(pktIdx);
                // 未按序到达的包按序时延 = -1
                if (pktIdxInt != lastPktIdx + 1)
                {

                    for (int k = lastPktIdx + 1; k < pktIdxInt; ++k)
                    {
                        packetLossCpt++;
                        deliver_time[k] = SA_time[k] - 1;
                    }
                }
                lastPktIdx = pktIdxInt;
                deliver_time[pktIdxInt] = slot;
            }
        }

        // 判断解码器是否已经结束当前bench
        if (dec->bench_end(0))
        {
            break;
        }
    }

    for (int index = 0; index < snum; index++)
    {
        int diff = deliver_time[index] - SA_time[index];
        if (diff >= 0)
        {
            D += diff;

            /* 限制延迟下，能上传的包的分布概率 */
            // // 未擦除的数据包
            // if (if_transmit[index])
            // {
            //     countArray[0]++;
            // }
            // // 擦除的数据包
            // if ((!if_transmit[index]) && diff < count_num)
            // {
            //     countArray[diff]++;
            // }
            /* 限制延迟下，能上传的包的分布概率 */
        }
    }

    double t_decode = t_decode_sum / decodeOpsCpt;

    double t_encode = t_encode_sum / encodeOpsCpt;

    packetLossCpt += (snum - 1) - lastPktIdx;
    double loss_prob = (double)(packetLossCpt) / snum;

    Goodput = (double)(snum - packetLossCpt) / (deliver_time[lastPktIdx] - deliver_time[0]);

    cout << "--------------------------------Finish--------------------------------" << endl;
    if (packetLossCpt == 0)
    {
        printf("[Correct] All packets has been recovered correctly\n");
    }
    else
    {
        printf("[Incorrect] There are %d packets were unrecovered\n", packetLossCpt);
    }
    cout << "source packets has been processed =" << eqnsid - 1 << endl;
    cout << "current time slot =" << slot << endl;
    cout << "Inorder delivery number =" << lastPktIdx << endl;
    cout << "Packet loss probability =" << loss_prob << endl;
    cout << "Average decode processing time(us) =" << t_decode << endl;
    cout << "Average encode processing time(us) =" << t_encode << endl;
    cout << "Average encode operation number =" << (double)enc->get_opt_enc_num(0)/snum << endl;
    cout << "Average inroder delivery delay =" << (D / (snum - packetLossCpt)) << endl;
    cout << "Goodput =" << Goodput << endl;
    cout << "-----------------------------------------------------------------------" << endl;

    /* 限制延迟下，能上传的包的分布概率 */
    // int total_delay_count = 0;
    // double ratio_delay = 0.0;

    // total_delay_count += countArray[0];
    // ratio_delay = (double)total_delay_count / snum;
    // printf("限制接受延迟为 %d 时收到数据包的比例 =%f\n", 0, ratio_delay);

    // for (int i = 1; i < count_num; i++)
    // {
    //     total_delay_count += countArray[i];
    //     ratio_delay = (double)total_delay_count / snum;
    //     printf("限制接受延迟为 %d 时收到数据包的比例 =%f\n", i, ratio_delay);
    // }
    /* 限制延迟下，能上传的包的分布概率 */

    return 0;
}
