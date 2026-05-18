#pragma once

#include <string>

class UDPReceiver
{
public:
    UDPReceiver(uint16_t port, const std::string &mulInterface = "", const std::string &mulAddress = "", int timeout = 1000);
    virtual ~UDPReceiver();

    virtual int receive(uint8_t *buffer, uint32_t bufferSize);

private:
    int _fd;
    uint16_t _port;
    std::string _mulInterface;
    std::string _mulAddress;
    int _timeout;

protected:
};
