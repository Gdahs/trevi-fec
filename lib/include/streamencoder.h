#pragma once

#include <deque>
#include "sourceblock.h"
#include "trevi.h"
#include "mt19937ar.h"

typedef struct
{
    uint8_t buffer[2048];
    unsigned int size;
} encodedData;

namespace trevi
{
    class Encoder;
    class StreamEncoder
    {

        friend class Encoder;

    public:
        virtual ~StreamEncoder() = default;

        virtual void dumpEncodingWindow() = 0;
        virtual void setCodeRate(int nsrc, int ncode) = 0;
        virtual void package_source(std::shared_ptr<trevi::SourceBlock> sb) = 0;
        virtual void package_repair() = 0;

        int code_type;
        int fec_enable;
        int _num_source_per_block;
        int _num_repair_per_block;
        int repair_cnt;
        bool flag_cont_repair;

        std::deque<encodedData> encodedDeque;

    private:
    protected:
    };
}
