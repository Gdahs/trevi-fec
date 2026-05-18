#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define STREAM_NUM 32  // Maximum number of stream codecs.

#define FEC_HEAD 1  // The FEC header uses one byte to indicate the codetype and streamId.

#define FW_RLNC 1   // Fixed Window RLNC (CRLNC)
#define IW_RLNC 2   // Infinite Window RLNC (streamc)
#define RS 3        // Reed Solomon

typedef struct
{
    int num_source_per_block;
    int num_repair_per_block;
    int encodingWindowSize;
    int sticky_pktsize;
    int interleavingSize;
} fwrlnc_enc_param;

typedef struct
{
    int decodingWindowSize;
    int interleavingSize;
} fwrlnc_dec_param;

typedef struct
{
    int num_source_per_block;
    int num_repair_per_block;
    int sticky_pktsize;
} iwrlnc_enc_param;

typedef struct
{
} iwrlnc_dec_param;

typedef struct
{
    int num_source_per_block;
    int num_repair_per_block;
    int sticky_pktsize;
} rs_enc_param;

typedef struct
{
    int decodingWindowSize;
} rs_dec_param;

typedef struct
{
    int codetype;
    union
    {
        fwrlnc_enc_param    fwrlnc;
        iwrlnc_enc_param    iwrlnc;
        rs_enc_param        rs;
    }param;
    
} trevi_enc_param;

typedef struct
{
    int codetype;
    union
    {
        fwrlnc_dec_param fwrlnc;
        iwrlnc_dec_param iwrlnc;
        rs_dec_param rs;
    } param;
} trevi_dec_param;

typedef struct
{
    // Reference to our encoder object
    void *encoderRef;

    // References to stream encoders
    // We can encoder up to 32 different streams with different encoding parameters
    void *streamEncoderRefs[STREAM_NUM];

} trevi_encoder;

typedef struct
{
    void *decoderRef;
    void *streamDecoderRefs[STREAM_NUM];
} trevi_decoder;

///
/// \brief trevi_create_encoder
/// \return A pointer to a trevi_encoder struct
/// Creates a new encoder to use. You still need to add at least one stream to begin encoding
/// You can add up to STREAM_NUM different streams with different encoding parameters
/// The decoder will detect which packet belongs to which stream and will merge and reorder the decoded packets automatically
///
trevi_encoder *trevi_create_encoder();

///
/// \brief Add a new streamencoder to the encoder
/// \param encoder Pointer to a trevi_encoder object
/// \param streamId Identifier of the new stream to create
/// \param codec_param Parameters of the streamencoder to be instantiated
/// \return 0 if succesful, negative error code otherwise
///
int trevi_encoder_add_stream(trevi_encoder *encoder, int streamId, trevi_enc_param codec_param);

///
/// \brief trevi_encode_source Encode a new source packet
/// \param encoder Pointer to the encoder
/// \param streamId Identifier of the stream that should process this packet
/// \param buffer Pointer to the data that will be processed
/// \param bufferSize Size of the data buffer
/// \return 0 if succesful, negative error code otherwise
///
int trevi_encode(trevi_encoder *encoder, int streamId, const void *buffer, int bufferSize, int fec_enable);

///
/// \brief trevi_encoder_get_encoded_data Return encoded data
/// \param encoder Pointer to the encoder
/// \param out_buffer Pointer to the buffer to which output data will be written
/// \return -1 if no encoded blocks are available, size of the written data otherwise
///
int trevi_encoder_get_encoded_data(trevi_encoder *encoder, void *out_buffer);

///
/// \brief trevi_create_decoder Create a new decoder
/// \return A pointer to a newly created trevi_decoder
///
trevi_decoder *trevi_create_decoder();

///
/// \brief trevi_decoder_add_stream Declare new stream for decoding
/// You must declare as much streams as you did in your encoder, or you will lose packets.
/// \param decoder Pointer to the decoder
/// \param streamId Identifier of the stream (must be the same as declared in your encoder)
/// \param codec_param Parameters of the streamdecoder to be instantiated
/// \return 0 if succesful, negative error code otherwise
///
int trevi_decoder_add_stream(trevi_decoder *decoder, int streamId, trevi_dec_param codec_param);

