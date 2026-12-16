/* net/NetCfg.h - the stack's timers. Ports, sizes and names: include/board_config.h (CFG_ETH_*). */
#pragma once

#define NET_RTO_FIRST_MS    500u   /* before the first round trip is measured */
#define NET_RTO_MIN_MS      200u   /* over the 40-50 ms delayed ACK of Windows and Linux */
#define NET_RTO_MAX_MS     4000u
#define NET_TRIES             8u   /* timeouts in a row: about 20 s, then the connection is dropped */
#define NET_SYN_MS         6000u   /* half-open connection */
#define NET_FIN_MS         5000u   /* we closed, the peer did not */
#define NET_KEEP_MS       10000u   /* silent this long: keepalive, so a crashed PC frees its slot */
#define NET_KEEP_GAP_MS    2000u
#define NET_KEEP_N            4u
#define NET_DHCP_FIRST_MS  1000u
#define NET_DHCP_MAX_MS   32000u
#define NET_DHCP_TRIES        3u   /* then link-local, about 7 s after the link came up */
#define NET_DHCP_RENEW_MS 30000u
#define NET_LEASE_MAX_S 1000000u   /* times in ms stay in 32 bits; a longer lease is renewed sooner */
#define NET_LL_PROBE_MS     300u
#define NET_ANNOUNCE_MS    1000u
