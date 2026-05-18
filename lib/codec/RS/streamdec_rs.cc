#include <iostream>
#include <memory.h>
#include "streamdec_rs.h"
#include "decoder.h"
#include "galois.h"
#include "rs.h"
#include <stdint.h>
#include <sys/time.h>
#include <ctime>
#include <iomanip>
#include <sstream>

using namespace std;
// #define USE_LOG

static long n_row_sub_ops; // number of row operations during subtraction, reset once decoder is deactivated

trevi::Dec_RS::Dec_RS(uint16_t decodingWindowSize)
{
    _decodingWindowSize = decodingWindowSize;

    code_type = RS;
    num_error = 0;

    dc = (struct Ldecoder *)calloc(1, sizeof(struct Ldecoder));
    big_packet_cache = (rs_dec_big_packet *)calloc(BIG_PACKET_ALLOC, sizeof(rs_dec_big_packet));
    for (int i = 0; i < BIG_PACKET_ALLOC; i++)
    {
        big_packet_cache[i].small_packets = std::map<uint8_t, std::shared_ptr<trevi::RS_Block>>();
    }

    dc->row = (RowMessage *)calloc(_decodingWindowSize, sizeof(RowMessage));

    for (int i = 0; i < _decodingWindowSize; i++)
    {
        dc->row[i].coes = NULL;
        dc->row[i].messageBuf = NULL;
        dc->row[i].messageSize = 0;
        dc->row[i].timestamp = 0;
    }

    dc->recovered = (RecoveredBuffer *)calloc(DEC_ALLOC, sizeof(RecoveredBuffer));

    for (int i = 0; i < DEC_ALLOC; i++)
    {
        dc->recovered[i].Buf = NULL;
        dc->recovered[i].Size = 0;
        dc->recovered[i].idx = 0;
    }

    int k = _decodingWindowSize;
    int r = 255 - k;
    encoder_matrix = (uint8_t *)malloc((k + r) * k);
    of_rs_2m_build_encoding_matrix(encoder_matrix, k, r);

    cpsum_bench = -1;
    end_bench_flag = 0;
    count = 0;
    dc->active = 0;
    dc->inorder = -1;
    dc->small_paket_inorder = -1;
    dc->win_s = -1;
    dc->win_e = -1;
    dc->dof = 0;
    constructField(8);
    // allocate a single-packet buffer for packet desearilization
    dc->pbuf = (struct packet *)calloc(1, sizeof(struct packet));
    dc->pbuf->coes = NULL;

    pkt = dc->pbuf;
}

trevi::Dec_RS::~Dec_RS()
{
}

uint64_t trevi::Dec_RS::get_current_ts_ms()
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

std::string trevi::Dec_RS::ts_to_readable(uint64_t ts_ms)
{
    time_t seconds = ts_ms / 1000;
    int ms = ts_ms % 1000;

    struct tm tm_time;
    localtime_r(&seconds, &tm_time);

    std::ostringstream oss;
    oss << std::put_time(&tm_time, "%Y-%m-%d %H:%M:%S")
        << "." << std::setw(3) << std::setfill('0') << ms;

    return oss.str();
}

void trevi::Dec_RS::addCodeBlock(uint8_t *buffer, int bufferSize)
{
    std::shared_ptr<trevi::RS_Block> cb = std::make_shared<trevi::RS_Block>(buffer, bufferSize);

    // RS的解码窗口大小必须和编码端的_num_source_per_block一致
    if (cb->get_source_num() != _decodingWindowSize)
    {
        cout << "Error: RS decoding window size mismatch!" << endl;
        return;
    }

    if (cb->get_encode_win_size() == 0)
    {
        count = count + 1;
        // double max_idx = cb->get_win_end_idx();
        // int num_sourceblock = (int)cb->get_source_num();
        // int num_repairblock = (int)cb->get_repair_num();
        // double code_rate = (double)num_sourceblock / (num_sourceblock + num_repairblock);
        // std::cout << " loss probablity: " << 1 - count/max_idx << std::endl;
        // std::cout << "FEC_RATE: " << code_rate << std::endl;
        std::shared_ptr<trevi::SourceBlock> d1sb = std::make_shared<trevi::SourceBlock>(cb->getPayLoadSize(), (uint8_t *)cb->payload_ptr());
        int small_pktidx = d1sb->get_small_packet_idx();
        if (small_pktidx == dc->small_paket_inorder + 1)
        {
            uploadData(d1sb);
            dc->small_paket_inorder++;
        }
    }

    decode_packet(cb);

    if (cpsum_bench != -1 && pkt->win_e == (cpsum_bench - 1))
    {
        clear_window();
        end_bench_flag = 1;
    }
}

