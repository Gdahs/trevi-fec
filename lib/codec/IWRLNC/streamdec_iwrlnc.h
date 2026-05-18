#pragma once

#include <cstdint>
#include <memory>
#include <deque>
#include <map>
#include "codeblock_iwrlnc.h"
#include "sourceblock.h"
#include "galois.h"
#include "streamdecoder.h"

typedef struct
{
    std::map<uint8_t, std::shared_ptr<trevi::IWRLNC_Block>> small_packets;
    int big_packet_idx;
} iwrlnc_dec_big_packet;

namespace trevi
{
    class Decoder;

    class Dec_IWRLNC : public StreamDecoder
    {
        friend class Decoder;

    public:
        Dec_IWRLNC();
        virtual ~Dec_IWRLNC();

        void addCodeBlock(uint8_t *buffer, int bufferSize);
        uint64_t get_current_ts_ms();
        void decode_packet(std::shared_ptr<trevi::IWRLNC_Block> cb);
        int receive_packet(struct packet *pkt);
        int activate_decoder(struct packet *pkt);
        int process_packet(struct packet *pkt);
        int deactivate_decoder();
        int sub_decoder(int dec_s, int early_win_s);
        void shiftwindow();
        void clear_window();

        void uploadData(std::shared_ptr<trevi::SourceBlock> d1sb);
        double count;
        iwrlnc_dec_big_packet *big_packet_cache;

    private:
        struct Ldecoder *dc;
        struct packet *pkt;
        
        int num_error;
    protected:
    };
}
