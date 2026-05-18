#pragma once

#include <deque>
#include "sourceblock.h"
#include "trevi.h"
#include "mt19937ar.h"

#define DEC_ALLOC 10000         // buffer space allocated at decoder for recovered source packets
#define BIG_PACKET_ALLOC 1000   // buffer space allocated for big packets
#define WIN_ALLOC 10000         // buffer space allocated for decoding window
#define SOURCEBLOCK_COST 8      // The total overhead of Sourceblock head and tail

typedef struct row_vector
{
    int len;
    uint8_t *elem;
} ROW_VEC;

struct packet
{
    int win_size;
    int pktsize;    // Payloadsize
    int win_s; // start of repair encoding window
    int win_e; // end of repair encoding window
    uint8_t *coes;  // (win_e-win_s+1) encoding coefficients
    uint8_t *syms;  // source or coded symbols
};

struct RecoveredBuffer
{
    uint8_t *Buf;
    int Size;
    uint32_t idx;
};

struct RowMessage
{
    ROW_VEC *coes;
    uint8_t *messageBuf;
    int messageSize;
    uint64_t timestamp;
};

struct Ldecoder
{
    struct packet *pbuf; // a single packet buffer for deserialize
    int active;          // whether the decoder is active
    int inorder;         // index of the last in-order received packet
    int win_s;           // start of decoding window
    int win_e;           // end of decoding window
    int dof;             // received DoF in the decoding window
    RowMessage *row;
    RecoveredBuffer *recovered;
    MT19937 prng;

    int small_paket_inorder;
};

typedef struct
{
    uint32_t pkt_idx;
    uint8_t buffer[2048];
    unsigned int size;
} decodedData;

namespace trevi
{
    class Decoder;

    class StreamDecoder
    {
        friend class Decoder;

    public:
        virtual ~StreamDecoder() = default;

        virtual void addCodeBlock(uint8_t *buffer, int bufferSize) = 0;
        virtual void clear_window() = 0;

        int code_type;

        std::deque<decodedData> decodedDeque;

        int cpsum_bench;
        int end_bench_flag;

        int _decodingWindowSize;

    private:
    protected:
    };
}