void trevi::Dec_RS::decode_packet(std::shared_ptr<trevi::RS_Block> cb)
{
    int idx = cb->get_win_end_idx(); // big packet idx
    int encode_size = cb->get_encode_win_size();
    if (encode_size == 0) // 来了个源包
    {
        // big_packet_cache仅作一个缓存
        if (idx > big_packet_cache[idx % BIG_PACKET_ALLOC].big_packet_idx)
        {
            // 清空原先缓存的内容
            if (big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.size() > 0)
            {
                big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.clear();
            }
            big_packet_cache[idx % BIG_PACKET_ALLOC].big_packet_idx = idx;
            big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.insert(make_pair(cb->get_small_packet_offset(), cb));
        }
        else if (idx < big_packet_cache[idx % BIG_PACKET_ALLOC].big_packet_idx)
        {
            return; // 过时的小包，直接丢弃
        }
        else
        {
            // 接收到的就是当前缓存的大包，查看是否是其中的某一小包
            if (big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.find(cb->get_small_packet_offset()) != big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.end())
            // map容器里面有这个small packet
            {
                cout << "repeat packet!" << endl;
                return; // 重复包，直接丢弃
            }
            else
            {
                big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.insert(make_pair(cb->get_small_packet_offset(), cb));
            }
        }

        // 新收到一个完整源包，判断能否更新recover数组
        // 一个大包含的各个小包接收完毕，将其拼接为 struct packet 格式送入
        if (big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.rbegin()->second->get_fin_flag() == 1)
        {
            uint8_t num_frag = big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.rbegin()->second->get_small_packet_offset();
            if (big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.size() < static_cast<size_t>(num_frag))
            {
                return; // 还没收全小包，直接返回
            }
            else if (big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets.size() > static_cast<size_t>(num_frag))
            {
                cout << "small packet num error!" << endl;
                return;
            }
            else
            {
                // 把内容取出来拼在一起
                uint8_t merge_buf[2048];
                int merge_size = 0;
                for (auto i : big_packet_cache[idx % BIG_PACKET_ALLOC].small_packets)
                {
                    memcpy(merge_buf + merge_size, i.second->payload_ptr(), i.second->getPayLoadSize());
                    merge_size += i.second->getPayLoadSize();
                }
                pkt->win_size = 0;
                pkt->win_s = 0;
                pkt->win_e = cb->get_win_end_idx();
                pkt->pktsize = merge_size;
                pkt->syms = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
                memcpy(pkt->syms, merge_buf, pkt->pktsize);
                if (dc->recovered[pkt->win_e % DEC_ALLOC].Buf != NULL)
                {
                    free(dc->recovered[pkt->win_e % DEC_ALLOC].Buf);
                }
                dc->recovered[pkt->win_e % DEC_ALLOC].Buf = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
                memcpy(dc->recovered[pkt->win_e % DEC_ALLOC].Buf, pkt->syms, pkt->pktsize * sizeof(uint8_t));
                dc->recovered[pkt->win_e % DEC_ALLOC].Size = pkt->pktsize;
                dc->recovered[pkt->win_e % DEC_ALLOC].idx = pkt->win_e;
                // 只有收到一个完整的源包才会送入
                receive_packet(pkt);
                free(pkt->syms);
            }
        }
    }
    else
    {
        // repair packet
        pkt->win_size = cb->get_encode_win_size();
        pkt->win_s = cb->get_win_end_idx() - cb->get_encode_win_size() + 1;
        pkt->win_e = cb->get_win_end_idx();
        pkt->pktsize = (int)cb->getPayLoadSize();
        pkt->syms = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
        memcpy(pkt->syms, cb->payload_ptr(), pkt->pktsize);

        // recover coding coefficients using PRNG
        int width = pkt->win_e - pkt->win_s + 1;
        if (pkt->coes != NULL)
        {
            free(pkt->coes);
        }
        pkt->coes = (uint8_t *)calloc(width, sizeof(uint8_t));

        for (int i = 0; i < width; ++i)
        {
            uint8_t co = encoder_matrix[(cb->get_repair_offset() + _decodingWindowSize) * _decodingWindowSize + i];
            pkt->coes[i] = co;
        }
        receive_packet(pkt);
        free(pkt->syms);
    }
}

