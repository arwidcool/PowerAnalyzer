/* net/NetCfg.h - the stack's timers. Ports, sizes and names: include/board_config.h (CFG_ETH_*). */
#pragma once

#define NET_RTO_FIRST_MS    500u   /* before the first round trip is measured */
#define NET_RTO_MIN_MS      200u   /* over the 40-50 ms delayed ACK of Windows and Linux */
#define NET_RTO_QUICK_MS      5u   /* a stream connection: over its round trip. Two resends in a row fit in what the unit holds */
#define NET_QUICK_WND    32768u  /* a stream connection keeps this much on its way after a loss: the link is ours, and less than the stream needs loses samples */
#ifndef NET_GO_BACK
#define NET_GO_BACK          1u   /* a stream connection: more than one hole = everything unconfirmed goes again */
#endif
#define NET_RTO_QUICK_MAX_MS 20u   /* its wait doubles up to this, or stays at a longer measured value: a PC with a full buffer may drop in silence and be back any time */
#define NET_QUICK_DEAD_MS 20000u   /* nothing from the peer this long with data out: dropped */
#define NET_RTO_MAX_MS     4000u
#define NET_TRIES             8u   /* timeouts in a row: about 20 s, then the connection is dropped */
#define NET_SYN_MS         6000u   /* half-open connection */
#define NET_FIN_MS         5000u   /* we closed, the peer did not */
#define NET_HELD_SYN          6u   /* SYNs that wait for a slot of the web port: a browser opens up to 6 ahead */
#define NET_HELD_MS       10000u   /* not sent again this long: the peer has given up (Windows waits 1, 2, 4, 8 s) */
#define NET_LATE_SYN_MS     200u   /* the stream's and the web port's SYN-ACK waits this long. Windows sizes a reader's buffer by the
                                    * round trip: 64 KB (21 ms) at 0.2 ms, 2 MB (0.6 s) at 200 ms, 1 MB at 100 ms [V] 26.739 */
#define NET_ONE_MS          500u   /* a SYN to a busy port other than the web port waits this long for its slot */
#define NET_ONE_DEAD_MS     300u   /* ... and gets it if the same PC's old stream has answered nothing this long */
#define NET_TRY_MS         4000u   /* ... and one wait in this time, then a busy port refuses at once */
#define NET_HELD_FIN_MS     200u   /* a slot we closed goes to a waiting SYN after this, without the peer's FIN */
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
#define NET_USB_IP     0x0A4D0001u   /* 10.77.0.1, the unit on the USB cable */
#define NET_USB_MASK   0xFFFFFF00u
#define NET_USB_LEASE_S    604800u
