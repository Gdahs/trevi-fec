#pragma once

#include <iostream>
#include "datablock.h"

namespace trevi
{
    class SourceBlock : public trevi::DataBlock
    {
    public:
        // From payload
        SourceBlock(uint8_t *payloadBuffer, int payloadSize);

        // From Raw Buffer
        SourceBlock(int bufferSize, uint8_t *rawBuffer);

        virtual ~SourceBlock();

        virtual uint16_t payload_size();
        virtual void *payload_ptr();

        uint32_t get_small_packet_idx();
        void set_small_packet_idx(uint32_t value);

        virtual void *footer_ptr();
        void updateCRC();
        uint16_t readCRC();
        uint16_t computeCRC();
        bool isCorrectCRC();

        void dumpEncPayload();
        void dumpDecPayload();

    private:
        static const int SOURCEBLOCK_HEADER_SIZE = 6;
        static const int SOURCEBLOCK_SMALL_PACKET_IDX_OFFSET = 2;
        static const int SOURCEBLOCK_FOOTER_SIZE = 2;
        void setPayloadSize(uint16_t plSize);

    protected:
    };
}