///
/// \brief trevi_decode Process coded packets
/// \param decoder Pointer to the decoder
/// \param buffer Pointer to the encoded data that will be processed
/// \param bufferSize Size of the data (in bytes) stored in buffer
/// \return 0 if succesful, negative error code otherwise
///
int trevi_decode(trevi_decoder *decoder, const void *buffer, int bufferSize);

///
/// \brief trevi_decoder_get_decoded_data Retrieve decoded data from the decoder
/// \param decoder Pointer to the decoder
/// \param out_buffer Buffer of bytes to which decoded data will be written
/// \param packetSeqIdx Pointer to an unsigned int, value will be modified to contain the sequence_number of the retrieve packet (so you can track unrecovered packets -ie. definitly lost-)
/// \return Number of bytes written to out_buffer
///
int trevi_decoder_get_decoded_data(trevi_decoder *decoder, void *out_buffer, unsigned int *packetSeqIdx);

///
/// \brief Get codetype of the encoded data packet
/// \param buffer Pointer to the encoded data that will be processed
/// \return Codetype of the encoded data packet
///
uint8_t trevi_get_codetype(uint8_t *buffer);

///
/// \brief Get streamId of the codec associated with the encoded packet
/// \param buffer Pointer to the encoded data that will be processed
/// \return StreamId of the encoded data packet
///
uint8_t trevi_get_streamid(uint8_t *buffer);

///
/// \brief Set current coderate (= num_source_per_block / (num_source_per_block + num_repair_per_block))
/// \param encoder Pointer to the encoder
/// \param streamId Identifier of the stream that should process this packet
/// \param num_source_per_block Average number of source packets per block
/// \param num_repair_per_block Average number of repair packets per block
///
void trevi_set_coderate(trevi_encoder *encoder, int streamId, int num_source_per_block, int num_repair_per_block);

///
/// \brief Get coderate corresponding to the current data packet, it can be calculated through (num_source_per_block / (num_source_per_block + num_repair_per_block))
/// \param buffer Pointer to the encoded data that will be processed
/// \param bufferSize Size of the data (in bytes) stored in buffer
/// \param num_source_per_block Average number of source packets per block
/// \param num_repair_per_block Average number of repair packets per block
///
void trevi_get_coderate(const void *buffer, int bufferSize, uint8_t* num_source_per_block, uint8_t* num_repair_per_block);

///
/// \brief Sets decoding window size of the streamdecoder corresponding to stream ID
/// \param decoder Pointer to the decoder
/// \param streamId Stream ID of streamdecoder to be set
/// \param WindowSize Decoding window size to set
///
void trevi_set_decodeWindow(trevi_decoder *decoder, int streamId, int WindowSize);

///
/// \brief (For IW_RLNC use only)Get the feedback information carried in the packet header
/// \param buffer Pointer to the encoded data that will be processed
/// \param bufferSize Size of the data (in bytes) stored in buffer
/// \return Feedback from the peer
///
int trevi_get_packet_feedback(unsigned char *buffer, int bufferSize);

///
/// \brief (For IW_RLNC use only)Set the feedback information provided by the peer in the encoder
/// \param encoder Pointer to the encoder
/// \param streamId Identifier of the stream that should process this packet
/// \param fb_peer Feedback from the peer
///
void trevi_encoder_set_feedback_peer(trevi_encoder *encoder, int streamId, int fb_peer);

///
/// \brief (For IW_RLNC use only)Get the current feedback information from the decoder (to be provided to the peer)
/// \param decoder Pointer to the decoder
/// \param streamId Identifier of the stream (must be the same as declared in your encoder)
/// \return Current feedback information (to be provided to the peer)
///
int trevi_decoder_get_feedback(trevi_decoder *decoder, int streamId);

///
/// \brief (For IW_RLNC use only)Set the feedback information to be provided to the peer in the encoder
/// \param encoder Pointer to the encoder
/// \param streamId Identifier of the stream that should process this packet
/// \param fb_local Feedback information to be provided to the peer
///
void trevi_encoder_set_feedback_local(trevi_encoder *encoder, int streamId, int fb_local);

///
/// \brief (For bench use only)Enable or disable the function to continuously send repair packets
/// \param encoder Pointer to the encoder
/// \param streamId Identifier of the stream that should process this packet
/// \param flag_enable 1:enable, 0:disable
///
void trevi_enable_continuous_repair_for_bench(trevi_encoder *encoder, int streamId, int flag_enable);

#ifdef __cplusplus
}
#endif