int trevi::Dec_RS::receive_packet(struct packet *pkt)
{
    if (!dc->active)
    {
        // Decoder is inactive, in-order receiving
        if (pkt->win_size == 0)
        {
            // A source packet received, check whether it's consistent
            if (pkt->win_e <= dc->inorder)
            {
                return 0;
            }
            if (pkt->win_e == dc->inorder + 1)
            {
                // in-order delievery, store it
                int total_size = 0;
                uint16_t single_pl_size = 0;
                uint16_t single_size = 0;
                uint8_t separate_buf[2048];
                while (total_size < pkt->pktsize)
                {
                    single_pl_size = read16FromBuffer(pkt->syms + total_size);
                    single_size = single_pl_size + SOURCEBLOCK_COST;
                    memcpy(separate_buf, pkt->syms + total_size, single_size);
                    std::shared_ptr<trevi::SourceBlock> d1sb = std::make_shared<trevi::SourceBlock>(single_size, separate_buf);
                    const uint32_t small_packet_idx = d1sb->get_small_packet_idx();
                    const uint32_t next_expected = static_cast<uint32_t>(dc->small_paket_inorder + 1);
                    if (small_packet_idx >= next_expected)
                    {
                        uploadData(d1sb);
                        dc->small_paket_inorder = static_cast<int>(small_packet_idx);
                    }
                    if (total_size + single_size == pkt->pktsize)
                    {
                        break;
                    }
                    else
                    {
                        total_size += single_size;
                    }
                }
                dc->inorder += 1;
                return 0;
            }
            else
            {
                // missing source packet
                activate_decoder(pkt);

                return 0;
            }
        }
        else
        {
            // A repair packet received
            if (pkt->win_e <= dc->inorder)
            {
                // encoded from all the recovered packets: i.e., still in-order, just ignore
                return 0;
            }
            else
            {
                // it contains some missing source packets, activate decoder
                activate_decoder(pkt);
                return 0;
            }
        }
    }
    else
    {
        // Decoder is active, i.e., in-order reception halted, so perform on-the-fly GE
        process_packet(pkt);
        if (dc->dof == (dc->win_e - dc->win_s + 1))
        {
            // ready to recover the whole window
            deactivate_decoder();
        }
        return 0;
    }

    return 0;
}

