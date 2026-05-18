#include "udputils.h"

// 判断是否为组播地址224.0.0.0-239.255.255.255
bool isMulticastAddress(const std::string &ipAddress)
{
    in_addr_t a = inet_addr( ipAddress.c_str() );
    //in_addr_t stored in network order
    uint32_t address = ntohl(a);
    return (address & 0xF0000000) == 0xE0000000;
}

// 判断当前是否存在这个名称的接口，如果存在，则返回该接口的IP地址，否则返回空字符串
std::string getNetworkInterfaceIP(const std::string &interfaceName)
{
    std::string ret = "";
    struct ifaddrs *ifaddr, *ifa;
    int s;
    char host[NI_MAXHOST];
    if (getifaddrs(&ifaddr) == -1)
    {
        perror("getifaddrs");
        exit(EXIT_FAILURE);
    }
    for (ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next)
    {
        if (ifa->ifa_addr == NULL)
            continue;

        s=getnameinfo(ifa->ifa_addr,sizeof(struct sockaddr_in),host, NI_MAXHOST, NULL, 0, NI_NUMERICHOST);  // 将接口的IP地址转换为字符串形式，然后存在host中
        if((strcmp(ifa->ifa_name, interfaceName.c_str())==0)&&(ifa->ifa_addr->sa_family==AF_INET))  // 判断是否为指定的接口，并且是IPv4地址
        {
            if (s != 0)
            {
                exit(EXIT_FAILURE);
            }
            // printf("\tInterface : <%s>\n",ifa->ifa_name );
            // printf("\t  Address : <%s>\n", host);
            ret = host;
        }
    }
    freeifaddrs(ifaddr);
    return ret;
}
