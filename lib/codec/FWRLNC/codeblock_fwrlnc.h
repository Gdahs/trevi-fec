#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include "datablock.h"
#include "utils.h"

namespace trevi
{
    class FWRLNC_Block : public DataBlock
    {
    public:
        // Constructor from payload
        FWRLNC_Block(uint16_t mtu, uint8_t *payloadBuffer, int payloadSize);

        // Constructor from raw buffer
        FWRLNC_Block(uint8_t *rawBuffer, int rawBufferSize);

        virtual ~FWRLNC_Block();

        int getPayLoadSize();
        virtual void *payload_ptr();

        void set_source_num(uint8_t value);
        uint8_t get_source_num();

        void set_repair_num(uint8_t value);
        uint8_t get_repair_num();

        void set_repair_offset(uint8_t value);
        uint8_t get_repair_offset();

        void set_fin_flag(uint8_t value);
        uint8_t get_fin_flag();

        void set_small_packet_offset(uint8_t value);
        uint8_t get_small_packet_offset();

        void set_encode_win_size(uint16_t value);
        uint16_t get_encode_win_size();

        void set_win_end_idx(uint32_t value);
        uint32_t get_win_end_idx();

        std::shared_ptr<FWRLNC_Block> clone();

    private:

        static const int FWRLNC_BLOCK_HEADER_SIZE = 10;
        static const int FWRLNC_BLOCK_SOURCE_NUM_OFFSET = 0;
        static const int FWRLNC_BLOCK_REPAIR_NUM_OFFSET = 1;
        static const int FWRLNC_BLOCK_REPAIR_OFFSET_OFFSET = 2;
        static const int FWRLNC_BLOCK_FIN_FLAG_AND_SMALL_PACKET_OFFSET_OFFSET = 3;
        static const int FWRLNC_BLOCK_ENCODE_WIN_SIZE_OFFSET = 4;
        static const int FWRLNC_BLOCK_WIN_END_IDX_OFFSET = 6;

    protected:
    };
}
