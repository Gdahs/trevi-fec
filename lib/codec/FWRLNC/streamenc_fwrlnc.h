#pragma once

#include <memory>
#include <random>
#include <cstdint>
#include "codeblock_fwrlnc.h"
#include "sourceblock.h"
#include "streamencoder.h"

typedef struct
{
    uint8_t buffer[2048];
    unsigned int size;
} fwrlnc_enc_big_packet;

namespace trevi
{
    class Encoder;
    class Enc_FWRLNC : public StreamEncoder
    {

        friend class Encoder;

    public:
        Enc_FWRLNC(int num_source_per_block = 1, int num_repair_per_block = 1, int encodingWindowSize = 32, int sticky_pktsize = 0, int interleavingSize = 1);
        ~Enc_FWRLNC();

        void dumpEncodingWindow();
        void setCodeRate(int nsrc, int ncode);

        void package_source(std::shared_ptr<trevi::SourceBlock> sb);
        void package_repair();

        MT19937 prng;
        uint8_t _co;
        int opt_enc_num;

        fwrlnc_enc_big_packet big_packet;
        int current_size;
        uint8_t num_frag;

    private:
        void init();

        uint32_t big_packet_idx;
        uint32_t _encodingWindowSize;

        int _sticky_pktsize;
        int _interleavingSize;

        std::deque<uint32_t> _encodingWindow;
        std::deque<fwrlnc_enc_big_packet> _big_packet_cache;

        void pushSourceBlock(std::shared_ptr<trevi::SourceBlock> sb, uint8_t fin_flag);
        std::shared_ptr<trevi::FWRLNC_Block> createEncodedBlock();

        uint32_t Win_End_Idx();

        std::default_random_engine generator;
        std::default_random_engine degree_generator;

    protected:
    };
}
