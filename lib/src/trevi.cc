#include <iostream>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include "trevi.h"
#include "block.h"
#include "encoder.h"
#include "decoder.h"
#include "streamencoder.h"
#include "streamdecoder.h"
#include "streamenc_fwrlnc.h"
#include "streamdec_fwrlnc.h"
#include "streamenc_iwrlnc.h"
#include "streamdec_iwrlnc.h"
#include "streamenc_rs.h"
#include "streamdec_rs.h"

using namespace std;

trevi_encoder *trevi_create_encoder()
{
    trevi_encoder *ret = new trevi_encoder;

    ret->encoderRef = (void *)(new trevi::Encoder());
    for (int k = 0; k < STREAM_NUM; ++k)
    {
        ret->streamEncoderRefs[k] = nullptr;
    }

    return ret;
}

int trevi_encoder_add_stream(trevi_encoder *encoder, int streamId, trevi_enc_param codec_param)
{
    if (streamId >= STREAM_NUM)
        return -1; // Nope, only up to STREAM_NUM different streams

    if (encoder->streamEncoderRefs[streamId] != 0)
        return -1; // Stream encoder already exists

    switch(codec_param.codetype)
    {
        case FW_RLNC:
        {
            int num_source_per_block = codec_param.param.fwrlnc.num_source_per_block;
            int num_repair_per_block = codec_param.param.fwrlnc.num_repair_per_block;
            int encodingWindowSize = codec_param.param.fwrlnc.encodingWindowSize;
            int sticky_pktsize = codec_param.param.fwrlnc.sticky_pktsize;
            int interleavingSize = codec_param.param.fwrlnc.interleavingSize;
            trevi::StreamEncoder *streamEnc = new trevi::Enc_FWRLNC(num_source_per_block, num_repair_per_block, encodingWindowSize, sticky_pktsize, interleavingSize);
            encoder->streamEncoderRefs[streamId] = (void *)(streamEnc);
            trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
            enc->addStream(streamId, streamEnc);
            break;
        }
        case IW_RLNC:
        {
            int num_source_per_block = codec_param.param.iwrlnc.num_source_per_block;
            int num_repair_per_block = codec_param.param.iwrlnc.num_repair_per_block;
            int sticky_pktsize = codec_param.param.iwrlnc.sticky_pktsize;
            trevi::StreamEncoder *streamEnc = new trevi::Enc_IWRLNC(num_source_per_block, num_repair_per_block, sticky_pktsize);
            encoder->streamEncoderRefs[streamId] = (void *)(streamEnc);
            trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
            enc->addStream(streamId, streamEnc);
            break;
        }
        case RS:
        {
            int num_source_per_block = codec_param.param.rs.num_source_per_block;
            int num_repair_per_block = codec_param.param.rs.num_repair_per_block;
            int sticky_pktsize = codec_param.param.rs.sticky_pktsize;
            trevi::StreamEncoder *streamEnc = new trevi::Enc_RS(num_source_per_block, num_repair_per_block, sticky_pktsize);
            encoder->streamEncoderRefs[streamId] = (void *)(streamEnc);
            trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
            enc->addStream(streamId, streamEnc);
            break;
        }
        default:
        {
            cout << "This code type is not yet supported." << endl;
            break;
        }
    }
    return 0;
}

int trevi_encode(trevi_encoder *encoder, int streamId, const void *buffer, int bufferSize, int fec_enable)
{
    trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
    enc->set_fec_enable(streamId, fec_enable);
    enc->encode_source(streamId, (uint8_t *)buffer, bufferSize);
    return 0;
}

int trevi_encoder_get_encoded_data(trevi_encoder *encoder, void *out_buffer)
{
    trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
    if (enc->hasEncodedBlocks())
    {
        return enc->getEncodedBlock((uint8_t*)out_buffer);
    }

    enc->encode_repair();
    if (enc->hasEncodedBlocks())
    {
        return enc->getEncodedBlock((uint8_t*)out_buffer);
    }
    return -1;
}

trevi_decoder *trevi_create_decoder()
{
    trevi_decoder *ret = new trevi_decoder;

    ret->decoderRef = (void *)(new trevi::Decoder());
    for (int k = 0; k < STREAM_NUM; ++k)
    {
        ret->streamDecoderRefs[k] = nullptr;
    }

    return ret;
}

int trevi_decoder_add_stream(trevi_decoder *decoder, int streamId, trevi_dec_param codec_param)
{
    if (streamId >= STREAM_NUM)
        return -1; // Nope, only up to STREAM_NUM different streams

    if (decoder->streamDecoderRefs[streamId] != 0)
        return -1; // Stream encoder already exists

    switch(codec_param.codetype)
    {
        case FW_RLNC:
        {
            int decodingWindowSize = codec_param.param.fwrlnc.decodingWindowSize;
            int interleavingSize = codec_param.param.fwrlnc.interleavingSize;
            trevi::StreamDecoder *streamDec = new trevi::Dec_FWRLNC(decodingWindowSize, interleavingSize);
            decoder->streamDecoderRefs[streamId] = (void *)(streamDec);
            trevi::Decoder *dec = reinterpret_cast<trevi::Decoder *>(decoder->decoderRef);
            dec->addStream(streamId, streamDec);
            break;
        }
        case IW_RLNC:
        {
            trevi::StreamDecoder *streamDec = new trevi::Dec_IWRLNC();
            decoder->streamDecoderRefs[streamId] = (void *)(streamDec);
            trevi::Decoder *dec = reinterpret_cast<trevi::Decoder *>(decoder->decoderRef);
            dec->addStream(streamId, streamDec);
            break;
        }
        case RS:
        {
            int decodingWindowSize = codec_param.param.rs.decodingWindowSize;
            trevi::StreamDecoder *streamDec = new trevi::Dec_RS(decodingWindowSize);
            decoder->streamDecoderRefs[streamId] = (void *)(streamDec);
            trevi::Decoder *dec = reinterpret_cast<trevi::Decoder *>(decoder->decoderRef);
            dec->addStream(streamId, streamDec);
            break;
        }
        default:
        {
            cout << "This code type is not supported" << endl;
            break;
        }
    }
    return 0;
}