int trevi::Dec_RS::activate_decoder(struct packet *pkt)
{
    n_row_sub_ops = 0;
    if (pkt->win_size == 0)
    {
        // A source packet triggered decoder activation
        // Packets of inorder+1, inorder+2,..., sourceid-1 are missing
        if (pkt->win_e - dc->inorder > _decodingWindowSize)
        {
            int early_win_s = dc->inorder + 1;
            dc->win_s = pkt->win_e - _decodingWindowSize + 1;
        }
        else
        {
            dc->win_s = dc->inorder + 1;
        }
        dc->win_e = pkt->win_e;
        // save the packet to A*S=C
        int index = pkt->win_e - dc->win_s;
        // assert(dc->row[index] == NULL);
        dc->row[index].coes = (ROW_VEC *)calloc(1, sizeof(ROW_VEC));
        dc->row[index].coes->len = 1;
        dc->row[index].coes->elem = (uint8_t *)calloc(dc->row[index].coes->len, sizeof(uint8_t));
        dc->row[index].coes->elem[0] = 1;
        dc->row[index].messageBuf = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
        memcpy(dc->row[index].messageBuf, pkt->syms, pkt->pktsize * sizeof(uint8_t));
        dc->row[index].messageSize = pkt->pktsize;
        dc->row[index].timestamp = get_current_ts_ms();
        // cout<< "Timestamp for index " << index << ": " <<ts_to_readable(dc->rmw_timestamp.timestamp[index])<< endl;
        dc->dof = 1;
    }
    else
    {
        if (pkt->win_e - dc->inorder > _decodingWindowSize)
        {
            int early_win_s = dc->inorder + 1;
            dc->win_s = pkt->win_e - _decodingWindowSize + 1;
        }
        else
        {
            dc->win_s = dc->inorder + 1;
        }
        dc->win_e = pkt->win_e;
        dc->dof = 0;

        // process the repair packet to eliminate those already in-order recovered packets from the packet
        // and then save to A*S=C
        for (int i = pkt->win_s; i < dc->win_s; i++)
        {
            uint8_t co = pkt->coes[i - pkt->win_s];

            if (dc->recovered[i % DEC_ALLOC].idx != i)
            {
                return 0;
            }
            int maxBlockSize = (dc->recovered[i % DEC_ALLOC].Size >= pkt->pktsize) ? dc->recovered[i % DEC_ALLOC].Size : pkt->pktsize;

            uint8_t tmpBuffer_A[maxBlockSize];
            uint8_t tmpBuffer_B[maxBlockSize];

            memset(tmpBuffer_A, 0, maxBlockSize);
            memset(tmpBuffer_B, 0, maxBlockSize);

            memcpy(tmpBuffer_A, pkt->syms, pkt->pktsize);

            memcpy(tmpBuffer_B, dc->recovered[i % DEC_ALLOC].Buf, dc->recovered[i % DEC_ALLOC].Size);

            galois_multiply_add_region(tmpBuffer_A, tmpBuffer_B, co, maxBlockSize);

            pkt->pktsize = maxBlockSize;

            free(pkt->syms);
            pkt->syms = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
            memcpy(pkt->syms, tmpBuffer_A, pkt->pktsize);

            pkt->coes[i - pkt->win_s] = 0;
        }
        int index, offset, coes_width;
        index = pkt->win_s > dc->win_s ? (pkt->win_s - dc->win_s) : 0;
        offset = pkt->win_s > dc->win_s ? 0 : (dc->win_s - pkt->win_s);
        coes_width = pkt->win_s > dc->win_s ? (pkt->win_e - pkt->win_s + 1) : (pkt->win_e - dc->win_s + 1); // effective length of coefficient vector
        uint8_t *coes = &pkt->coes[offset];                                                                 // coefficients corresponding to the rest of the cofficients
        for (int i = 0; i < coes_width; i++)
        {
            if (coes[i] != 0)
            {
                // save the coefficient vector and the corresponding message row to A*S=C
                dc->row[i + index].coes = (ROW_VEC *)calloc(1, sizeof(ROW_VEC));
                dc->row[i + index].coes->len = coes_width - i;
                dc->row[i + index].coes->elem = (uint8_t *)calloc(dc->row[i + index].coes->len, sizeof(uint8_t));
                memcpy(dc->row[i + index].coes->elem, &coes[i], dc->row[i + index].coes->len * sizeof(uint8_t));
                dc->row[i + index].messageBuf = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
                memcpy(dc->row[i + index].messageBuf, pkt->syms, pkt->pktsize * sizeof(uint8_t));
                dc->row[i + index].messageSize = pkt->pktsize;
                dc->row[i + index].timestamp = get_current_ts_ms();
                dc->dof = 1;
                break;
            }
        }
    }
    dc->active = 1;
    // In case decoding window lenght is only 1 and dof is 1 after activated,
    // decoding can complete immediately
    if (dc->dof == (dc->win_e - dc->win_s + 1))
    {
        deactivate_decoder();
    }
    return 0;
}

