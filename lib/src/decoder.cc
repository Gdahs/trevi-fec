#include <iostream>
#include <string.h>
#include <algorithm>
#include <unistd.h>
#include "decoder.h"
#include "streamdec_fwrlnc.h"
#include "streamdec_iwrlnc.h"

using namespace std;

trevi::Decoder::Decoder()
{
}

trevi::Decoder::~Decoder()
{
}

void trevi::Decoder::addStream(int streamId, StreamDecoder *decoder)
{
    _decoders.insert(std::make_pair(streamId, decoder));
    return;
}

void trevi::Decoder::removeStream(int streamId)
{
    auto kv = _decoders.find(streamId);
    if (kv != _decoders.end())
    {
        _decoders.erase(kv);
    }
}

void trevi::Decoder::addCodeBlock(int streamId, uint8_t codetype, uint8_t *buffer, int bufferSize)
{
    if (_decoders.find(streamId) != _decoders.end())
    {
        StreamDecoder *sd = _decoders[streamId];
        if (codetype == 0)
        {
            decodedData dd;
            dd.pkt_idx = 0;
            memcpy(dd.buffer, buffer + FEC_HEAD, bufferSize - FEC_HEAD);
            dd.size = bufferSize - FEC_HEAD;
            sd->decodedDeque.push_back(dd);
        }
        else
        {
            sd->addCodeBlock(buffer + FEC_HEAD, bufferSize - FEC_HEAD);
        }
    }
}

void trevi::Decoder::onNewDecodeOutput(std::shared_ptr<trevi::SourceBlock> _output)
{
    _outputQueue.push_back(_output);
}

bool trevi::Decoder::available()
{
    bool ret = false;
    for (auto kv : _decoders)
    {
        if (kv.second->decodedDeque.size() > 0)
        {
            ret = true;
            break;
        }
    }
    return ret;
}

int trevi::Decoder::pop(uint8_t *buffer, unsigned int *packetSeqIdx)
{
    for (auto kv : _decoders)
    {
        if (kv.second->decodedDeque.size() > 0)
        {
            int size = kv.second->decodedDeque.front().size;
            *packetSeqIdx = kv.second->decodedDeque.front().pkt_idx;
            memcpy(buffer, kv.second->decodedDeque.front().buffer, size);
            kv.second->decodedDeque.pop_front();
            return size;
        }
    }
    return -1;
}

void trevi::Decoder::clear()
{
    _outputQueue.clear();
}

void trevi::Decoder::bench_start(int streamId, int cpsum_bench)
{
    if (_decoders.find(streamId) != _decoders.end())
    {
        StreamDecoder *sd = _decoders[streamId];
        sd->cpsum_bench = cpsum_bench;
    }
}

int trevi::Decoder::bench_end(int streamId)
{
    if (_decoders.find(streamId) != _decoders.end())
    {
        StreamDecoder *sd = _decoders[streamId];
        return sd->end_bench_flag;
    }
    return -1;
}

void trevi::Decoder::clear_dc_win(int streamId)
{
    if (_decoders.find(streamId) != _decoders.end())
    {
        StreamDecoder *sd = _decoders[streamId];
        sd->clear_window();
    }
}

int trevi::Decoder::getFeedback(int streamId)
{
    if (_decoders.find(streamId) != _decoders.end())
    {
        StreamDecoder *sd = _decoders[streamId];
        if (sd->code_type == IW_RLNC)
        {
            Dec_IWRLNC *dec_iwrlnc = dynamic_cast<Dec_IWRLNC *>(sd);
            return dec_iwrlnc->dc->inorder;
        }
    }
    return -1;
}

void trevi::Decoder::set_decodeWindowSize(int streamId, int WindowSize)
{
    if (_decoders.find(streamId) != _decoders.end())
    {
        StreamDecoder *sd = _decoders[streamId];
        if (sd->code_type == RS && sd->_decodingWindowSize != WindowSize)
        {
            sd->clear_window();
        }
        sd->_decodingWindowSize = WindowSize;
    }
}
