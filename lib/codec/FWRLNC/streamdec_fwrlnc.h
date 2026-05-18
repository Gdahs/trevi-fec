#pragma once

#include <cstdint>
#include <memory>
#include <deque>
#include <map>
#include "codeblock_fwrlnc.h"
#include "sourceblock.h"
#include "galois.h"
#include "streamdecoder.h"

typedef struct
{
    std::map<uint8_t, std::shared_ptr<trevi::FWRLNC_Block>> small_packets;
    int big_packet_idx;
} fwrlnc_dec_big_packet;

namespace trevi
{
    class Decoder;

    class Dec_FWRLNC : public StreamDecoder
    {
        friend class Decoder;

    public:
        Dec_FWRLNC(uint16_t decodingWindowSize, int interleavingSize);
        virtual ~Dec_FWRLNC();

        void addCodeBlock(uint8_t *buffer, int bufferSize);
        uint64_t get_current_ts_ms();
        void decode_packet(std::shared_ptr<trevi::FWRLNC_Block> cb);
        int receive_packet(struct packet *pkt);
        int activate_decoder(struct packet *pkt);
        int process_packet(struct packet *pkt);
        int deactivate_decoder();
        int sub_decoder(int dec_s, int early_win_s);
        void shiftwindow(int win_e);
        void clear_window();

        void uploadData(std::shared_ptr<trevi::SourceBlock> d1sb);
        double count;
        fwrlnc_dec_big_packet *big_packet_cache;

    private:
        struct Ldecoder *dc;
        struct packet *pkt;
        
        int _interleavingSize;

        int num_error;
    protected:
    };
}