int trevi::Dec_RS::process_packet(struct packet *pkt)
{
    if (pkt->win_e < dc->win_s)
    {
        // Out-dated packets are discarded directly
        return 0;
    }
    if (pkt->win_size == 0 && pkt->win_e > dc->win_e)
    {
        // A newer source packet beyond the current decoding window is received
        if (pkt->win_e - dc->win_s >= _decodingWindowSize)
        {
            // 需要推窗
            shiftwindow(pkt->win_e);
        }
        int index = pkt->win_e - dc->win_s;
        dc->row[index].coes = (ROW_VEC *)calloc(1, sizeof(ROW_VEC));
        dc->row[index].coes->len = 1;
        dc->row[index].coes->elem = (uint8_t *)calloc(dc->row[index].coes->len, sizeof(uint8_t));
        dc->row[index].coes->elem[0] = 1;
        dc->row[index].messageBuf = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
        memcpy(dc->row[index].messageBuf, pkt->syms, pkt->pktsize * sizeof(uint8_t));
        dc->row[index].messageSize = pkt->pktsize;
        dc->row[index].timestamp = get_current_ts_ms();
        dc->dof += 1;
        dc->win_e = pkt->win_e; // expand decoding window
        return 0;
    }
    // An out-of-order source packet within the decoding window or a repair packet arrives
    if (pkt->win_size != 0)
    {
        // first of all, eliminate those already in-order recovered packets from the repair packets
        if (pkt->win_e - dc->win_s >= _decodingWindowSize)
        {
            shiftwindow(pkt->win_e);
        }
        if (pkt->win_e >= dc->win_e)
        {
            dc->win_e = pkt->win_e; // expand decoding window if the repair packet covers newer source packets beyond the current window
        }
        for (int i = pkt->win_s; i < dc->win_s; i++)
        {

            uint8_t co = pkt->coes[i - pkt->win_s];

            if (dc->recovered[i % DEC_ALLOC].idx != i)
            {
                return 0;
            }
            int maxBlockSize = (dc->recovered[i % DEC_ALLOC].Size >= pkt->pktsize) ? dc->recovered[i % DEC_ALLOC].Size : pkt->pktsize;

            uint8_t tmpBuffer_A[maxBlockSize];
            uint8_t tmpBuffer_B[maxBlockSize];

            memset(tmpBuffer_A, 0, maxBlockSize);
            memset(tmpBuffer_B, 0, maxBlockSize);

            memcpy(tmpBuffer_A, pkt->syms, pkt->pktsize);

            memcpy(tmpBuffer_B, dc->recovered[i % DEC_ALLOC].Buf, dc->recovered[i % DEC_ALLOC].Size);

            galois_multiply_add_region(tmpBuffer_A, tmpBuffer_B, co, maxBlockSize);

            pkt->pktsize = maxBlockSize;

            free(pkt->syms);
            pkt->syms = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
            memcpy(pkt->syms, tmpBuffer_A, pkt->pktsize);

            pkt->coes[i - pkt->win_s] = 0;

            n_row_sub_ops += 1;
        }
    }
    int dww = dc->win_e - dc->win_s + 1;
    int index, offset, coes_width;
    if (pkt->win_size == 0)
    {
        index = pkt->win_e - dc->win_s;
        coes_width = 1;
    }
    else
    {
        index = pkt->win_s > dc->win_s ? (pkt->win_s - dc->win_s) : 0;
        offset = pkt->win_s > dc->win_s ? 0 : (dc->win_s - pkt->win_s);
        coes_width = pkt->win_s > dc->win_s ? (pkt->win_e - pkt->win_s + 1) : (pkt->win_e - dc->win_s + 1);
    }
    // The effective encoding vector of the receive packet,length: (dww - index)
    int width = dww - index;
    uint8_t *coes = (uint8_t *)calloc(width, sizeof(uint8_t));
    if (pkt->win_size == 0)
    {
        coes[0] = 1;
    }
    else
    {
        int ntocopy = (pkt->win_e - pkt->win_s + 1) - offset;
        memcpy(coes, &pkt->coes[offset], ntocopy * sizeof(uint8_t));
    }
    // Process the effective EV to the appropriate row
    uint8_t quotient;
    for (int i = 0; i < width; i++)
    {
        if (coes[i] != 0)
        {
            if (dc->row[i + index].coes != NULL)
            {
                coes_width = coes_width - i > dc->row[i + index].coes->len ? coes_width : (dc->row[i + index].coes->len + i);
                quotient = (uint8_t)galois_divide(coes[i], dc->row[i + index].coes->elem[0]);
                galois_multiply_add_region(&coes[i], dc->row[i + index].coes->elem, quotient, dc->row[i + index].coes->len);

                int maxBlockSize = (dc->row[i + index].messageSize >= pkt->pktsize) ? dc->row[i + index].messageSize : pkt->pktsize;

                uint8_t tmpBuffer_A[maxBlockSize];
                uint8_t tmpBuffer_B[maxBlockSize];

                memset(tmpBuffer_A, 0, maxBlockSize);
                memset(tmpBuffer_B, 0, maxBlockSize);

                memcpy(tmpBuffer_A, pkt->syms, pkt->pktsize);
                memcpy(tmpBuffer_B, dc->row[i + index].messageBuf, dc->row[i + index].messageSize);

                galois_multiply_add_region(tmpBuffer_A, tmpBuffer_B, quotient, maxBlockSize);

                pkt->pktsize = maxBlockSize;

                free(pkt->syms);
                pkt->syms = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
                memcpy(pkt->syms, tmpBuffer_A, pkt->pktsize);
            }
            else
            {
                dc->row[i + index].coes = (ROW_VEC *)calloc(1, sizeof(ROW_VEC));
                dc->row[i + index].coes->len = coes_width - i;
                dc->row[i + index].coes->elem = (uint8_t *)calloc(dc->row[i + index].coes->len, sizeof(uint8_t));
                memcpy(dc->row[i + index].coes->elem, &coes[i], dc->row[i + index].coes->len * sizeof(uint8_t));
                dc->row[i + index].messageBuf = (uint8_t *)calloc(pkt->pktsize, sizeof(uint8_t));
                memcpy(dc->row[i + index].messageBuf, pkt->syms, pkt->pktsize * sizeof(uint8_t));
                dc->row[i + index].messageSize = pkt->pktsize;
                dc->row[i + index].timestamp = get_current_ts_ms();
                dc->dof += 1;
                break;
            }
        }
    }
    free(coes);
    return 0;
}

