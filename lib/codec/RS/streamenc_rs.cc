#include <iostream>
#include <memory>
#include <random>
#include <set>
#include <chrono>
#include <iomanip>
#include <cstring>
#include <omp.h>
#include "streamenc_rs.h"
#include "galois.h"
#include "rs.h"

using namespace std;

trevi::Enc_RS::Enc_RS(int num_source_per_block, int num_repair_per_block, int sticky_pktsize)
{
    _num_source_per_block = num_source_per_block;
    _num_repair_per_block = num_repair_per_block;
    _encodingWindowSize = &_num_source_per_block;
    _sticky_pktsize = sticky_pktsize;
    
    init();
}

trevi::Enc_RS::~Enc_RS()
{
}

void trevi::Enc_RS::init()
{
    code_type = RS;
    fec_enable = 1;
    big_packet_idx = 0;
    current_size = 0;
    num_frag = 0;
    repair_cnt = -1;
    flag_cont_repair = false;
    opt_enc_num = 0;
    srand(time(NULL));
    generator.seed(std::chrono::system_clock::now().time_since_epoch().count());
    degree_generator.seed(std::chrono::system_clock::now().time_since_epoch().count());
    constructField(8);

    int k = _num_source_per_block;
    int r = 255 - k;
    encoder_matrix = (uint8_t*)malloc((k+r)*k);
    of_rs_2m_build_encoding_matrix(encoder_matrix, k, r);

    /* 打印编码矩阵 */
    for (int i = 0; i < k + r; i++)
    {
        for (int j = 0; j < k; j++)
        {
            printf("%3u ", encoder_matrix[i * k + j]);
        }
        printf("\n"); // 每打印完一行就换行
    }
    /* 打印编码矩阵 */
}

void trevi::Enc_RS::package_source(std::shared_ptr<trevi::SourceBlock> sb)
{
    memcpy(big_packet.buffer + current_size, sb->buffer_ptr(), sb->buffer_size());
    current_size += sb->buffer_size();
    num_frag++;

    // 是否到达粘包上限
    if (current_size > _sticky_pktsize)
    {
        while (_encodingWindow.size() >= *_encodingWindowSize)
        {
            _encodingWindow.pop_front();
            _big_packet_cache.pop_front();
        }
		
        big_packet.size = current_size;
        _encodingWindow.push_back(big_packet_idx);
        _big_packet_cache.push_back(big_packet);

        pushSourceBlock(sb, 1);
        current_size = 0;
        num_frag = 0;
        big_packet_idx++;
        if (big_packet_idx % _num_source_per_block == 0)
        {
            repair_cnt = 0;
        }
    }
    else
    {
        pushSourceBlock(sb, 0);
    }
}

void trevi::Enc_RS::package_repair()
{
    auto polbak = createEncodedBlock(_num_source_per_block + repair_cnt);
    if (polbak != nullptr)
    {
        polbak->set_source_num(_num_source_per_block);
        polbak->set_repair_num(_num_repair_per_block);
        polbak->set_repair_offset(repair_cnt);
        polbak->set_fin_flag(1);
        polbak->set_small_packet_offset(1);
        encodedData _encodedData;
        memcpy(_encodedData.buffer, polbak->buffer_ptr(), polbak->buffer_size());
        _encodedData.size = polbak->buffer_size();
        encodedDeque.push_back(_encodedData);
    }
    repair_cnt++;
    if (repair_cnt == _num_repair_per_block && flag_cont_repair == false)
    {
        repair_cnt = -1;
    }
}

void trevi::Enc_RS::pushSourceBlock(std::shared_ptr<trevi::SourceBlock> sb, uint8_t fin_flag)
{
    std::shared_ptr<trevi::RS_Block> cb_source = std::make_shared<trevi::RS_Block>(sb->buffer_size(), (uint8_t *)sb->buffer_ptr(), sb->buffer_size());

    cb_source->set_source_num(_num_source_per_block);
    cb_source->set_repair_num(_num_repair_per_block);
    cb_source->set_repair_offset(0);
    cb_source->set_fin_flag(fin_flag);
    cb_source->set_small_packet_offset(num_frag);
    cb_source->set_encode_win_size(0);  
    cb_source->set_win_end_idx(big_packet_idx);

    encodedData _encodedData;
    memcpy(_encodedData.buffer, cb_source->buffer_ptr(), cb_source->buffer_size());
    _encodedData.size = cb_source->buffer_size();
    encodedDeque.push_back(_encodedData);
}

std::shared_ptr<trevi::RS_Block> trevi::Enc_RS::createEncodedBlock(int row)
{
    int i;

    // Compute MTU for current set of blocks
    int maxBlockSize = 0;
    const int windowSize = static_cast<int>(_encodingWindow.size());
    for (i = 0; i < windowSize; ++i)
    {
        rs_enc_big_packet curPkt = _big_packet_cache[i];
        const int curSize = static_cast<int>(curPkt.size);
        if (curSize > maxBlockSize)
        {
            maxBlockSize = curSize;
        }
    }

    uint8_t tmpBuffer_A[maxBlockSize];
    uint8_t tmpBuffer_B[maxBlockSize];
    memset(tmpBuffer_A, 0, maxBlockSize);
    for (i = 0; i < windowSize; ++i)
    {
        uint8_t _co =  encoder_matrix[row * _num_source_per_block + i];
        rs_enc_big_packet curPkt = _big_packet_cache[i];
        memset(tmpBuffer_B, 0, maxBlockSize);
        trevi_memcpy(tmpBuffer_B, curPkt.buffer, curPkt.size);
        galois_multiply_add_region(tmpBuffer_A, tmpBuffer_B, _co, maxBlockSize); // current pkt payload|source payload|coefficient|pktsize
        opt_enc_num++;
    }

    std::shared_ptr<trevi::RS_Block> cb_repair = std::make_shared<trevi::RS_Block>(maxBlockSize, (uint8_t *)tmpBuffer_A, (int)maxBlockSize);

    cb_repair->set_encode_win_size(_encodingWindow.size());
    cb_repair->set_win_end_idx(Win_End_Idx());
    return cb_repair;
}


uint32_t trevi::Enc_RS::Win_End_Idx()
{
    return _encodingWindow.back();
}

void trevi::Enc_RS::dumpEncodingWindow()
{
    const int windowSize = static_cast<int>(_encodingWindow.size());
    for (int i = 0; i < windowSize; ++i)
    {
        cout << _encodingWindow[i] << " ";
    }
    cout << endl;
}

void trevi::Enc_RS::setCodeRate(int nsrc, int ncode)
{
    if (nsrc > 0)
        _num_source_per_block = nsrc;

    if (ncode >= 0)
        _num_repair_per_block = ncode;
}
