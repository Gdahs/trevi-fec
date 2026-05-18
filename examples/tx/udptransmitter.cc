#include <iostream>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <utility>
#include "udptransmitter.h"
#include "udputils.h"
using namespace std;

UDPTransmitter::UDPTransmitter(uint16_t port, std::string host, std::string multicastInterface)
    : _fd(-1), _port(port), _host(std::move(host)), _multicastInterface(std::move(multicastInterface))
{
    if ((_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) == -1)
    {
        cout << "Failed to open UDP socket." << endl;
    }

    struct sockaddr_in groupSock;
    memset((char *)&groupSock, 0, sizeof(groupSock));
    groupSock.sin_family = AF_INET;
    groupSock.sin_addr.s_addr = inet_addr(_host.c_str());
    groupSock.sin_port = htons(_port);

    if (isMulticastAddress(_host))
    {
        struct in_addr localInterface;
        std::string intIp = getNetworkInterfaceIP(_multicastInterface);
        localInterface.s_addr = inet_addr(intIp.c_str());
        if (setsockopt(_fd, IPPROTO_IP, IP_MULTICAST_IF, (char *)&localInterface, sizeof(localInterface)) < 0) //  IP_MULTICAST_IF选项仅绑定组播数据的默认发送接口，并未加入组播组，所以不能接收组播数据
        {
            cout << "setsockopt Multicast failed on interface " << _multicastInterface << " IP_ADDR=" << intIp << endl;
        }
        else
        {
            cout << "Setting multicast to " << _host << " on interface " << _multicastInterface << " : OK - IP_ADDR = " << intIp << endl;
        }
    }
    else
    {
    }
}

UDPTransmitter::~UDPTransmitter()
{
    if (_fd >= 0)
    {
        close(_fd);
    }
}

void UDPTransmitter::send(uint8_t *data, uint32_t data_len)
{
    struct sockaddr_in groupSock;

    socklen_t slen = sizeof(groupSock);

    memset((char *)&groupSock, 0, sizeof(groupSock));
    groupSock.sin_family = AF_INET;

    // if( isMulticastAddress( _host ) )
    groupSock.sin_addr.s_addr = inet_addr(_host.c_str());
    groupSock.sin_port = htons(_port);
    if (inet_aton(_host.c_str(), &groupSock.sin_addr) == 0)
    {
        fprintf(stderr, "inet_aton() failed\n");
    }

    if (sendto(_fd, data, data_len, 0, (const struct sockaddr *)(&groupSock), slen) == -1)
    {
    }
}