int trevi::Dec_RS::deactivate_decoder()
{
    int win_s = dc->win_s;
    int win_e = dc->win_e;
    int width = win_e - win_s + 1;
    // Eliminate nonzeros above diagonal elements
    int i, j;
    int len;
    uint8_t quotient;
    // eliminate all nonzeros above diagonal elements from right to left
    for (i = width - 1; i >= 0; i--)
    {
        for (j = 0; j < i; j++)
        {
            len = dc->row[j].coes->len;
            if (j + len <= i || dc->row[j].coes->elem[i - j] == 0)
                continue;
            quotient = galois_divide(dc->row[j].coes->elem[i - j], dc->row[i].coes->elem[0]);

            int maxBlockSize = (dc->row[j].messageSize >= dc->row[i].messageSize) ? dc->row[j].messageSize : dc->row[i].messageSize;

            uint8_t tmpBuffer_A[maxBlockSize];
            uint8_t tmpBuffer_B[maxBlockSize];

            memset(tmpBuffer_A, 0, maxBlockSize);
            memset(tmpBuffer_B, 0, maxBlockSize);

            memcpy(tmpBuffer_A, dc->row[j].messageBuf, dc->row[j].messageSize);
            memcpy(tmpBuffer_B, dc->row[i].messageBuf, dc->row[i].messageSize);

            galois_multiply_add_region(tmpBuffer_A, tmpBuffer_B, quotient, maxBlockSize);

            dc->row[j].messageSize = maxBlockSize;

            free(dc->row[j].messageBuf);
            dc->row[j].messageBuf = (uint8_t *)calloc(dc->row[j].messageSize, sizeof(uint8_t));
            memcpy(dc->row[j].messageBuf, tmpBuffer_A, dc->row[j].messageSize);

            dc->row[j].coes->elem[i - j] = 0;
        }
        // convert diagonal to 1
        if (dc->row[i].coes->elem[0] != 1)
        {
            galois_multiply_region(dc->row[i].messageBuf, galois_divide(1, dc->row[i].coes->elem[0]), dc->row[i].messageSize);
            dc->row[i].coes->elem[0] = 1;
        }
        // save recovered packet
        int sourceid = win_s + i;

        if (dc->recovered[sourceid % DEC_ALLOC].Buf != NULL)
        {
            // overwrite (i.e., "flush") previous older source packet
            free(dc->recovered[sourceid % DEC_ALLOC].Buf);
        }
        dc->recovered[sourceid % DEC_ALLOC].Buf = (uint8_t *)calloc(dc->row[i].messageSize, sizeof(uint8_t));
        memcpy(dc->recovered[sourceid % DEC_ALLOC].Buf, dc->row[i].messageBuf, dc->row[i].messageSize);
        dc->recovered[sourceid % DEC_ALLOC].Size = dc->row[i].messageSize;
        dc->recovered[sourceid % DEC_ALLOC].idx = sourceid;

        free(dc->row[i].messageBuf);
        dc->row[i].messageBuf = NULL;
        free(dc->row[i].coes->elem);
        dc->row[i].coes->elem = NULL;
        free(dc->row[i].coes);
        dc->row[i].coes = NULL;
    }

    int re_index;

    for (re_index = dc->win_s; re_index <= dc->win_e; re_index++)
    {
        int total_size = 0;
        // 不存在小于SOURCEBLOCK_COST的sourceblock，所以若不满足下面的判断，则后续的内容一定是解码出来的0
        while (total_size < dc->row[re_index - dc->win_s].messageSize - SOURCEBLOCK_COST)
        {
            uint16_t single_pl_size = read16FromBuffer((uint8_t *)dc->recovered[re_index % DEC_ALLOC].Buf + total_size); // 读取sourceblock的大小
            if (single_pl_size == 0)
            {
                // 读取不到sourceblock的大小，说明小包拆完了
                break;
            }
            uint8_t separate_buf[2048];
            uint16_t single_size = single_pl_size + SOURCEBLOCK_COST;
            memcpy(separate_buf, dc->recovered[re_index % DEC_ALLOC].Buf + total_size, single_size);
            total_size += single_size;

            std::shared_ptr<trevi::SourceBlock> d1sb = std::make_shared<trevi::SourceBlock>(single_size, separate_buf);
            const uint32_t small_packet_idx = d1sb->get_small_packet_idx();
            const uint32_t next_expected = static_cast<uint32_t>(dc->small_paket_inorder + 1);
            if (small_packet_idx >= next_expected)
            {
                uploadData(d1sb);
                dc->small_paket_inorder = static_cast<int>(small_packet_idx);
            }
            else
            {
                // ------输出重复解码的包------
                // cout << "current inorder = " << dc->small_paket_inorder << "; but current upload idx = " << d1sb->get_small_packet_idx() << endl;
            }
        }
    }

    // Deactivate
    n_row_sub_ops = 0;
    dc->inorder = dc->win_e;
    dc->dof = 0;
    dc->win_s = -1;
    dc->win_e = -1;
    dc->active = 0;
    return 0;
}