int trevi_decode(trevi_decoder *decoder, const void *buffer, int bufferSize)
{
    uint8_t streamId = trevi_get_streamid((uint8_t*)buffer);
    uint8_t codetype = trevi_get_codetype((uint8_t*)buffer);
    trevi::Decoder *dec = reinterpret_cast<trevi::Decoder *>(decoder->decoderRef);
    if (codetype == 0){
        dec->clear_dc_win(streamId);
    }
    dec->addCodeBlock(streamId, codetype, (uint8_t *)buffer, bufferSize);
    return 0;
}

int trevi_decoder_get_decoded_data(trevi_decoder *decoder, void *out_buffer, unsigned int *packetSeqIdx)
{
    trevi::Decoder *dec = reinterpret_cast<trevi::Decoder *>(decoder->decoderRef);
    if (dec->available())
    {
        return dec->pop((uint8_t*)out_buffer, packetSeqIdx);
    }

    return -1;
}

uint8_t trevi_get_codetype(uint8_t *buffer)
{
    return (*buffer >> 5) & 0x07;
}

uint8_t trevi_get_streamid(uint8_t *buffer)
{
    return *buffer & 0x1F;
}

void trevi_set_coderate(trevi_encoder *encoder, int streamId, int num_source_per_block, int num_repair_per_block)
{
    trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
    enc->setStreamCoderate(streamId, num_source_per_block, num_repair_per_block);
}

void trevi_get_coderate(const void *buffer, int bufferSize, uint8_t* num_source_per_block, uint8_t* num_repair_per_block)
{   
    switch (trevi_get_codetype((uint8_t*)buffer))
    {
        case FW_RLNC:
        {
            uint8_t *data_buf = (uint8_t *)buffer + FEC_HEAD;
            int data_size = bufferSize - FEC_HEAD;
            std::shared_ptr<trevi::FWRLNC_Block> fwrlnc_block = std::make_shared<trevi::FWRLNC_Block>(data_buf, data_size);
            *num_source_per_block = fwrlnc_block->get_source_num();
            *num_repair_per_block = fwrlnc_block->get_repair_num();
            break;
        }
        case IW_RLNC:
        {
            uint8_t *data_buf = (uint8_t *)buffer + FEC_HEAD;
            int data_size = bufferSize - FEC_HEAD;
            std::shared_ptr<trevi::IWRLNC_Block> iwrlnc_block = std::make_shared<trevi::IWRLNC_Block>(data_buf, data_size);
            *num_source_per_block = iwrlnc_block->get_source_num();
            *num_repair_per_block = iwrlnc_block->get_repair_num();
            break;
        }
        case RS:
        {
            uint8_t *data_buf = (uint8_t *)buffer + FEC_HEAD;
            int data_size = bufferSize - FEC_HEAD;
            std::shared_ptr<trevi::RS_Block> rs_block = std::make_shared<trevi::RS_Block>(data_buf, data_size);
            *num_source_per_block = rs_block->get_source_num();
            *num_repair_per_block = rs_block->get_repair_num();
            break;
        }
        default:
        {
            cout << "This code type does not yet support getting the coderate" << endl;
            break;
        }
    }
}

void trevi_set_decodeWindow(trevi_decoder *decoder, int streamId, int WindowSize)
{
    trevi::Decoder *dec = reinterpret_cast<trevi::Decoder *>(decoder->decoderRef);
    dec->set_decodeWindowSize(streamId, WindowSize);
}

int trevi_get_packet_feedback(unsigned char *buffer, int bufferSize)
{
    uint8_t codetype = trevi_get_codetype((uint8_t *)buffer);
    if (codetype != IW_RLNC)
    {
        cout << "This codetype does not support getting packet feedback." << endl;
        return -1;
    }
    uint8_t *data_buf = (uint8_t *)buffer + FEC_HEAD;
    int data_size = bufferSize - FEC_HEAD;
    std::shared_ptr<trevi::IWRLNC_Block> iwrlnc_block = std::make_shared<trevi::IWRLNC_Block>(data_buf, data_size);
    return iwrlnc_block->get_feedback();
}

void trevi_encoder_set_feedback_peer(trevi_encoder *encoder, int streamId, int fb_peer)
{
    trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
    enc->setFeedbackPeer(streamId, fb_peer);
}

int trevi_decoder_get_feedback(trevi_decoder *decoder, int streamId)
{
    trevi::Decoder *dec = reinterpret_cast<trevi::Decoder *>(decoder->decoderRef);
    return dec->getFeedback(streamId);
}

void trevi_encoder_set_feedback_local(trevi_encoder *encoder, int streamId, int fb_local)
{
    trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
    enc->setFeedbackLocal(streamId, fb_local);
}

void trevi_enable_continuous_repair_for_bench(trevi_encoder *encoder, int streamId, int flag_enable)
{
    trevi::Encoder *enc = reinterpret_cast<trevi::Encoder *>(encoder->encoderRef);
    enc->enable_continuous_repair(streamId, flag_enable);
}
