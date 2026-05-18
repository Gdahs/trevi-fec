#pragma once

#include <map>
#include <cstdint>
#include <mutex>
#include "streamencoder.h"
#include "trevi.h"

namespace trevi
{
    class StreamEncoder;

    class Encoder
    {
    public:
        Encoder();
        virtual ~Encoder();

        void addStream(int stremaId, StreamEncoder *encoder);
        void removeStream(int streamId);

        bool hasEncodedBlocks();
        int getEncodedBlock(uint8_t *buffer);
        int set_fec_header(uint8_t *buffer, uint8_t code_type, uint8_t streamId);
        void setStreamCoderate(int streamId, int nsrc, int ncode);

        void encode_source(int streamId, uint8_t *buffer, int bufferSize);
        void encode_repair();

        void set_fec_enable(int streamId, int flag_enable);
        
        int get_opt_enc_num(int streamId);
        void enable_continuous_repair(int streamId, int flag_enable);

        void setFeedbackPeer(int streamId, int fb_peer);
        void setFeedbackLocal(int streamId, int fb_local);

    private:
        std::map<uint8_t, StreamEncoder *> _encoders;
        uint32_t _smallPktIdx;
        std::mutex enc_mtx;

    protected:
    };
}