int trevi::Dec_RS::sub_decoder(int dec_s, int early_win_s)
{
    int num_dec = 0;
    int sub_dof = 0;
    int sub_dof_need = 0;
    int width = dc->win_e - early_win_s + 1;
    for (int m = dec_s; m < width; m++)
    {
        // 找到最小可解码的子矩阵
        if (dc->row[m].coes != NULL)
        {
            if (dc->row[m].coes->len + (m - dec_s) > sub_dof_need)
            {
                sub_dof_need = dc->row[m].coes->len + (m - dec_s);
            }
            sub_dof++;
            if (sub_dof == sub_dof_need)
            {
                uint8_t quotient;
                int len;
                int i, j;
                for (i = m; i >= dec_s; i--)
                {
                    for (j = dec_s; j < i; j++)
                    {
                        len = dc->row[j].coes->len;
                        if (j + len <= i || dc->row[j].coes->elem[i - j] == 0)
                            continue;
                        quotient = galois_divide(dc->row[j].coes->elem[i - j], dc->row[i].coes->elem[0]);

                        int maxBlockSize = (dc->row[j].messageSize >= dc->row[i].messageSize) ? dc->row[j].messageSize : dc->row[i].messageSize;

                        uint8_t tmpBuffer_A[maxBlockSize];
                        uint8_t tmpBuffer_B[maxBlockSize];

                        memset(tmpBuffer_A, 0, maxBlockSize);
                        memset(tmpBuffer_B, 0, maxBlockSize);

                        memcpy(tmpBuffer_A, dc->row[j].messageBuf, dc->row[j].messageSize);
                        memcpy(tmpBuffer_B, dc->row[i].messageBuf, dc->row[i].messageSize);

                        galois_multiply_add_region(tmpBuffer_A, tmpBuffer_B, quotient, maxBlockSize);

                        dc->row[j].messageSize = maxBlockSize;

                        free(dc->row[j].messageBuf);
                        dc->row[j].messageBuf = (uint8_t *)calloc(dc->row[j].messageSize, sizeof(uint8_t));
                        memcpy(dc->row[j].messageBuf, tmpBuffer_A, dc->row[j].messageSize);

                        dc->row[j].coes->elem[i - j] = 0;
                    }
                    // convert diagonal to 1
                    if (dc->row[i].coes->elem[0] != 1)
                    {
                        galois_multiply_region(dc->row[i].messageBuf, galois_divide(1, dc->row[i].coes->elem[0]), dc->row[i].messageSize);
                        dc->row[i].coes->elem[0] = 1;
                    }
                    // save recovered packet
                    int sourceid = early_win_s + i;

                    if (dc->recovered[sourceid % DEC_ALLOC].Buf != NULL)
                    {
                        // overwrite (i.e., "flush") previous older source packet
                        free(dc->recovered[sourceid % DEC_ALLOC].Buf);
                    }
                    dc->recovered[sourceid % DEC_ALLOC].Buf = (uint8_t *)calloc(dc->row[i].messageSize, sizeof(uint8_t));
                    memcpy(dc->recovered[sourceid % DEC_ALLOC].Buf, dc->row[i].messageBuf, dc->row[i].messageSize);
                    dc->recovered[sourceid % DEC_ALLOC].Size = dc->row[i].messageSize;
                    dc->recovered[sourceid % DEC_ALLOC].idx = sourceid;

                    free(dc->row[i].messageBuf);
                    dc->row[i].messageBuf = NULL;
                    free(dc->row[i].coes->elem);
                    dc->row[i].coes->elem = NULL;
                    free(dc->row[i].coes);
                    dc->row[i].coes = NULL;
                }

                int re_index;

                for (re_index = dec_s; re_index <= m; re_index++)
                {
                    int total_size = 0;
                    while (total_size < dc->row[re_index].messageSize - SOURCEBLOCK_COST)
                    {
                        uint16_t single_pl_size = read16FromBuffer((uint8_t *)dc->recovered[(re_index + early_win_s) % DEC_ALLOC].Buf + total_size);
                        if (single_pl_size == 0)
                        {
                            break;
                        }
                        uint8_t separate_buf[2048];
                        uint16_t single_size = single_pl_size + SOURCEBLOCK_COST;
                        memcpy(separate_buf, (uint8_t *)dc->recovered[(re_index + early_win_s) % DEC_ALLOC].Buf + total_size, single_size);
                        total_size += single_size;

                        std::shared_ptr<trevi::SourceBlock> d1sb = std::make_shared<trevi::SourceBlock>(single_size, separate_buf);
                        const uint32_t small_packet_idx = d1sb->get_small_packet_idx();
                        const uint32_t next_expected = static_cast<uint32_t>(dc->small_paket_inorder + 1);
                        if (small_packet_idx >= next_expected)
                        {
                            uploadData(d1sb);
                            dc->small_paket_inorder = static_cast<int>(small_packet_idx);
                        }
                        else
                        {
                            // ------输出重复解码的包------
                            // cout << "current inorder = " << dc->small_paket_inorder << "; but current upload idx = " << d1sb->get_small_packet_idx() << endl;
                        }
                    }
                }

                num_dec = m - dec_s + 1;
                dc->dof = dc->dof - num_dec;
                dc->win_s = dc->win_s + num_dec;
                dc->inorder = dc->win_s - 1;
                return num_dec;
            }
        }
        else
        {
            break;
        }
    }
    return num_dec;
}

