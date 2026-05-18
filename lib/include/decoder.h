#pragma once

#include <map>
#include <deque>
#include <cstdint>
#include "streamdecoder.h"

namespace trevi
{
    class StreamDecoder;
    
    class Decoder
    {
    public:
        Decoder();
        virtual ~Decoder();

        void addStream(int streamId, StreamDecoder *decoder);
        void removeStream(int streamId);

        void addCodeBlock(int streamId, uint8_t codetype, uint8_t *buffer, int bufferSize);

        void onNewDecodeOutput(std::shared_ptr<trevi::SourceBlock> _output);

        bool available();
        int pop(uint8_t *buffer, unsigned int *packetSeqIdx);

        void clear();

        void bench_start(int streamId, int cpsum_bench);
        int bench_end(int streamId);

        void clear_dc_win(int streamId);

        int getFeedback(int streamId);

        void set_decodeWindowSize(int streamId, int WindowSize);

    private:
        std::deque<std::shared_ptr<trevi::SourceBlock>> _outputQueue;
        std::map<uint8_t, StreamDecoder *> _decoders;

    protected:
    };
}
