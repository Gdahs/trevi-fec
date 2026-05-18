#include <iostream>
#include <cstring>
#include <bitset>
#include <sstream>
#include "codeblock_iwrlnc.h"
#include "crc16.h"

using namespace std;

// Constructor from payload
trevi::IWRLNC_Block::IWRLNC_Block(uint16_t mtu, uint8_t *payloadBuffer, int payloadSize)
{
    initMemory(IWRLNC_BLOCK_HEADER_SIZE + mtu);
    trevi_memcpy(payload_ptr(), payloadBuffer, payloadSize);
}

trevi::IWRLNC_Block::IWRLNC_Block(uint8_t *rawBuffer, int rawBufferSize)
{
    initMemory(rawBufferSize);
    trevi_memcpy(buffer_ptr(), rawBuffer, rawBufferSize);
}

trevi::IWRLNC_Block::~IWRLNC_Block()
{
}

int trevi::IWRLNC_Block::getPayLoadSize() {
    
    return buffer_size() - IWRLNC_BLOCK_HEADER_SIZE;
}

void *trevi::IWRLNC_Block::payload_ptr()
{
    return (void *)((uint8_t *)(buffer_ptr()) + IWRLNC_BLOCK_HEADER_SIZE);
}

void trevi::IWRLNC_Block::set_source_num(uint8_t value)
{
    ((uint8_t *)buffer_ptr())[IWRLNC_BLOCK_SOURCE_NUM_OFFSET] = value;
}

uint8_t trevi::IWRLNC_Block::get_source_num()
{
    return ((uint8_t *)buffer_ptr())[IWRLNC_BLOCK_SOURCE_NUM_OFFSET];
}

void trevi::IWRLNC_Block::set_repair_num(uint8_t value)
{
    ((uint8_t *)buffer_ptr())[IWRLNC_BLOCK_REPAIR_NUM_OFFSET] = value;
}

uint8_t trevi::IWRLNC_Block::get_repair_num()
{
    return ((uint8_t *)buffer_ptr())[IWRLNC_BLOCK_REPAIR_NUM_OFFSET];
}

void trevi::IWRLNC_Block::set_repair_offset(uint8_t value)
{
    ((uint8_t *)buffer_ptr())[IWRLNC_BLOCK_REPAIR_OFFSET_OFFSET] = value;
}

uint8_t trevi::IWRLNC_Block::get_repair_offset()
{
    return ((uint8_t *)buffer_ptr())[IWRLNC_BLOCK_REPAIR_OFFSET_OFFSET];
}

void trevi::IWRLNC_Block::set_fin_flag(uint8_t value)
{
    
    uint8_t *p = (uint8_t *)buffer_ptr() + IWRLNC_BLOCK_FIN_FLAG_AND_SMALL_PACKET_OFFSET_OFFSET;

    uint8_t old_val = *p;               // 读取当前字节的值
    old_val &= 0x7F;                    // 清空最高位（bit7）
    old_val |= ((value & 0x01) << 7);   // 设置最高位为 value（只取 value 的最低 1 位）
    *p = old_val;                       // 写回字节

}

uint8_t trevi::IWRLNC_Block::get_fin_flag()
{
    uint8_t val = ((uint8_t *)buffer_ptr())[IWRLNC_BLOCK_FIN_FLAG_AND_SMALL_PACKET_OFFSET_OFFSET];
    return (val >> 7) & 0x01;  // 如果存放在最高位
}

void trevi::IWRLNC_Block::set_small_packet_offset(uint8_t value)
{
    uint8_t *p = (uint8_t *)buffer_ptr() + IWRLNC_BLOCK_FIN_FLAG_AND_SMALL_PACKET_OFFSET_OFFSET;

    uint8_t old_val = *p;          // 读取原字节
    old_val &= 0x80;               // 保留最高位（fin_flag）
    old_val |= (value & 0x7F);     // 写入低 7 位（small_packet_idx）
    *p = old_val;                  // 回写
}

uint8_t trevi::IWRLNC_Block::get_small_packet_offset()
{
    uint8_t *p = ( uint8_t *)buffer_ptr() + IWRLNC_BLOCK_FIN_FLAG_AND_SMALL_PACKET_OFFSET_OFFSET;
    return (*p) & 0x7F;  // 取低 7 位
}

void trevi::IWRLNC_Block::set_encode_win_size(uint16_t value)
{
    uint8_t *sidxPtr = (uint8_t *)buffer_ptr() + IWRLNC_BLOCK_ENCODE_WIN_SIZE_OFFSET;
    return write16ToBuffer(sidxPtr, value);
}

uint16_t trevi::IWRLNC_Block::get_encode_win_size()
{
    uint8_t *sidxPtr = (uint8_t *)buffer_ptr() + IWRLNC_BLOCK_ENCODE_WIN_SIZE_OFFSET;
    return read16FromBuffer(sidxPtr);
}

void trevi::IWRLNC_Block::set_win_end_idx(uint32_t value)
{
    uint8_t *sidxPtr = (uint8_t *)buffer_ptr() + IWRLNC_BLOCK_WIN_END_IDX_OFFSET;
    return write32ToBuffer(sidxPtr, value);
}

uint32_t trevi::IWRLNC_Block::get_win_end_idx()
{
    uint8_t *sidxPtr = (uint8_t *)buffer_ptr() + IWRLNC_BLOCK_WIN_END_IDX_OFFSET;
    return read32FromBuffer(sidxPtr);
}

void trevi::IWRLNC_Block::set_feedback(uint32_t value)
{
    uint8_t* sidxPtr = (uint8_t*)buffer_ptr() + IWRLNC_BLOCK_FEEDBACK_OFFSET;
    return write32ToBuffer(sidxPtr, value);
}

int trevi::IWRLNC_Block::get_feedback()
{
    uint8_t* sidxPtr = (uint8_t*)buffer_ptr() + IWRLNC_BLOCK_FEEDBACK_OFFSET;
    return read32FromBuffer(sidxPtr);
}

std::shared_ptr<trevi::IWRLNC_Block> trevi::IWRLNC_Block::clone()
{
    std::shared_ptr<trevi::IWRLNC_Block> ret = std::make_shared<trevi::IWRLNC_Block>((uint8_t *)(this->buffer_ptr()), this->buffer_size());
    return ret;
}