void trevi::Dec_RS::shiftwindow(int new_wine)
{
    int shift = new_wine - dc->win_e > _decodingWindowSize ? _decodingWindowSize : (new_wine - dc->win_e);
    int early_win_s = dc->win_s;
    int i, num_dec;
    for (i = 0; i < shift; i++)
    {
        if (dc->row[i].coes != NULL)
        {
            // 检测有无可传输的packet
            num_dec = sub_decoder(i, early_win_s);
            if (num_dec != 0)
            {
                i = i + num_dec - 1;
                continue;
            }
            if (dc->row[i].messageBuf != NULL)
            {
                free(dc->row[i].messageBuf);
                dc->row[i].messageBuf = NULL;
            }
            if (dc->row[i].coes->elem != NULL)
            {
                free(dc->row[i].coes->elem);
                dc->row[i].coes->elem = NULL;
            }
            free(dc->row[i].coes);
            dc->row[i].coes = NULL;
            dc->dof--;
            dc->win_s++;
        }
        else
        {
            dc->win_s++;
        }
    }
    if (i < _decodingWindowSize)
    {
        // ------------ 移动 row（包含 coes、messageBuf、messageSize、timestamp） --------------
        int remain = _decodingWindowSize - i;
        RowMessage *row_temp = (RowMessage *)calloc(_decodingWindowSize, sizeof(RowMessage));
        memcpy(row_temp, &dc->row[i], remain * sizeof(RowMessage));
        memcpy(dc->row, row_temp, _decodingWindowSize * sizeof(RowMessage));
        free(row_temp);
    }
    else
    {
        // new_wine - dc->win_e > _decodingWindowSize时，需要把没收到但也推掉的部分置零
        dc->win_s = new_wine - _decodingWindowSize + 1;
    }
}

void trevi::Dec_RS::clear_window()
{
    if (dc->active == 1)
    {
        shiftwindow(dc->win_e + _decodingWindowSize);
        dc->dof = 0;
        dc->win_s = -1;
        dc->win_e = -1;
        dc->active = 0;
    }
}

void trevi::Dec_RS::uploadData(std::shared_ptr<trevi::SourceBlock> d1sb)
{
    // Judging CRC
    if (!d1sb->isCorrectCRC())
    {
        num_error++;
        cout << "Received incorrect packet, current num_error is " << num_error << endl;
        return;
    }
    decodedData _decodedData;
    _decodedData.pkt_idx = d1sb->get_small_packet_idx();
    memcpy(_decodedData.buffer, d1sb->payload_ptr(), d1sb->payload_size());
    _decodedData.size = d1sb->payload_size();
    decodedDeque.push_back(_decodedData);
}
