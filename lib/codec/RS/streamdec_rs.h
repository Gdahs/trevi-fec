#pragma once

#include <cstdint>
#include <memory>
#include <deque>
#include <map>
#include "codeblock_rs.h"
#include "sourceblock.h"
#include "galois.h"
#include "streamdecoder.h"

typedef struct
{
    std::map<uint8_t, std::shared_ptr<trevi::RS_Block>> small_packets;
    int big_packet_idx;
} rs_dec_big_packet;

namespace trevi
{
    class Decoder;

    class Dec_RS : public StreamDecoder
    {
        friend class Decoder;

    public:
        Dec_RS(uint16_t decodingWindowSize);
        virtual ~Dec_RS();

        void addCodeBlock(uint8_t *buffer, int bufferSize);
        uint64_t get_current_ts_ms();
        std::string ts_to_readable(uint64_t ts_ms);
        void decode_packet(std::shared_ptr<trevi::RS_Block> cb);
        int receive_packet(struct packet *pkt);
        int activate_decoder(struct packet *pkt);
        int process_packet(struct packet *pkt);
        int deactivate_decoder();
        int sub_decoder(int dec_s, int early_win_s);
        void shiftwindow(int win_e);
        void clear_window();

        void uploadData(std::shared_ptr<trevi::SourceBlock> d1sb);
        double count;
        rs_dec_big_packet *big_packet_cache;

    private:
        struct Ldecoder *dc;
        struct packet *pkt;

        uint8_t *encoder_matrix;

        int num_error;
    protected:
    };
}
