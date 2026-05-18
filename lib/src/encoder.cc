#include <iostream>
#include <string.h>
#include "encoder.h"
#include "streamenc_fwrlnc.h"
#include "streamenc_iwrlnc.h"
#include "streamenc_rs.h"

using namespace std;

trevi::Encoder::Encoder()
{
    _smallPktIdx = 0;
}

trevi::Encoder::~Encoder()
{
}

void trevi::Encoder::addStream(int streamId, StreamEncoder *encoder)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    _encoders.insert(std::make_pair(streamId, encoder));
    return;
}

void trevi::Encoder::removeStream(int streamId)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    auto kv = _encoders.find(streamId);
    if (kv != _encoders.end())
    {
        _encoders.erase(kv);
    }
}

bool trevi::Encoder::hasEncodedBlocks()
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    bool ret = false;
    for (auto kv : _encoders)
    {
        if (kv.second->encodedDeque.size() > 0)
        {
            ret = true;
            break;
        }
    }
    return ret;
}

int trevi::Encoder::getEncodedBlock(uint8_t *buffer)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    for (auto kv : _encoders)
    {
        if (kv.second->encodedDeque.size() > 0)
        {
            int size = kv.second->encodedDeque.front().size;
            memcpy(buffer + FEC_HEAD, kv.second->encodedDeque.front().buffer, size);
            kv.second->encodedDeque.pop_front();
            if (kv.second->fec_enable == 0 || kv.second->_num_repair_per_block == 0)
            {
                set_fec_header(buffer, 0, kv.first);
            }
            else
            {
                set_fec_header(buffer, kv.second->code_type, kv.first);
            }

            return size + FEC_HEAD;
        }
    }
    return -1;
}

int trevi::Encoder::set_fec_header(uint8_t *buffer, uint8_t code_type, uint8_t streamId)
{
    if (buffer == NULL)
    {
        return -1;
    }

    code_type &= 0x07;
    streamId &= 0x1F;

    unsigned char header_byte = (code_type << 5) | streamId;

    buffer[0] = header_byte;
    return 0;
}

void trevi::Encoder::setStreamCoderate(int streamId, int nsrc, int ncode)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    if (_encoders.find(streamId) != _encoders.end())
    {
        trevi::StreamEncoder *se = _encoders[streamId];
        se->setCodeRate(nsrc, ncode);
    }
}

void trevi::Encoder::encode_source(int streamId, uint8_t *buffer, int bufferSize)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    if (_encoders.find(streamId) != _encoders.end())
    {
        StreamEncoder *se = _encoders[streamId];
        if (se->fec_enable == 0  || se->_num_repair_per_block == 0)
        {
            encodedData ed;
            memcpy(ed.buffer, buffer, bufferSize);
            ed.size = bufferSize;
            se->encodedDeque.push_back(ed);
        }
        else
        {
            std::shared_ptr<trevi::SourceBlock> sb = std::make_shared<trevi::SourceBlock>(buffer, bufferSize);
            sb->set_small_packet_idx(_smallPktIdx++);
            sb->updateCRC();
            se->package_source(sb);
        }
    }
}

void trevi::Encoder::encode_repair()
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    for (auto kv : _encoders)
    {
        if (kv.second->fec_enable == 0 || kv.second->_num_repair_per_block == 0)
        {
            return;
        }
        if (kv.second->repair_cnt >= 0 || kv.second->flag_cont_repair)
        {
            kv.second->package_repair();
        }
    }
}

void trevi::Encoder::set_fec_enable(int streamId, int flag_enable)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    if (_encoders.find(streamId) != _encoders.end())
    {
        StreamEncoder *se = _encoders[streamId];
        se->fec_enable = flag_enable;
    }
}

int trevi::Encoder::get_opt_enc_num(int streamId)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    if (_encoders.find(streamId) != _encoders.end())
    {
        StreamEncoder *se = _encoders[streamId];
        switch (se->code_type)
        {
            case FW_RLNC:
            {
                Enc_FWRLNC *enc_fwrlnc = dynamic_cast<Enc_FWRLNC *>(se);
                return enc_fwrlnc->opt_enc_num;
            }
            case RS:
            {
                Enc_RS *enc_rs = dynamic_cast<Enc_RS *>(se);
                return enc_rs->opt_enc_num;
            }
            default:
            {
                cout << "code type error" << endl;
                return -1;
            }
        }
    }
    return -1;
}

void trevi::Encoder::enable_continuous_repair(int streamId, int flag_enable)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    if (_encoders.find(streamId) != _encoders.end())
    {
        StreamEncoder *se = _encoders[streamId];
        if (flag_enable)
        {
            se->flag_cont_repair = true;
            se->repair_cnt = 0;
        }
        else
        {
            se->flag_cont_repair = false;
            se->repair_cnt = -1;
        }
    }
}

void trevi::Encoder::setFeedbackPeer(int streamId, int fb_peer)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    if (_encoders.find(streamId) != _encoders.end())
    {
        StreamEncoder *se = _encoders[streamId];
        if (se->code_type != IW_RLNC)
        {
            cout << "This encoder does not support setting feedback_peer" << endl;
            return;
        }

        Enc_IWRLNC *enc_iwrlnc = dynamic_cast<Enc_IWRLNC *>(se);
        if (enc_iwrlnc->feedback_peer < fb_peer)
        {
            enc_iwrlnc->feedback_peer = fb_peer;
        }
    }
}

void trevi::Encoder::setFeedbackLocal(int streamId, int fb_local)
{
    std::lock_guard<std::mutex> lock(enc_mtx);
    if (_encoders.find(streamId) != _encoders.end())
    {
        StreamEncoder *se = _encoders[streamId];
        if (se->code_type != IW_RLNC)
        {
            cout << "This encoder does not support setting feedback_local" << endl;
            return;
        }

        Enc_IWRLNC *enc_iwrlnc = dynamic_cast<Enc_IWRLNC *>(se);
        if (enc_iwrlnc->feedback_local < fb_local)
        {
            enc_iwrlnc->feedback_local = fb_local;
        }
    }
}
