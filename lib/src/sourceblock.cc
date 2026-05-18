#include <iostream>
#include <cstring>
#include "sourceblock.h"
#include "utils.h"
#include "crc16.h"

using namespace std;

trevi::SourceBlock::SourceBlock(uint8_t *payloadBuffer, int payloadSize)
{
    initMemory(payloadSize + SOURCEBLOCK_HEADER_SIZE + SOURCEBLOCK_FOOTER_SIZE);
    trevi_memcpy(payload_ptr(), payloadBuffer, payloadSize);
    setPayloadSize(payloadSize);
}

trevi::SourceBlock::SourceBlock(int bufferSize, uint8_t *rawBuffer) // rawbuffer
{
    initMemory(bufferSize);
    trevi_memcpy(buffer_ptr(), rawBuffer, bufferSize);
}

trevi::SourceBlock::~SourceBlock()
{
}

uint16_t trevi::SourceBlock::payload_size()
{
    uint8_t *plSizePtr = (uint8_t *)buffer_ptr();
    return read16FromBuffer(plSizePtr);
}

void *trevi::SourceBlock::payload_ptr()
{
    return (void *)((uint8_t *)(buffer_ptr()) + SOURCEBLOCK_HEADER_SIZE);
}

uint32_t trevi::SourceBlock::get_small_packet_idx()
{
    uint8_t *gidxPtr = (uint8_t *)buffer_ptr() + SOURCEBLOCK_SMALL_PACKET_IDX_OFFSET;
    return read32FromBuffer(gidxPtr);
}

void trevi::SourceBlock::set_small_packet_idx(uint32_t value)
{
    uint8_t *gidxPtr = (uint8_t *)buffer_ptr() + SOURCEBLOCK_SMALL_PACKET_IDX_OFFSET;
    return write32ToBuffer(gidxPtr, value);
}

void *trevi::SourceBlock::footer_ptr()
{
    return (void *)((uint8_t *)buffer_ptr() + SOURCEBLOCK_HEADER_SIZE + payload_size());
}

void trevi::SourceBlock::updateCRC()
{
    uint16_t crcValue = computeCRC();
    write16ToBuffer(footer_ptr(), crcValue);
}

uint16_t trevi::SourceBlock::readCRC()
{
    return read16FromBuffer(footer_ptr());
}

uint16_t trevi::SourceBlock::computeCRC()
{
    uint16_t crcValue = crc16((const char *)buffer_ptr(), payload_size() + SOURCEBLOCK_HEADER_SIZE);
    // std::cout << "crcValue = " << (int)crcValue << std::endl;
    return crcValue;
}

bool trevi::SourceBlock::isCorrectCRC()
{
    uint16_t rValue = readCRC();
    uint16_t cValue = computeCRC();
    return rValue == cValue;
}

void trevi::SourceBlock::setPayloadSize(uint16_t plSize)
{
    uint8_t *plSizePtr = (uint8_t *)buffer_ptr();
    write16ToBuffer(plSizePtr, plSize);
}

void trevi::SourceBlock::dumpEncPayload()
{
    int i;
    std::cout << "Enc sourceid" << get_small_packet_idx() << " Encpktsize " << (int)payload_size() << std::endl;
    ;
    for (i = 0; i < payload_size(); i++)
    {
        std::cout << (int)((uint8_t *)payload_ptr())[i];
    }
    std::cout << std::endl;
}

void trevi::SourceBlock::dumpDecPayload()
{
    int i;
    std::cout << "Dec sourceid" << get_small_packet_idx() << " Decpktsize " << (int)payload_size() << std::endl;
    ;
    for (i = 0; i < payload_size(); i++)
    {
        std::cout << (int)((uint8_t *)payload_ptr())[i];
    }
    std::cout << std::endl;
}

