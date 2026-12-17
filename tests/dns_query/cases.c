int main(void) {
 TCPIP_NET_IF net={{{0x01010101},{0x08080808}},{0xc0a80065}};
 TCPIP_DNS_DCPT dns={IP_ADDRESS_TYPE_IPV4,1};
 TCPIP_DNS_HASH_ENTRY entry={0};entry.currNet=&net;entry.currServerIx=0;entry.resolve_type=1;entry.pHostName="logging";
 /* A reused cache slot can remember its server while the SHARED socket points
  * elsewhere. Query must restore the destination even if selection is unchanged. */
 socketDestination=net.dnsServer[1].Val;
 assert(_DNS_Send_Query(&dns,&entry)==TCPIP_DNS_RES_PENDING);
 assert(sentDestination==net.dnsServer[0].Val && sentSource==net.netIPAddr.Val);
 /* Other hostname used a different server, then this hostname retries. */
 TCPIP_DNS_HASH_ENTRY other=entry;other.currServerIx=1;
 assert(_DNS_Send_Query(&dns,&other)==TCPIP_DNS_RES_PENDING);
 assert(sentDestination==net.dnsServer[1].Val);
 assert(_DNS_Send_Query(&dns,&entry)==TCPIP_DNS_RES_PENDING);
 assert(sentDestination==net.dnsServer[0].Val);
 /* DHCP can change the DNS address and local IP without changing net/index. */
 net.dnsServer[0].Val=0x09090909;net.netIPAddr.Val++;
 assert(_DNS_Send_Query(&dns,&entry)==TCPIP_DNS_RES_PENDING);
 assert(sentDestination==net.dnsServer[0].Val && sentSource==net.netIPAddr.Val);
 unsigned saved=flushes;destinationOk=false;
 assert(_DNS_Send_Query(&dns,&entry)==TCPIP_DNS_RES_SOCKET_ERROR && flushes==saved);
 destinationOk=true;bindOk=false;
 assert(_DNS_Send_Query(&dns,&entry)==TCPIP_DNS_RES_SOCKET_ERROR && flushes==saved);
 bindOk=true;selectOk=false;
 assert(_DNS_Send_Query(&dns,&entry)==TCPIP_DNS_RES_NO_INTERFACE && flushes==saved);
 selectOk=true;txOk=false;
 assert(_DNS_Send_Query(&dns,&entry)==TCPIP_DNS_RES_SOCKET_ERROR && flushes==saved);
 puts("Actual Harmony DNS sender: shared-socket retargeting, reused entries, changed DHCP DNS/local IP and setup failure tests passed.");return 0;
}
