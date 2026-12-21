#define NO_SYS 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define LWIP_DNS 1
/* Our lwIP resolver scans dns_table up to DNS_MAX_REQUESTS on PCB cleanup. */
#define DNS_TABLE_SIZE 14
#define DNS_MAX_REQUESTS DNS_TABLE_SIZE
/* Parallel time queries and catalog DNS share a cold resolver/gateway.
 * The single-packet default replaces earlier queries while resolving ARP. */
#define ARP_QUEUEING 1
#define ARP_QUEUE_LEN 5
#define MEMP_NUM_ARP_QUEUE 8
#define MEMP_NUM_UDP_PCB 14
#define LWIP_IPV6 0
#define LWIP_STATS 0
#define MEM_ALIGNMENT 8
#define MEM_SIZE 32768
#define TCP_MSS 1460
#define TCP_WND (32*TCP_MSS)
#define TCP_SND_BUF (8*TCP_MSS)
#define PBUF_POOL_SIZE 40
#define MEMP_NUM_TCP_SEG 32
#define LWIP_NETIF_HOSTNAME 0
#define SYS_LIGHTWEIGHT_PROT 0
